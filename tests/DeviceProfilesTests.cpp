#include "core/DeviceProfiles.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>

namespace fs = std::filesystem;

namespace
{

  constexpr const char *kHeadphones =
      "Headphones {00000000-0000-0000-0000-00000000000A}";
  constexpr const char *kSpeakers =
      "Speakers {00000000-0000-0000-0000-00000000000B}";

  apo::Profile WithBand(const char *device, double gain)
  {
    apo::Profile profile;
    profile.device = device;
    profile.bands.push_back(
        {apo::Band::Type::Peaking, 1000.0, gain, 1.0, true});
    return profile;
  }

  std::vector<std::string> Lines(const apo::ApoConfig &config)
  {
    std::vector<std::string> lines;
    for (const auto &entry : config.entries) {
      if (const auto *raw = std::get_if<std::string>(&entry))
        lines.push_back(*raw);
    }
    return lines;
  }

}

TEST_CASE("Device keys are lowercase GUIDs")
{
  REQUIRE(apo::DeviceKey(kHeadphones) ==
          "00000000-0000-0000-0000-00000000000a");
  REQUIRE(apo::DeviceKey("Speakers").empty());
}

TEST_CASE("Without device profiles the generic EQ applies everywhere")
{
  apo::ApoConfig config =
      apo::BuildApoConfig(WithBand(kSpeakers, 2.0), {}, {kSpeakers}, true);
  REQUIRE(Lines(config).empty());
}

TEST_CASE("Device profiles get their own sections and the rest get generic")
{
  apo::Profile generic = WithBand("", 1.0);
  apo::ApoConfig config = apo::BuildApoConfig(
      generic, {WithBand(kHeadphones, 3.0)}, {kHeadphones, kSpeakers}, true);
  std::vector<std::string> lines = Lines(config);
  REQUIRE(lines.size() == 2);
  REQUIRE(lines[0] == std::string("Device: ") + kHeadphones);
  REQUIRE(lines[1] == std::string("Device: ") + kSpeakers);
}

TEST_CASE("Generic EQ is skipped when every device has its own")
{
  apo::ApoConfig config = apo::BuildApoConfig(
      WithBand("", 1.0), {WithBand(kHeadphones, 3.0)}, {kHeadphones}, true);
  REQUIRE(Lines(config).size() == 1);
}

TEST_CASE("Off writes nothing")
{
  apo::ApoConfig config = apo::BuildApoConfig(
      WithBand("", 1.0), {WithBand(kHeadphones, 3.0)}, {kHeadphones}, false);
  REQUIRE(config.entries.size() == 1);
}

TEST_CASE("Legacy single-device profiles migrate to a device file")
{
  fs::path dir = fs::temp_directory_path() / "apogui-tests" / "migrate";
  fs::remove_all(dir);
  apo::Profile generic = WithBand(kHeadphones, 3.0);
  REQUIRE(apo::MigrateLegacyDevice(dir, generic));
  REQUIRE(generic.bands.empty());
  REQUIRE(generic.device.empty());
  std::vector<apo::Profile> devices = apo::LoadDeviceProfiles(dir);
  REQUIRE(devices.size() == 1);
  REQUIRE(devices[0].bands[0].gainDb == 3.0);
  REQUIRE_FALSE(apo::MigrateLegacyDevice(dir, generic));
}
