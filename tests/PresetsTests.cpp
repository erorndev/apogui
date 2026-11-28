#include "core/Presets.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>

namespace fs = std::filesystem;

namespace {

fs::path FreshDir(const char *name) {
  fs::path dir = fs::temp_directory_path() / "apogui-tests" / name;
  fs::remove_all(dir);
  return dir;
}

apo::Profile Sample() {
  apo::Profile profile;
  profile.device = "Speakers {00000000-0000-0000-0000-000000000001}";
  profile.channel = "L";
  profile.preset = "Old";
  profile.preampDb = -3.0;
  profile.bands.push_back({apo::Band::Type::Peaking, 100.0, 3.0, 1.0, true});
  return profile;
}

}

TEST_CASE("Preset names reject path characters") {
  REQUIRE(apo::IsValidPresetName(L"Valorant soft"));
  REQUIRE_FALSE(apo::IsValidPresetName(L""));
  REQUIRE_FALSE(apo::IsValidPresetName(L"a/b"));
  REQUIRE_FALSE(apo::IsValidPresetName(L"x:"));
  REQUIRE_FALSE(apo::IsValidPresetName(L" lead"));
  REQUIRE_FALSE(apo::IsValidPresetName(L"dot."));
}

TEST_CASE("Presets save only the equalizer and list sorted") {
  fs::path dir = FreshDir("presets");
  REQUIRE(apo::SavePreset(dir, L"rock", Sample()));
  REQUIRE(apo::SavePreset(dir, L"Bass", Sample()));
  REQUIRE(apo::ListPresets(dir) == std::vector<std::wstring>{L"Bass", L"rock"});

  auto loaded = apo::LoadPreset(dir, L"rock");
  REQUIRE(loaded);
  REQUIRE(loaded->device.empty());
  REQUIRE(loaded->channel.empty());
  REQUIRE(loaded->preset.empty());
  REQUIRE(loaded->bands == Sample().bands);
}

TEST_CASE("Presets rename and delete") {
  fs::path dir = FreshDir("rename");
  REQUIRE(apo::SavePreset(dir, L"a", Sample()));
  REQUIRE(apo::SavePreset(dir, L"b", Sample()));
  REQUIRE_FALSE(apo::RenamePreset(dir, L"a", L"b"));
  REQUIRE(apo::RenamePreset(dir, L"a", L"c"));
  REQUIRE(apo::DeletePreset(dir, L"b"));
  REQUIRE(apo::ListPresets(dir) == std::vector<std::wstring>{L"c"});
}

TEST_CASE("Clip-safe preamp offsets the loudest boost") {
  apo::Profile profile = Sample();
  REQUIRE(apo::ClipSafePreampDb(profile) == -3.0);
  profile.bands[0].gainDb = -4.0;
  REQUIRE(apo::ClipSafePreampDb(profile) == 0.0);
}

TEST_CASE("Profile keeps channel, preset and clipping flag") {
  apo::Profile profile = Sample();
  profile.preventClipping = true;
  auto parsed = apo::ParseProfile(apo::SerializeProfile(profile));
  REQUIRE(parsed);
  REQUIRE(*parsed == profile);

  apo::ApoConfig config = apo::ToApoConfig(profile);
  REQUIRE(std::get<std::string>(config.entries[1]) == "Channel: L");
}

TEST_CASE("A switched-off profile writes no filters") {
  apo::Profile profile = Sample();
  profile.enabled = false;
  auto parsed = apo::ParseProfile(apo::SerializeProfile(profile));
  REQUIRE(parsed);
  REQUIRE_FALSE(parsed->enabled);
  apo::ApoConfig config = apo::ToApoConfig(profile);
  REQUIRE(config.entries.size() == 1);
  REQUIRE(std::holds_alternative<std::string>(config.entries[0]));
}
