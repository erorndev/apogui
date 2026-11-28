#include "dsp/Response.h"

#include "dsp/Biquad.h"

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

}
