#include "core/Profile.h"

#include <catch2/catch_test_macros.hpp>

TEST_CASE("Crossfeed round-trips and writes a filtered cross path")
{
  apo::Profile profile;
  profile.crossfeed = 2;
  auto parsed = apo::ParseProfile(apo::SerializeProfile(profile));
  REQUIRE(parsed);
  REQUIRE(parsed->crossfeed == 2);
  std::vector<std::string> raw;
  bool lowPass = false;
  for (const auto &entry : apo::ToApoConfig(profile).entries) {
    if (const auto *line = std::get_if<std::string>(&entry))
      raw.push_back(*line);
    if (const auto *band = std::get_if<apo::Band>(&entry))
      lowPass |= band->type == apo::Band::Type::LowPass;
  }
  REQUIRE(lowPass);
  REQUIRE(raw.back().starts_with("Copy: L="));
  REQUIRE(apo::EqualizerOnly(profile).crossfeed == 0);
}

#include "core/Profile.h"

using apo::Band;
using apo::Profile;

namespace
{

  Profile Sample()
  {
    Profile profile;
    profile.device = "Speakers {00000000-0000-0000-0000-000000000001}";
    profile.preampDb = -6.0;
    profile.bands.push_back({Band::Type::LowShelf, 105.0, 2.0, 0.7, true});
    profile.bands.push_back({Band::Type::Peaking, 2767.7, 3.1, 2.47, false});
    profile.bands.push_back({Band::Type::HighPass, 20.0, 0.0, 0.71, true});
    return profile;
  }

}

TEST_CASE("Profile YAML round-trips")
{
  Profile profile = Sample();
  auto parsed = apo::ParseProfile(apo::SerializeProfile(profile));
  REQUIRE(parsed);
  REQUIRE(*parsed == profile);
}

TEST_CASE("Profile YAML reads hand-written files")
{
  auto profile = apo::ParseProfile("preamp: -3.5\n"
                                   "bands:\n"
                                   "  - type: PK\n"
                                   "    frequency: 1000\n"
                                   "    gain: 2.5\n"
                                   "    q: 1.41\n"
                                   "  - type: LPQ\n"
                                   "    frequency: 18000\n"
                                   "    q: 0.71\n"
                                   "    enabled: false\n");
  REQUIRE(profile);
  REQUIRE(profile->preampDb == -3.5);
  REQUIRE(profile->bands.size() == 2);
  REQUIRE(profile->bands[0].enabled);
  REQUIRE(profile->bands[0].gainDb == 2.5);
  REQUIRE(profile->bands[1].type == Band::Type::LowPass);
  REQUIRE_FALSE(profile->bands[1].enabled);
}

TEST_CASE("Empty or minimal YAML gives a flat profile")
{
  auto profile = apo::ParseProfile("preamp: 0\n");
  REQUIRE(profile);
  REQUIRE(profile->bands.empty());
}

TEST_CASE("Invalid profile YAML is rejected")
{
  REQUIRE_FALSE(apo::ParseProfile("bands: [ {type: XX, frequency: 1, q: 1} ]"));
  REQUIRE_FALSE(apo::ParseProfile(
      "bands:\n  - type: PK\n    frequency: 1000\n    q: 1\n"));
  REQUIRE_FALSE(apo::ParseProfile("preamp: loud\n"));
  REQUIRE_FALSE(apo::ParseProfile("- just\n- a list\n"));
  REQUIRE_FALSE(apo::ParseProfile("preamp: [unclosed\n"));
}

TEST_CASE("Profile exports to APO text")
{
  REQUIRE(apo::SerializeConfig(apo::ToApoConfig(Sample())) ==
          "Device: Speakers "
          "{00000000-0000-0000-0000-000000000001}\r\n"
          "Preamp: -6 dB\r\n"
          "Filter 1: ON LSC Fc 105 Hz Gain 2 dB Q 0.7\r\n"
          "Filter 2: OFF PK Fc 2767.7 Hz Gain 3.1 dB Q 2.47\r\n"
          "Filter 3: ON HPQ Fc 20 Hz Q 0.71\r\n");
}
