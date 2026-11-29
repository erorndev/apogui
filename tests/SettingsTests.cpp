#include "core/Settings.h"

#include <catch2/catch_test_macros.hpp>

TEST_CASE("Settings round-trip hotkeys")
{
  apo::Settings settings;
  settings.power = apo::Hotkey{3, 0x45, {}};
  settings.showSpectrum = false;
  apo::SetPresetHotkey(settings, "Rock", apo::Hotkey{2, 0x31, {}});
  apo::SetPresetHotkey(settings, "Vocal: soft", apo::Hotkey{6, 0x70, {}});

  auto parsed = apo::ParseSettings(apo::SerializeSettings(settings));
  REQUIRE(parsed);
  REQUIRE(*parsed == settings);
}

TEST_CASE("Preset hotkeys follow renames and removals")
{
  apo::Settings settings;
  apo::SetPresetHotkey(settings, "a", apo::Hotkey{2, 0x31, {}});
  apo::RenamePresetHotkey(settings, "a", "b");
  REQUIRE(apo::FindPresetHotkey(settings, "a") == nullptr);
  REQUIRE(apo::FindPresetHotkey(settings, "b")->key == 0x31);
  apo::SetPresetHotkey(settings, "b", std::nullopt);
  REQUIRE(settings.presets.empty());
}

TEST_CASE("Empty or broken settings fall back")
{
  REQUIRE(apo::ParseSettings("") == apo::Settings{});
  REQUIRE_FALSE(apo::ParseSettings("power_hotkey: 3"));
}

TEST_CASE("Hex colors parse and format")
{
  REQUIRE(apo::ParseHexColor("#4CC2FF") == 0x4CC2FFu);
  REQUIRE(apo::ParseHexColor("4cc2ff") == 0x4CC2FFu);
  REQUIRE(apo::FormatHexColor(0x0067C0) == "#0067C0");
  REQUIRE_FALSE(apo::ParseHexColor(""));
  REQUIRE_FALSE(apo::ParseHexColor("#12345"));
  REQUIRE_FALSE(apo::ParseHexColor("#1234567"));
  REQUIRE_FALSE(apo::ParseHexColor("#ZZZZZZ"));
  REQUIRE_FALSE(apo::ParseHexColor("+-1234"));
}

TEST_CASE("Theme settings round-trip and reject invalid colors")
{
  apo::Settings settings;
  settings.theme.accentRgb = 0x4CC2FF;
  settings.theme.backgroundRgb = 0x18181B;

  std::string yaml = apo::SerializeSettings(settings);
  auto parsed = apo::ParseSettings(yaml);
  REQUIRE(parsed);
  REQUIRE(*parsed == settings);

  REQUIRE_FALSE(apo::ParseSettings("accent_color: \"#ZZZZZZ\"\n"));
  REQUIRE_FALSE(apo::ParseSettings("background_color: \"123\"\n"));

  std::string defaults = apo::SerializeSettings(apo::Settings{});
  REQUIRE(defaults.find("accent_color") == std::string::npos);
  REQUIRE(defaults.find("background_color") == std::string::npos);
}

TEST_CASE("Retired backdrop keys are ignored")
{
  auto legacy = apo::ParseSettings("mica: true\nbackdrop: \"mica_alt\"\n");
  REQUIRE(legacy);
  REQUIRE(legacy->theme == apo::ThemeSettings{});
}