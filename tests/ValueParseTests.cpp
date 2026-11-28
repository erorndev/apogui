#include <catch2/catch_test_macros.hpp>

#include "core/ValueParse.h"

TEST_CASE("Frequencies accept Hz, k and kHz")
{
  REQUIRE(*apo::ParseFrequency("1000") == 1000.0);
  REQUIRE(*apo::ParseFrequency("2.5k") == 2500.0);
  REQUIRE(*apo::ParseFrequency("2.5 kHz") == 2500.0);
  REQUIRE(*apo::ParseFrequency("80 Hz") == 80.0);
  REQUIRE(*apo::ParseFrequency("1,5K") == 1500.0);
}

TEST_CASE("Frequencies reject junk and non-positive values")
{
  REQUIRE_FALSE(apo::ParseFrequency(""));
  REQUIRE_FALSE(apo::ParseFrequency("k"));
  REQUIRE_FALSE(apo::ParseFrequency("abc"));
  REQUIRE_FALSE(apo::ParseFrequency("0"));
  REQUIRE_FALSE(apo::ParseFrequency("-100"));
  REQUIRE_FALSE(apo::ParseFrequency("1.2.3"));
}

TEST_CASE("Gain accepts signs, comma decimals and dB")
{
  REQUIRE(*apo::ParseGain("+3") == 3.0);
  REQUIRE(*apo::ParseGain("-2.5 dB") == -2.5);
  REQUIRE(*apo::ParseGain("1,5") == 1.5);
  REQUIRE(*apo::ParseGain("0") == 0.0);
  REQUIRE_FALSE(apo::ParseGain(""));
  REQUIRE_FALSE(apo::ParseGain("+"));
  REQUIRE_FALSE(apo::ParseGain("loud"));
}

TEST_CASE("Q must be positive")
{
  REQUIRE(*apo::ParseQ("0.71") == 0.71);
  REQUIRE(*apo::ParseQ("2") == 2.0);
  REQUIRE_FALSE(apo::ParseQ("0"));
  REQUIRE_FALSE(apo::ParseQ("-1"));
  REQUIRE_FALSE(apo::ParseQ(""));
}
