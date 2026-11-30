#include <catch2/catch_test_macros.hpp>

#include "core/ApoConfig.h"

using apo::ApoConfig;
using apo::Band;
using apo::Preamp;

TEST_CASE("Parses preamp and filter lines")
{
  ApoConfig config =
      apo::ParseConfig("Preamp: -6.2 dB\n"
                       "Filter 1: ON PK Fc 105 Hz Gain -2.2 dB Q 0.70\n"
                       "Filter 2: ON LSC Fc 105 Hz Gain 5.0 dB Q 0.70\n");

  REQUIRE(config.entries.size() == 3);
  REQUIRE(std::get<Preamp>(config.entries[0]).gainDb == -6.2);

  const auto &pk = std::get<Band>(config.entries[1]);
  REQUIRE(pk.type == Band::Type::Peaking);
  REQUIRE(pk.frequencyHz == 105.0);
  REQUIRE(pk.gainDb == -2.2);
  REQUIRE(pk.q == 0.70);
  REQUIRE(pk.enabled);

  REQUIRE(std::get<Band>(config.entries[2]).type == Band::Type::LowShelf);
}

TEST_CASE("OFF filters parse as disabled")
{
  ApoConfig config =
      apo::ParseConfig("Filter: OFF HSC Fc 8000 Hz Gain 3 dB Q 0.7\n");
  const auto &band = std::get<Band>(config.entries[0]);
  REQUIRE_FALSE(band.enabled);
  REQUIRE(band.type == Band::Type::HighShelf);
}

TEST_CASE("Pass filters have no gain")
{
  ApoConfig config = apo::ParseConfig("Filter: ON HPQ Fc 30 Hz Q 0.71\n");
  const auto &band = std::get<Band>(config.entries[0]);
  REQUIRE(band.type == Band::Type::HighPass);
  REQUIRE(band.frequencyHz == 30.0);
}

TEST_CASE("Unmodeled lines are kept verbatim and in order")
{
  ApoConfig config =
      apo::ParseConfig("# my headphones\r\n"
                       "Device: Speakers\r\n"
                       "Channel: L\r\n"
                       "Filter: ON LS 6dB Fc 1000 Hz Gain 3 dB\r\n"
                       "Filter: ON PK Fc 1000 Hz Q 2\r\n");

  REQUIRE(config.entries.size() == 5);
  REQUIRE(std::get<std::string>(config.entries[0]) == "# my headphones");
  REQUIRE(std::get<std::string>(config.entries[1]) == "Device: Speakers");
  REQUIRE(std::get<std::string>(config.entries[2]) == "Channel: L");
  REQUIRE(std::get<std::string>(config.entries[3]) ==
          "Filter: ON LS 6dB Fc 1000 Hz Gain 3 dB");
  REQUIRE(std::get<std::string>(config.entries[4]) ==
          "Filter: ON PK Fc 1000 Hz Q 2");
}

TEST_CASE("Serializes to canonical text")
{
  ApoConfig config;
  config.entries.emplace_back(Preamp{-3.5});
  config.entries.emplace_back(std::string("Channel: L"));
  config.entries.emplace_back(
      Band{Band::Type::Peaking, 1000.0, 2.5, 1.41, true});
  config.entries.emplace_back(
      Band{Band::Type::LowPass, 18000.0, 0.0, 0.71, false});

  REQUIRE(apo::SerializeConfig(config) ==
          "Preamp: -3.5 dB\r\n"
          "Channel: L\r\n"
          "Filter 1: ON PK Fc 1000 Hz Gain 2.5 dB Q 1.41\r\n"
          "Filter 2: OFF LPQ Fc 18000 Hz Q 0.71\r\n");
}

TEST_CASE("Parse and serialize round-trip")
{
  const char *text = "Preamp: -6.2 dB\r\n"
                     "Include: other.txt\r\n"
                     "Filter 1: ON PK Fc 105 Hz Gain -2.2 dB Q 0.7\r\n"
                     "Filter 2: OFF HPQ Fc 20 Hz Q 0.71\r\n";
  ApoConfig config = apo::ParseConfig(text);
  REQUIRE(apo::SerializeConfig(config) == text);
  REQUIRE(apo::ParseConfig(apo::SerializeConfig(config)) == config);
}

TEST_CASE("Notch, band pass and all pass filters round-trip")
{
  std::string text = "Filter 1: ON NO Fc 50 Hz Q 30\r\nFilter 2: OFF BP Fc "
                     "1000 Hz Q 2\r\nFilter 3: ON AP Fc 200 Hz Q 0.7\r\n";
  auto config = apo::ParseConfig(text);
  REQUIRE(std::get<apo::Band>(config.entries[0]).type ==
          apo::Band::Type::Notch);
  REQUIRE(std::get<apo::Band>(config.entries[1]).type ==
          apo::Band::Type::BandPass);
  REQUIRE(std::get<apo::Band>(config.entries[2]).type ==
          apo::Band::Type::AllPass);
  REQUIRE(apo::SerializeConfig(config).starts_with(text));
}

TEST_CASE("Out-of-range filter values are clamped on parse")
{
  ApoConfig config =
      apo::ParseConfig("Filter 1: ON PK Fc 0 Hz Gain 90 dB Q 0\r\n"
                       "Filter 2: ON PK Fc 50000 Hz Gain -90 dB Q 500\r\n");
  REQUIRE(config.entries.size() == 2);
  const Band &low = std::get<Band>(config.entries[0]);
  REQUIRE(low.frequencyHz == apo::kBandMinFrequencyHz);
  REQUIRE(low.gainDb == apo::kBandMaxGainDb);
  REQUIRE(low.q == apo::kBandMinQ);
  const Band &high = std::get<Band>(config.entries[1]);
  REQUIRE(high.frequencyHz == apo::kBandMaxFrequencyHz);
  REQUIRE(high.gainDb == apo::kBandMinGainDb);
  REQUIRE(high.q == apo::kBandMaxQ);
}
