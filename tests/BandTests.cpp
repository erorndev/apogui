#include <catch2/catch_test_macros.hpp>

#include "core/Band.h"

TEST_CASE("Band defaults are a flat peaking filter at 1 kHz")
{
  apo::Band b;
  REQUIRE(b.type == apo::Band::Type::Peaking);
  REQUIRE(b.frequencyHz == 1000.0);
  REQUIRE(b.gainDb == 0.0);
  REQUIRE(b.enabled);
}
