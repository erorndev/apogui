#include "core/Settings.h"

#include <catch2/catch_test_macros.hpp>

TEST_CASE("Settings round-trip hotkeys") {
  apo::Settings settings;
  settings.power = apo::Hotkey{3, 0x45, {}};
  settings.showSpectrum = false;
  apo::SetPresetHotkey(settings, "Rock", apo::Hotkey{2, 0x31, {}});
  apo::SetPresetHotkey(settings, "Vocal: soft", apo::Hotkey{6, 0x70, {}});

  auto parsed = apo::ParseSettings(apo::SerializeSettings(settings));
  REQUIRE(parsed);
  REQUIRE(*parsed == settings);
}

TEST_CASE("Preset hotkeys follow renames and removals") {
  apo::Settings settings;
  apo::SetPresetHotkey(settings, "a", apo::Hotkey{2, 0x31, {}});
  apo::RenamePresetHotkey(settings, "a", "b");
  REQUIRE(apo::FindPresetHotkey(settings, "a") == nullptr);
  REQUIRE(apo::FindPresetHotkey(settings, "b")->key == 0x31);
  apo::SetPresetHotkey(settings, "b", std::nullopt);
  REQUIRE(settings.presets.empty());
}

TEST_CASE("Empty or broken settings fall back") {
  REQUIRE(apo::ParseSettings("") == apo::Settings{});
  REQUIRE_FALSE(apo::ParseSettings("power_hotkey: 3"));
}
