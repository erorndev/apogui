#include "core/PeaceImport.h"

#include <catch2/catch_test_macros.hpp>

namespace
{

  constexpr const char *kPeace = "[Frequencies]\r\n"
                                 "Frequency1=105\r\n"
                                 "Frequency2=250\r\n"
                                 "Frequency3=1000\r\n"
                                 "Frequency5=8000\r\n"
                                 "[Gains]\r\n"
                                 "Gain1=2\r\n"
                                 "Gain5=-1.5\r\n"
                                 "[Qualities]\r\n"
                                 "Quality1=0.7\r\n"
                                 "Quality2=1.5\r\n"
                                 "[Filters]\r\n"
                                 "Filter1=14\r\n"
                                 "Filter5=15\r\n"
                                 "[Disabled]\r\n"
                                 "Disabled3=1\r\n"
                                 "[General]\r\n"
                                 "PreAmp=-4.5\r\n"
                                 "[Gains2]\r\n"
                                 "Gain1=0\r\n";

}

TEST_CASE("Peace presets import bands, types and preamp")
{
  apo::ImportResult result = apo::ImportPeace(kPeace);
  REQUIRE(result.unsupported.empty());
  REQUIRE(result.profile.preampDb == -4.5);
  REQUIRE(result.profile.bands.size() == 3);

  const apo::Band &low = result.profile.bands[0];
  REQUIRE(low.type == apo::Band::Type::LowShelf);
  REQUIRE(low.frequencyHz == 105.0);
  REQUIRE(low.gainDb == 2.0);
  REQUIRE(low.q == 0.7);

  REQUIRE(result.profile.bands[1].type == apo::Band::Type::Peaking);
  REQUIRE(result.profile.bands[1].gainDb == 0.0);
  REQUIRE(result.profile.bands[1].q == 1.5);
  REQUIRE(result.profile.bands[2].type == apo::Band::Type::HighShelf);
  REQUIRE(result.profile.bands[2].q == 1.0);
}

TEST_CASE("Peace import flags what it can't represent")
{
  apo::ImportResult result = apo::ImportPeace("[Frequencies]\r\n"
                                              "Frequency1=100\r\n"
                                              "[Filters]\r\n"
                                              "Filter1=6\r\n"
                                              "[Gains3]\r\n"
                                              "Gain1=2\r\n");
  REQUIRE(result.profile.bands.empty());
  REQUIRE(result.unsupported.size() == 2);
}

TEST_CASE("Peace speaker gains become channel sections")
{
  apo::ImportResult result = apo::ImportPeace("[Frequencies]\r\n"
                                              "Frequency1=100\r\n"
                                              "Frequency2=1000\r\n"
                                              "[Gains]\r\n"
                                              "Gain1=1\r\n"
                                              "[Gains4]\r\n"
                                              "Gain1=0\r\n"
                                              "Gain2=5\r\n"
                                              "[Speakers]\r\n"
                                              "SpeakerTargets4=SUB\r\n");
  REQUIRE(result.unsupported.empty());
  REQUIRE(result.profile.bands.size() == 2);
  REQUIRE(result.profile.channels.size() == 1);
  REQUIRE(result.profile.channels[0].channel == "SUB");
  REQUIRE(result.profile.channels[0].bands.size() == 1);
  REQUIRE(result.profile.channels[0].bands[0].gainDb == 5.0);
}
