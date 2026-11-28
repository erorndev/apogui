#include "dsp/Response.h"

#include "dsp/Biquad.h"

#include <cmath>

namespace apo {

double ResponseDb(const ApoConfig &config, double frequencyHz,
                  double sampleRate) {
  double total = 0.0;
  for (const ConfigEntry &entry : config.entries) {
    if (const auto *preamp = std::get_if<Preamp>(&entry)) {
      total += preamp->gainDb;
    } else if (const auto *band = std::get_if<Band>(&entry)) {
      if (band->enabled)
        total += MagnitudeDb(MakeBiquad(*band, sampleRate), frequencyHz,
                             sampleRate);
    }
  }
  return total;
}

double PhaseDegrees(const ApoConfig &config, double frequencyHz,
                    double sampleRate) {
  double total = 0.0;
  for (const ConfigEntry &entry : config.entries) {
    if (const auto *band = std::get_if<Band>(&entry)) {
      if (band->enabled)
        total += PhaseRadians(MakeBiquad(*band, sampleRate), frequencyHz,
                              sampleRate);
    }
  }
  double degrees = total * 180.0 / 3.14159265358979323846;
  degrees = std::fmod(degrees + 180.0, 360.0);
  if (degrees < 0.0)
    degrees += 360.0;
  return degrees - 180.0;
}

}
