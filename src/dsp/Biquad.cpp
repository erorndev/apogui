#include "dsp/Biquad.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace apo
{

  Biquad MakeBiquad(const Band &band, double sampleRate)
  {
    if (!std::isfinite(band.frequencyHz) || !std::isfinite(band.gainDb) ||
        !std::isfinite(band.q) || !std::isfinite(sampleRate) ||
        sampleRate <= 0.0 || band.q <= 0.0 || band.frequencyHz <= 0.0 ||
        band.frequencyHz >= sampleRate / 2.0)
      return Biquad{};

    const double w0 = 2.0 * std::numbers::pi * band.frequencyHz / sampleRate;
    const double cosW = std::cos(w0);
    const double alpha = std::sin(w0) / (2.0 * band.q);
    const double a = std::pow(10.0, band.gainDb / 40.0);
    const double sqrtA2Alpha = 2.0 * std::sqrt(a) * alpha;

    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a0 = 1.0, a1 = 0.0, a2 = 0.0;

    switch (band.type) {
    case Band::Type::Peaking:
      b0 = 1.0 + alpha * a;
      b1 = -2.0 * cosW;
      b2 = 1.0 - alpha * a;
      a0 = 1.0 + alpha / a;
      a1 = -2.0 * cosW;
      a2 = 1.0 - alpha / a;
      break;
    case Band::Type::LowShelf:
      b0 = a * ((a + 1.0) - (a - 1.0) * cosW + sqrtA2Alpha);
      b1 = 2.0 * a * ((a - 1.0) - (a + 1.0) * cosW);
      b2 = a * ((a + 1.0) - (a - 1.0) * cosW - sqrtA2Alpha);
      a0 = (a + 1.0) + (a - 1.0) * cosW + sqrtA2Alpha;
      a1 = -2.0 * ((a - 1.0) + (a + 1.0) * cosW);
      a2 = (a + 1.0) + (a - 1.0) * cosW - sqrtA2Alpha;
      break;
    case Band::Type::HighShelf:
      b0 = a * ((a + 1.0) + (a - 1.0) * cosW + sqrtA2Alpha);
      b1 = -2.0 * a * ((a - 1.0) + (a + 1.0) * cosW);
      b2 = a * ((a + 1.0) + (a - 1.0) * cosW - sqrtA2Alpha);
      a0 = (a + 1.0) - (a - 1.0) * cosW + sqrtA2Alpha;
      a1 = 2.0 * ((a - 1.0) - (a + 1.0) * cosW);
      a2 = (a + 1.0) - (a - 1.0) * cosW - sqrtA2Alpha;
      break;
    case Band::Type::LowPass:
      b0 = (1.0 - cosW) / 2.0;
      b1 = 1.0 - cosW;
      b2 = (1.0 - cosW) / 2.0;
      a0 = 1.0 + alpha;
      a1 = -2.0 * cosW;
      a2 = 1.0 - alpha;
      break;
    case Band::Type::HighPass:
      b0 = (1.0 + cosW) / 2.0;
      b1 = -(1.0 + cosW);
      b2 = (1.0 + cosW) / 2.0;
      a0 = 1.0 + alpha;
      a1 = -2.0 * cosW;
      a2 = 1.0 - alpha;
      break;
    case Band::Type::Notch:
      b0 = 1.0;
      b1 = -2.0 * cosW;
      b2 = 1.0;
      a0 = 1.0 + alpha;
      a1 = -2.0 * cosW;
      a2 = 1.0 - alpha;
      break;
    case Band::Type::BandPass:
      b0 = alpha;
      b1 = 0.0;
      b2 = -alpha;
      a0 = 1.0 + alpha;
      a1 = -2.0 * cosW;
      a2 = 1.0 - alpha;
      break;
    case Band::Type::AllPass:
      b0 = 1.0 - alpha;
      b1 = -2.0 * cosW;
      b2 = 1.0 + alpha;
      a0 = 1.0 + alpha;
      a1 = -2.0 * cosW;
      a2 = 1.0 - alpha;
      break;
    }

    Biquad result{b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0};
    if (!std::isfinite(result.b0) || !std::isfinite(result.b1) ||
        !std::isfinite(result.b2) || !std::isfinite(result.a1) ||
        !std::isfinite(result.a2))
      return Biquad{};
    return result;
  }

  namespace
  {

    std::complex<double> TransferAt(const Biquad &biquad, double frequencyHz,
                                    double sampleRate)
    {
      const double w = 2.0 * std::numbers::pi * frequencyHz / sampleRate;
      const std::complex<double> z1 = std::polar(1.0, -w);
      const std::complex<double> z2 = z1 * z1;
      const std::complex<double> num =
          biquad.b0 + biquad.b1 * z1 + biquad.b2 * z2;
      const std::complex<double> den = 1.0 + biquad.a1 * z1 + biquad.a2 * z2;
      return num / den;
    }

  }

  double MagnitudeDb(const Biquad &biquad, double frequencyHz,
                     double sampleRate)
  {
    double magnitude = std::abs(TransferAt(biquad, frequencyHz, sampleRate));
    return 20.0 * std::log10(std::max(magnitude, 1e-6));
  }

  double PhaseRadians(const Biquad &biquad, double frequencyHz,
                      double sampleRate)
  {
    return std::arg(TransferAt(biquad, frequencyHz, sampleRate));
  }

}