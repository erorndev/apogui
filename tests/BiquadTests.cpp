#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "dsp/Biquad.h"
#include "dsp/Response.h"

#include <cmath>

using apo::Band;
using Catch::Matchers::WithinAbs;

namespace
{

  constexpr double kRate = 48000.0;

  double Db(Band band, double frequencyHz)
  {
    return apo::MagnitudeDb(apo::MakeBiquad(band, kRate), frequencyHz, kRate);
  }

}

TEST_CASE("Peaking filter hits its gain at the center frequency")
{
  Band band{Band::Type::Peaking, 1000.0, 6.0, 1.41, true};
  REQUIRE_THAT(Db(band, 1000.0), WithinAbs(6.0, 1e-9));
  REQUIRE_THAT(Db(band, 20.0), WithinAbs(0.0, 0.05));
  REQUIRE_THAT(Db(band, 20000.0), WithinAbs(0.0, 0.05));
}

TEST_CASE("Shelves reach half their gain at the corner")
{
  Band low{Band::Type::LowShelf, 1000.0, 8.0, 0.707, true};
  REQUIRE_THAT(Db(low, 1000.0), WithinAbs(4.0, 1e-9));
  REQUIRE_THAT(Db(low, 20.0), WithinAbs(8.0, 0.05));
  REQUIRE_THAT(Db(low, 20000.0), WithinAbs(0.0, 0.05));

  Band high{Band::Type::HighShelf, 1000.0, -8.0, 0.707, true};
  REQUIRE_THAT(Db(high, 1000.0), WithinAbs(-4.0, 1e-9));
  REQUIRE_THAT(Db(high, 20.0), WithinAbs(0.0, 0.05));
  REQUIRE_THAT(Db(high, 20000.0), WithinAbs(-8.0, 0.1));
}

TEST_CASE("Pass filters are 20log10(Q) at the cutoff")
{
  const double q = 1.0 / std::sqrt(2.0);
  const double expected = 20.0 * std::log10(q);

  Band lp{Band::Type::LowPass, 1000.0, 0.0, q, true};
  REQUIRE_THAT(Db(lp, 1000.0), WithinAbs(expected, 1e-9));
  REQUIRE_THAT(Db(lp, 20.0), WithinAbs(0.0, 0.01));

  Band hp{Band::Type::HighPass, 1000.0, 0.0, q, true};
  REQUIRE_THAT(Db(hp, 1000.0), WithinAbs(expected, 1e-9));
  REQUIRE_THAT(Db(hp, 20000.0), WithinAbs(0.0, 0.01));
}

TEST_CASE("Response sums preamp and enabled bands only")
{
  apo::ApoConfig config;
  config.entries.emplace_back(apo::Preamp{-3.0});
  config.entries.emplace_back(std::string("Channel: L"));
  config.entries.emplace_back(
      Band{Band::Type::Peaking, 1000.0, 6.0, 4.0, true});
  config.entries.emplace_back(
      Band{Band::Type::Peaking, 1000.0, 12.0, 4.0, false});

  REQUIRE_THAT(apo::ResponseDb(config, 1000.0, kRate), WithinAbs(3.0, 1e-9));
  REQUIRE_THAT(apo::ResponseDb(config, 20.0, kRate), WithinAbs(-3.0, 0.01));
}

TEST_CASE("Notch, band pass and all pass have the expected shape")
{
  Band notch{Band::Type::Notch, 1000.0, 0.0, 5.0, true};
  REQUIRE(Db(notch, 1000.0) < -40.0);
  REQUIRE_THAT(Db(notch, 100.0), WithinAbs(0.0, 0.1));
  Band pass{Band::Type::BandPass, 1000.0, 0.0, 1.0, true};
  REQUIRE_THAT(Db(pass, 1000.0), WithinAbs(0.0, 0.1));
  REQUIRE(Db(pass, 50.0) < -20.0);
  Band all{Band::Type::AllPass, 1000.0, 0.0, 0.7, true};
  REQUIRE_THAT(Db(all, 300.0), WithinAbs(0.0, 0.01));
  REQUIRE_THAT(Db(all, 5000.0), WithinAbs(0.0, 0.01));
}

TEST_CASE("Invalid bands pass audio through instead of producing NaN")
{
  Band zeroQ{Band::Type::Peaking, 1000.0, 6.0, 0.0, true};
  Band negativeQ{Band::Type::LowPass, 1000.0, 0.0, -1.0, true};
  Band zeroHz{Band::Type::HighShelf, 0.0, 6.0, 0.7, true};
  Band aboveNyquist{Band::Type::Peaking, 30000.0, 6.0, 1.0, true};
  Band infinite{Band::Type::Peaking, 1000.0, INFINITY, 1.0, true};
  for (const Band &band : {zeroQ, negativeQ, zeroHz, aboveNyquist, infinite}) {
    double db = Db(band, 1000.0);
    REQUIRE(std::isfinite(db));
    REQUIRE_THAT(db, WithinAbs(0.0, 1e-9));
  }
}
