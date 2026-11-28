#include "core/AutoEq.h"

#include <catch2/catch_test_macros.hpp>

TEST_CASE("AutoEQ compressed entries parse") {
  const char *text = "5.1 2\n"
                     "Mcrinacle\n"
                     "Win-ear\n"
                     "DModel One\n"
                     "A-6M105G5.5Q0.7P180G-3.3Q0.57I10000G-1.1Q0.7\n"
                     "A-6.7F6.3F2.8\n"
                     "R-0.3R-0.3\n"
                     "DModel Two\n"
                     "A-2P1000G2Q1\n";
  auto eqs = apo::ParseAutoEq(text);
  REQUIRE(eqs.size() == 2);
  REQUIRE(eqs[0].name == "Model One");
  REQUIRE(eqs[0].source == "crinacle");
  REQUIRE(eqs[0].category == "in-ear");
  REQUIRE(eqs[0].preampDb == -6.0);
  REQUIRE(eqs[0].bands.size() == 3);
  REQUIRE(eqs[0].bands[0].type == apo::Band::Type::LowShelf);
  REQUIRE(eqs[0].bands[1].gainDb == -3.3);
  REQUIRE(eqs[0].bands[2].type == apo::Band::Type::HighShelf);
  REQUIRE(eqs[1].bands[0].frequencyHz == 1000.0);
}

TEST_CASE("AutoEQ target names are readable") {
  REQUIRE(apo::AutoEqTargetName("AutoEQCompressedHarman5.txt") == "Harman");
  REQUIRE(apo::AutoEqTargetName("AutoEQCompressedIEFBass5.txt") ==
          "IEF with bass boost");
}
