#include "dsp/Response.h"

#include "dsp/Biquad.h"

#include <cmath>
#include <numbers>

namespace apo
{
  namespace
  {

    template <typename Measure>
    double SumEnabledBands(const ApoConfig &config, double sampleRate,
                           Measure measure)
    {
      double total = 0.0;
      for (const ConfigEntry &entry : config.entries) {
        const auto *band = std::get_if<Band>(&entry);
        if (band && band->enabled)
          total += measure(MakeBiquad(*band, sampleRate));
      }
      return total;
    }

    double WrapDegrees(double degrees)
    {
      degrees = std::fmod(degrees + 180.0, 360.0);
      if (degrees < 0.0)
        degrees += 360.0;
      return degrees - 180.0;
    }

  }

  double ResponseDb(const ApoConfig &config, double frequencyHz,
                    double sampleRate)
  {
    double preamp = 0.0;
    for (const ConfigEntry &entry : config.entries) {
      if (const auto *gain = std::get_if<Preamp>(&entry))
        preamp += gain->gainDb;
    }
    return preamp + SumEnabledBands(config, sampleRate, [&](const Biquad &b) {
             return MagnitudeDb(b, frequencyHz, sampleRate);
           });
  }

  double PhaseDegrees(const ApoConfig &config, double frequencyHz,
                      double sampleRate)
  {
    double radians = SumEnabledBands(config, sampleRate, [&](const Biquad &b) {
      return PhaseRadians(b, frequencyHz, sampleRate);
    });
    return WrapDegrees(radians * 180.0 / std::numbers::pi);
  }

}