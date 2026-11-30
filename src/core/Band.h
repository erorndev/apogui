#pragma once

#include <optional>
#include <string_view>

namespace apo
{

  struct Band {
    enum class Type {
      Peaking,
      LowShelf,
      HighShelf,
      LowPass,
      HighPass,
      Notch,
      BandPass,
      AllPass
    };

    Type type = Type::Peaking;
    double frequencyHz = 1000.0;
    double gainDb = 0.0;
    double q = 0.707;
    bool enabled = true;

    bool operator==(const Band &) const = default;
  };

  inline constexpr double kBandMinFrequencyHz = 1.0;
  inline constexpr double kBandMaxFrequencyHz = 24000.0;
  inline constexpr double kBandMinGainDb = -30.0;
  inline constexpr double kBandMaxGainDb = 30.0;
  inline constexpr double kBandMinQ = 0.01;
  inline constexpr double kBandMaxQ = 100.0;

  inline constexpr Band::Type kBandTypes[] = {
      Band::Type::Peaking,  Band::Type::LowShelf, Band::Type::HighShelf,
      Band::Type::LowPass,  Band::Type::HighPass, Band::Type::Notch,
      Band::Type::BandPass, Band::Type::AllPass,
  };

  std::string_view TypeCode(Band::Type type);
  std::optional<Band::Type> TypeFromCode(std::string_view code);
  bool HasGain(Band::Type type);
  bool SanitizeBand(Band &band);

}
