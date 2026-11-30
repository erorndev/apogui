#include <catch2/catch_test_macros.hpp>

#include "core/FirstRun.h"
#include "core/TextFile.h"

#include <filesystem>

namespace fs = std::filesystem;

namespace
{

  constexpr const char *kPeace =
      "Device: Speakers {00000000-0000-0000-0000-000000000001}\r\n"
      "Channel: all\r\n"
      "Preamp: -6 dB\r\n"
      "Filter 1: ON LSC Fc 105 Hz Gain 2 dB Q 0.7\r\n"
      "Filter 3: ON PK Fc 79.1 Hz Gain -1.6 dB Q 1.59\r\n";

  fs::path FreshDir(const char *name)
  {
    fs::path dir = fs::temp_directory_path() / "apogui_tests" / name;
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
  }

  void Write(const fs::path &path, const char *text)
  {
    REQUIRE(apo::WriteTextFileAtomic(path, text));
  }

}

TEST_CASE("Includes are followed relative to the including file")
{
  fs::path dir = FreshDir("resolve");
  Write(dir / "config.txt", "Include: peace.txt\r\n");
  Write(dir / "peace.txt", kPeace);

  apo::ApoConfig resolved = apo::LoadResolved(dir / "config.txt");
  REQUIRE(resolved.entries.size() == 5);
}

TEST_CASE("Import collects device, preamp and bands")
{
  fs::path dir = FreshDir("import");
  Write(dir / "config.txt", "Include: peace.txt\r\n");
  Write(dir / "peace.txt", kPeace);

  apo::ImportResult result =
      apo::ImportProfile(apo::LoadResolved(dir / "config.txt"));
  REQUIRE(result.unsupported.empty());
  REQUIRE(result.profile.device ==
          "Speakers {00000000-0000-0000-0000-000000000001}");
  REQUIRE(result.profile.preampDb == -6.0);
  REQUIRE(result.profile.bands.size() == 2);
}

TEST_CASE("Import flags lines it can't represent")
{
  apo::ApoConfig config =
      apo::ParseConfig("Filter 1: ON PK Fc 100 Hz Gain 1 dB Q 1\r\n"
                       "Channel: L\r\n"
                       "Preamp: -2 dB\r\n"
                       "GraphicEQ: 25 0; 40 1\r\n"
                       "# comment\r\n"
                       "\r\n");
  apo::ImportResult result = apo::ImportProfile(config);
  REQUIRE(result.unsupported.size() == 2);
}

TEST_CASE("Detects when config.txt stops including apogui.txt")
{
  fs::path dir = FreshDir("uses");
  Write(dir / "config.txt", "Include: peace.txt\r\n");
  REQUIRE_FALSE(apo::UsesApoGui(dir));
  REQUIRE_FALSE(apo::PointConfigToApoGui(dir));
  REQUIRE(apo::UsesApoGui(dir));
  REQUIRE(*apo::ReadTextFile(dir / "config.txt.apogui-backup") ==
          "Include: peace.txt\r\n");
  Write(dir / "config.txt", "# x\r\ninclude: APOGUI.TXT\r\n");
  REQUIRE(apo::UsesApoGui(dir));
}

TEST_CASE("Import takes a leading channel")
{
  apo::ApoConfig config =
      apo::ParseConfig("Channel: L R\r\n"
                       "Filter 1: ON PK Fc 100 Hz Gain 1 dB Q 1\r\n");
  apo::ImportResult result = apo::ImportProfile(config);
  REQUIRE(result.unsupported.empty());
  REQUIRE(result.profile.bands.empty());
  REQUIRE(result.profile.channels.size() == 1);
  REQUIRE(result.profile.channels[0].channel == "L R");
  REQUIRE(result.profile.channels[0].bands.size() == 1);
}

TEST_CASE("Delay, mute and invert round-trip through APO text")
{
  apo::Profile profile;
  profile.channels.push_back({"SUB", {}, 12.5, false, false});
  profile.channels.push_back({"RL RR", {}, 0.0, true, false});
  profile.channels.push_back({"C", {}, 0.0, false, true});
  apo::ApoConfig config = apo::ToApoConfig(profile);

  apo::ImportResult result = apo::ImportProfile(config);
  REQUIRE(result.unsupported.empty());
  REQUIRE(apo::FindChannel(result.profile, "SUB")->delayMs == 12.5);
  REQUIRE(apo::FindChannel(result.profile, "RL")->mute);
  REQUIRE(apo::FindChannel(result.profile, "RR")->mute);
  REQUIRE(apo::FindChannel(result.profile, "C")->invert);

  auto parsed = apo::ParseProfile(apo::SerializeProfile(profile));
  REQUIRE(parsed);
  REQUIRE(parsed->channels == profile.channels);
}

TEST_CASE("Import splits channel sections")
{
  apo::ApoConfig config =
      apo::ParseConfig("Filter 1: ON PK Fc 100 Hz Gain 1 dB Q 1\r\n"
                       "Channel: L\r\n"
                       "Filter 2: ON PK Fc 200 Hz Gain 2 dB Q 1\r\n"
                       "Channel: SUB\r\n"
                       "Filter 3: ON PK Fc 50 Hz Gain 3 dB Q 1\r\n"
                       "Channel: all\r\n"
                       "Filter 4: ON PK Fc 400 Hz Gain 4 dB Q 1\r\n");
  apo::ImportResult result = apo::ImportProfile(config);
  REQUIRE(result.unsupported.empty());
  REQUIRE(result.profile.bands.size() == 2);
  REQUIRE(result.profile.channels.size() == 2);
  REQUIRE(result.profile.channels[1].channel == "SUB");
  REQUIRE(result.profile.channels[1].bands[0].gainDb == 3.0);
}

TEST_CASE("First-time setup imports, backs up and switches config.txt")
{
  fs::path dir = FreshDir("setup");
  Write(dir / "config.txt", "Include: peace.txt\r\n");
  Write(dir / "peace.txt", kPeace);

  REQUIRE_FALSE(apo::RunFirstTimeSetup(dir));

  REQUIRE(*apo::ReadTextFile(dir / "config.txt") == "Include: apogui.txt\r\n");
  REQUIRE(*apo::ReadTextFile(dir / "config.txt.apogui-backup") ==
          "Include: peace.txt\r\n");
  REQUIRE(*apo::ReadTextFile(dir / "peace.txt") == kPeace);

  auto profile = apo::LoadProfile(dir / "apogui.yaml");
  REQUIRE(profile);
  REQUIRE(profile->bands.size() == 2);

  apo::ImportResult exported =
      apo::ImportProfile(apo::LoadResolved(dir / "config.txt"));
  REQUIRE(exported.profile == *profile);
}

TEST_CASE("First-time setup changes nothing when import is incomplete")
{
  fs::path dir = FreshDir("blocked");
  Write(dir / "config.txt", "GraphicEQ: 25 0; 40 1\r\n");

  auto error = apo::RunFirstTimeSetup(dir);
  REQUIRE(error);
  REQUIRE(*apo::ReadTextFile(dir / "config.txt") ==
          "GraphicEQ: 25 0; 40 1\r\n");
  REQUIRE_FALSE(fs::exists(dir / "apogui.yaml"));
  REQUIRE_FALSE(fs::exists(dir / "config.txt.apogui-backup"));
}

TEST_CASE("An existing backup is never overwritten")
{
  fs::path dir = FreshDir("backup");
  Write(dir / "config.txt", "Include: peace.txt\r\n");
  Write(dir / "peace.txt", kPeace);
  Write(dir / "config.txt.apogui-backup", "original\r\n");

  REQUIRE_FALSE(apo::RunFirstTimeSetup(dir));
  REQUIRE(*apo::ReadTextFile(dir / "config.txt.apogui-backup") ==
          "original\r\n");
  bool timestamped = false;
  for (const auto &entry : fs::directory_iterator(dir))
    timestamped |= entry.path().filename().wstring().starts_with(
        L"config.txt.apogui-backup-");
  REQUIRE(timestamped);
}

TEST_CASE("Fixing config.txt keeps existing lines and appends the include")
{
  fs::path dir = FreshDir("append");
  Write(dir / "config.txt", "Device: Speakers\r\nPreamp: -3 dB");
  REQUIRE_FALSE(apo::PointConfigToApoGui(dir));
  REQUIRE(*apo::ReadTextFile(dir / "config.txt") ==
          "Device: Speakers\r\nPreamp: -3 dB\r\nInclude: apogui.txt\r\n");
  REQUIRE(*apo::ReadTextFile(dir / "config.txt.apogui-backup") ==
          "Device: Speakers\r\nPreamp: -3 dB");

  REQUIRE_FALSE(apo::PointConfigToApoGui(dir));
  REQUIRE(*apo::ReadTextFile(dir / "config.txt") ==
          "Device: Speakers\r\nPreamp: -3 dB\r\nInclude: apogui.txt\r\n");

  Write(dir / "config.txt", "  include:  APOGUI.TXT \r\n");
  REQUIRE_FALSE(apo::PointConfigToApoGui(dir));
  REQUIRE(*apo::ReadTextFile(dir / "config.txt") ==
          "  include:  APOGUI.TXT \r\n");
}

TEST_CASE("Several device sections are reported instead of merged")
{
  apo::ImportResult second = apo::ImportProfile(
      apo::ParseConfig("Device: Speakers\r\n"
                       "Filter 1: ON PK Fc 100 Hz Gain 1 dB Q 1\r\n"
                       "Device: Headphones\r\n"
                       "Filter 2: ON PK Fc 200 Hz Gain 2 dB Q 1\r\n"));
  REQUIRE(second.unsupported.size() == 1);
  REQUIRE(second.unsupported[0] == "Device: Headphones");
  REQUIRE(second.profile.device == "Speakers");

  apo::ImportResult late = apo::ImportProfile(
      apo::ParseConfig("Filter 1: ON PK Fc 100 Hz Gain 1 dB Q 1\r\n"
                       "Device: Headphones\r\n"));
  REQUIRE(late.unsupported.size() == 1);
  REQUIRE(late.profile.device.empty());
}
