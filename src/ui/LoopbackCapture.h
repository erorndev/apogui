#pragma once

#include "dsp/Spectrum.h"

#include <atomic>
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
    std::vector<float> Bands(size_t bands, double minHz, double maxHz);
    bool Silent() const;

  private:
    void Run(std::stop_token stop);

    std::mutex mutex_;
    Spectrum spectrum_;
    double sampleRate_ = 48000.0;
    std::atomic<bool> active_{false};
    std::atomic<unsigned long long> lastSoundMs_{0};
    std::jthread thread_;
  };

}
