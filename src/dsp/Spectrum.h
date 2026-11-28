#pragma once

#include <cstddef>
#include <vector>

struct kiss_fftr_state;

namespace apo
{

  class Spectrum
  {
  public:
    explicit Spectrum(size_t fftSize = 4096);
    ~Spectrum();
    Spectrum(const Spectrum &) = delete;
    Spectrum &operator=(const Spectrum &) = delete;

    void Push(const float *samples, size_t count);
    std::vector<float> Bands(double sampleRate, size_t bands, double minHz,
                             double maxHz);

  private:
    size_t size_;
    std::vector<float> ring_;
    size_t write_ = 0;
    std::vector<float> window_;
    float windowGain_ = 1.0f;
    kiss_fftr_state *fft_ = nullptr;
  };

}
