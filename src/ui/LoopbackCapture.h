#pragma once

#include "dsp/Spectrum.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace apo
{

  class LoopbackCapture
  {
  public:
    LoopbackCapture();
    ~LoopbackCapture();

    void SetActive(bool active);
    void Restart();
    std::vector<float> Bands(size_t bands, double minHz, double maxHz);
    bool Silent() const;

  private:
    void Run(std::stop_token stop);
    void Wait(std::stop_token stop, std::chrono::milliseconds duration,
              const std::function<bool()> &wake);

    std::mutex mutex_;
    Spectrum spectrum_;
    double sampleRate_ = 48000.0;
    std::atomic<bool> active_{false};
    std::atomic<bool> restart_{false};
    std::atomic<unsigned long long> lastPacketMs_{0};
    std::mutex wakeMutex_;
    std::condition_variable_any wake_;
    std::atomic<unsigned long long> lastSoundMs_{0};
    std::jthread thread_;
  };

}
