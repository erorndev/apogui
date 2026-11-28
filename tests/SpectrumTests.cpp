#include "dsp/Spectrum.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <numbers>
#include <vector>

TEST_CASE("Spectrum finds a full-scale sine at its frequency")
{
  constexpr double kRate = 48000.0;
  apo::Spectrum spectrum(4096);
  std::vector<float> sine(4096);
  for (size_t i = 0; i < sine.size(); ++i)
    sine[i] = static_cast<float>(
        std::sin(2.0 * std::numbers::pi * 1000.0 * i / kRate));
  spectrum.Push(sine.data(), sine.size());

  std::vector<float> bands = spectrum.Bands(kRate, 60, 20.0, 20000.0);
  size_t loudest = 0;
  for (size_t b = 1; b < bands.size(); ++b) {
    if (bands[b] > bands[loudest])
      loudest = b;
  }
  double center = 20.0 * std::pow(1000.0, (loudest + 0.5) / 60.0);
  REQUIRE(center > 850.0);
  REQUIRE(center < 1180.0);
  REQUIRE_THAT(bands[loudest], Catch::Matchers::WithinAbs(0.0, 1.5));
  REQUIRE(bands[5] < -60.0f);
}

TEST_CASE("Silence stays at the floor")
{
  apo::Spectrum spectrum(1024);
  std::vector<float> bands = spectrum.Bands(48000.0, 10, 20.0, 20000.0);
  for (float db : bands)
    REQUIRE(db <= -100.0f);
}
