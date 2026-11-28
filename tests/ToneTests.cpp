#include "core/Tone.h"

#include <catch2/catch_test_macros.hpp>

TEST_CASE("Tone adds, adjusts and removes its band")
{
  std::vector<apo::Band> bands;
  apo::AdjustTone(bands, apo::Tone::Bass, apo::kToneStepDb);
  REQUIRE(bands.size() == 1);
  REQUIRE(bands[0].type == apo::Band::Type::LowShelf);
  apo::AdjustTone(bands, apo::Tone::Bass, apo::kToneStepDb);
  REQUIRE(apo::ToneGain(bands, apo::Tone::Bass) == 3.0);
  apo::AdjustTone(bands, apo::Tone::Treble, -apo::kToneStepDb);
  REQUIRE(bands.size() == 2);
  apo::AdjustTone(bands, apo::Tone::Bass, -3.0);
  REQUIRE(bands.size() == 1);
  REQUIRE(apo::ToneGain(bands, apo::Tone::Treble) == -1.5);
}

TEST_CASE("Tone gain is limited")
{
  std::vector<apo::Band> bands;
  apo::AdjustTone(bands, apo::Tone::Vocals, 40.0);
  REQUIRE(apo::ToneGain(bands, apo::Tone::Vocals) == 12.0);
}
