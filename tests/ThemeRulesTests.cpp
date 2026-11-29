#include "core/ThemeRules.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

namespace
{

  apo::SystemAccents Accents() { return {0x4CC2FFu, 0x0067C0u}; }

}

TEST_CASE("Luminance and ink follow the contrast rule")
{
  REQUIRE(apo::RelativeLuminance(0x000000) == 0.0);
  REQUIRE(apo::RelativeLuminance(0xFFFFFF) == Catch::Approx(1.0));
  REQUIRE(apo::InkOn(0x4CC2FF) == apo::kInkDarkRgb);
  REQUIRE(apo::InkOn(0x0067C0) == apo::kInkLightRgb);
}

TEST_CASE("Defaults follow the system theme and accent")
{
  apo::ThemeChoice dark = apo::ChooseTheme({}, true, Accents());
  REQUIRE(dark.dark);
  REQUIRE_FALSE(dark.background);
  REQUIRE(dark.accent == 0x4CC2FFu);

  apo::ThemeChoice light = apo::ChooseTheme({}, false, Accents());
  REQUIRE_FALSE(light.dark);
  REQUIRE(light.accent == 0x0067C0u);
}

TEST_CASE("A custom background decides light or dark")
{
  apo::ThemeSettings theme;
  theme.backgroundRgb = 0xF3F3F3;
  REQUIRE_FALSE(apo::ChooseTheme(theme, true, Accents()).dark);

  theme.backgroundRgb = 0x18181B;
  REQUIRE(apo::ChooseTheme(theme, false, Accents()).dark);
}

TEST_CASE("Overrides win over the system accent")
{
  apo::ThemeSettings theme;
  theme.accentRgb = 0xFF99A4;
  REQUIRE(apo::ChooseTheme(theme, true, Accents()).accent == 0xFF99A4u);
}

TEST_CASE("Missing system accent leaves the built-in accent")
{
  apo::ThemeChoice choice = apo::ChooseTheme({}, true, {});
  REQUIRE_FALSE(choice.accent);
}

TEST_CASE("Customization is detected")
{
  apo::ThemeSettings theme;
  REQUIRE_FALSE(apo::IsCustomized(theme));
  theme.accentRgb = 0x4CC2FF;
  REQUIRE(apo::IsCustomized(theme));
}
TEST_CASE("Mid-gray backgrounds are pushed to readable contrast")
{
  REQUIRE(apo::ContrastRatio(0x000000, 0xFFFFFF) == Catch::Approx(21.0));
  uint32_t dark = apo::ReadableBackground(0x767676, 0xF5F5F5);
  REQUIRE(apo::ContrastRatio(dark, 0xF5F5F5) >= apo::kMinTextContrast);
  REQUIRE(apo::RelativeLuminance(dark) < apo::RelativeLuminance(0x767676));
  uint32_t light = apo::ReadableBackground(0x909090, 0x111111);
  REQUIRE(apo::ContrastRatio(light, 0x111111) >= apo::kMinTextContrast);
  REQUIRE(apo::ReadableBackground(0x121212, 0xF5F5F5) == 0x121212u);
}

TEST_CASE("Secondary ink moves toward the label until readable")
{
  uint32_t ink = apo::ReadableInk(0xA3A3A3, 0xF5F5F5, 0x3A3A3A);
  REQUIRE(apo::ContrastRatio(ink, 0x3A3A3A) >= apo::kMinTextContrast);
  REQUIRE(apo::ReadableInk(0xA3A3A3, 0xF5F5F5, 0x000000) == 0xA3A3A3u);
}
