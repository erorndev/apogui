#include "core/Band.h"

#include "core/StringUtil.h"

#include <algorithm>
#include <cmath>

namespace apo
{

  std::string_view TypeCode(Band::Type type)
  {
    switch (type) {
    case Band::Type::Peaking:
      return "PK";
    case Band::Type::LowShelf:
      return "LSC";
    case Band::Type::HighShelf:
      return "HSC";
    case Band::Type::LowPass:
      return "LPQ";
    case Band::Type::HighPass:
      return "HPQ";
    case Band::Type::Notch:
      return "NO";
    case Band::Type::BandPass:
      return "BP";
    case Band::Type::AllPass:
      return "AP";
    }
    return "PK";
  }

  std::optional<Band::Type> TypeFromCode(std::string_view code)
  {
    for (Band::Type type : kBandTypes) {
      if (IEquals(code, TypeCode(type)))
        return type;
    }
    return std::nullopt;
  }

  bool HasGain(Band::Type type)
  {
    return type == Band::Type::Peaking || type == Band::Type::LowShelf ||
           type == Band::Type::HighShelf;
  }

  bool SanitizeBand(Band &band)
  {
    if (!std::isfinite(band.frequencyHz) || !std::isfinite(band.gainDb) ||
        !std::isfinite(band.q))
      return false;
    band.frequencyHz =
        std::clamp(band.frequencyHz, kBandMinFrequencyHz, kBandMaxFrequencyHz);
    band.gainDb = std::clamp(band.gainDb, kBandMinGainDb, kBandMaxGainDb);
    band.q = std::clamp(band.q, kBandMinQ, kBandMaxQ);
    return true;
  }

}
