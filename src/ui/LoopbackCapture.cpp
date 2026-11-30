#include "ui/LoopbackCapture.h"

#include <windows.h>

#include <audioclient.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <chrono>
#include <cmath>

using Microsoft::WRL::ComPtr;

namespace apo
{
  namespace
  {

    constexpr REFERENCE_TIME kBufferDuration = 200000;
    constexpr auto kPollInterval = std::chrono::milliseconds(10);
    constexpr auto kRetryInterval = std::chrono::milliseconds(1000);
    constexpr auto kIdleInterval = std::chrono::milliseconds(100);
    constexpr unsigned long long kSilenceAfterMs = 300;
    constexpr unsigned long long kStaleAfterMs = 150;
    constexpr float kStaleDb = -120.0f;
    constexpr float kSoundThreshold = 1e-5f;

    bool IsFloat(const WAVEFORMATEX *format)
    {
      if (format->wFormatTag == WAVE_FORMAT_IEEE_FLOAT)
        return true;
      if (format->wFormatTag != WAVE_FORMAT_EXTENSIBLE)
        return false;
      const auto *ext = reinterpret_cast<const WAVEFORMATEXTENSIBLE *>(format);
      return ext->SubFormat == KSDATAFORMAT_SUBTYPE_IEEE_FLOAT &&
             format->wBitsPerSample == 32;
    }

  }

  LoopbackCapture::LoopbackCapture()
      : thread_([this](std::stop_token stop) { Run(stop); })
  {
  }

  LoopbackCapture::~LoopbackCapture()
  {
    thread_.request_stop();
    if (thread_.joinable())
      thread_.join();
  }

  void LoopbackCapture::SetActive(bool active)
  {
    {
      std::lock_guard lock(wakeMutex_);
      active_ = active;
    }
    wake_.notify_all();
  }

  void LoopbackCapture::Restart()
  {
    {
      std::lock_guard lock(wakeMutex_);
      restart_ = true;
    }
    wake_.notify_all();
  }

  void LoopbackCapture::Wait(std::stop_token stop,
                             std::chrono::milliseconds duration,
                             const std::function<bool()> &wake)
  {
    std::unique_lock lock(wakeMutex_);
    wake_.wait_for(lock, stop, duration, wake);
  }

  bool LoopbackCapture::Silent() const
  {
    return GetTickCount64() - lastSoundMs_ > kSilenceAfterMs;
  }

  std::vector<float> LoopbackCapture::Bands(size_t bands, double minHz,
                                            double maxHz)
  {
    if (GetTickCount64() - lastPacketMs_ > kStaleAfterMs)
      return std::vector<float>(bands, kStaleDb);
    std::lock_guard lock(mutex_);
    return spectrum_.Bands(sampleRate_, bands, minHz, maxHz);
  }

  void LoopbackCapture::Run(std::stop_token stop)
  {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    std::vector<float> mono;
    while (!stop.stop_requested()) {
      if (!active_) {
        Wait(stop, kIdleInterval, [this] { return active_.load(); });
        continue;
      }

      restart_ = false;
      ComPtr<IMMDeviceEnumerator> enumerator;
      ComPtr<IMMDevice> device;
      ComPtr<IAudioClient> client;
      ComPtr<IAudioCaptureClient> capture;
      WAVEFORMATEX *format = nullptr;
      bool ready =
          SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr,
                                     CLSCTX_ALL, IID_PPV_ARGS(&enumerator))) &&
          SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole,
                                                        &device)) &&
          SUCCEEDED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL,
                                     nullptr, &client)) &&
          SUCCEEDED(client->GetMixFormat(&format)) && IsFloat(format) &&
          SUCCEEDED(client->Initialize(AUDCLNT_SHAREMODE_SHARED,
                                       AUDCLNT_STREAMFLAGS_LOOPBACK,
                                       kBufferDuration, 0, format, nullptr)) &&
          SUCCEEDED(client->GetService(IID_PPV_ARGS(&capture))) &&
          SUCCEEDED(client->Start());
      if (!ready) {
        CoTaskMemFree(format);
        Wait(stop, kRetryInterval,
             [this] { return restart_.load() || !active_.load(); });
        continue;
      }

      {
        std::lock_guard lock(mutex_);
        sampleRate_ = format->nSamplesPerSec;
      }
      UINT channels = format->nChannels;
      bool healthy = true;
      while (healthy && active_ && !restart_ && !stop.stop_requested()) {
        std::this_thread::sleep_for(kPollInterval);
        UINT32 packet = 0;
        while (healthy && SUCCEEDED(capture->GetNextPacketSize(&packet)) &&
               packet > 0) {
          BYTE *data = nullptr;
          UINT32 frames = 0;
          DWORD flags = 0;
          if (FAILED(capture->GetBuffer(&data, &frames, &flags, nullptr,
                                        nullptr))) {
            healthy = false;
            break;
          }
          mono.assign(frames, 0.0f);
          if (!(flags & AUDCLNT_BUFFERFLAGS_SILENT)) {
            const float *samples = reinterpret_cast<const float *>(data);
            bool sound = false;
            for (UINT32 f = 0; f < frames; ++f) {
              float sum = 0.0f;
              for (UINT c = 0; c < channels; ++c)
                sum += samples[f * channels + c];
              mono[f] = sum / static_cast<float>(channels);
              sound = sound || std::abs(mono[f]) > kSoundThreshold;
            }
            if (sound)
              lastSoundMs_ = GetTickCount64();
          }
          capture->ReleaseBuffer(frames);
          lastPacketMs_ = GetTickCount64();
          std::lock_guard lock(mutex_);
          spectrum_.Push(mono.data(), mono.size());
        }
        if (FAILED(capture->GetNextPacketSize(&packet)))
          healthy = false;
      }
      client->Stop();
      CoTaskMemFree(format);
    }
    CoUninitialize();
  }

}
