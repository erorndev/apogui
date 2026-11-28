#include <catch2/catch_test_macros.hpp>

#include "core/ConfigFile.h"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace
{

  fs::path TempDir()
  {
    fs::path dir = fs::temp_directory_path() / "apogui_tests";
    fs::create_directories(dir);
    return dir;
  }

}

TEST_CASE("Loading a missing file returns nothing")
{
  REQUIRE_FALSE(apo::LoadConfig(TempDir() / "does_not_exist.txt"));
}

TEST_CASE("Save then load returns the same config")
{
  fs::path path = TempDir() / "roundtrip.txt";
  apo::ApoConfig config =
      apo::ParseConfig("Device: Headphones\r\n"
                       "Preamp: -6 dB\r\n"
                       "Filter 1: ON LSC Fc 105 Hz Gain 2 dB Q 0.7\r\n");

  REQUIRE(apo::SaveConfig(path, config));
  auto loaded = apo::LoadConfig(path);
  REQUIRE(loaded);
  REQUIRE(*loaded == config);
  REQUIRE_FALSE(fs::exists(path.string() + ".tmp"));

  fs::remove(path);
}

TEST_CASE("Saving replaces an existing file")
{
  fs::path path = TempDir() / "replace.txt";
  {
    std::ofstream out(path, std::ios::binary);
    out << "Preamp: 0 dB\r\n";
  }

  apo::ApoConfig config;
  config.entries.emplace_back(apo::Preamp{-3.0});
  REQUIRE(apo::SaveConfig(path, config));
  REQUIRE(*apo::LoadConfig(path) == config);

  fs::remove(path);
}
