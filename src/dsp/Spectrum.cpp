#include "dsp/Spectrum.h"

#include <kiss_fftr.h>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace apo
{
  namespace
  {

    constexpr float kFloorDb = -120.0f;

  }

  Spectrum::Spectrum(size_t fftSize)
      : size_(fftSize), ring_(fftSize, 0.0f), window_(fftSize)
  {
    float sum = 0.0f;
    for (size_t i = 0; i < size_; ++i) {
      window_[i] = 0.5f - 0.5f * std::cos(2.0f * std::numbers::pi_v<float> *
                                          static_cast<float>(i) /
                                          static_cast<float>(size_ - 1));
      sum += window_[i];
    }
    windowGain_ = 2.0f / sum;
    fft_ = kiss_fftr_alloc(static_cast<int>(size_), 0, nullptr, nullptr);
  }

  Spectrum::~Spectrum() { kiss_fftr_free(fft_); }

  void Spectrum::Push(const float *samples, size_t count)
  {
    for (size_t i = 0; i < count; ++i) {
      ring_[write_] = samples[i];
      write_ = (write_ + 1) % size_;
    }
  }

  std::vector<float> Spectrum::Bands(double sampleRate, size_t bands,
                                     double minHz, double maxHz)
  {
    std::vector<float> input(size_);
    for (size_t i = 0; i < size_; ++i)
      input[i] = ring_[(write_ + i) % size_] * window_[i];
    std::vector<kiss_fft_cpx> output(size_ / 2 + 1);
    kiss_fftr(fft_, input.data(), output.data());

    std::vector<float> magnitude(output.size());
    for (size_t i = 0; i < output.size(); ++i)
      magnitude[i] = std::hypot(output[i].r, output[i].i) * windowGain_;

    double binHz = sampleRate / static_cast<double>(size_);
    std::vector<float> out(bands, kFloorDb);
    for (size_t b = 0; b < bands; ++b) {
      double lo =
          minHz * std::pow(maxHz / minHz, static_cast<double>(b) / bands);
      double hi =
          minHz * std::pow(maxHz / minHz, static_cast<double>(b + 1) / bands);
      size_t first = static_cast<size_t>(std::floor(lo / binHz));
      size_t last = static_cast<size_t>(std::ceil(hi / binHz));
      first = std::clamp<size_t>(first, 1, magnitude.size() - 1);
      last = std::clamp<size_t>(last, first + 1, magnitude.size());
      float peak = 0.0f;
      for (size_t i = first; i < last; ++i)
        peak = std::max(peak, magnitude[i]);
      out[b] =
          peak > 0.0f ? std::max(kFloorDb, 20.0f * std::log10(peak)) : kFloorDb;
    }
    return out;
  }

}
