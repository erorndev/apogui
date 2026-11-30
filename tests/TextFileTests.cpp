#include <catch2/catch_test_macros.hpp>

#include "core/TextFile.h"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace
{

  fs::path TempFile(const char *name)
  {
    fs::path dir = fs::temp_directory_path() / "apogui_tests";
    fs::create_directories(dir);
    return dir / name;
  }

}

TEST_CASE("Reading strips a leading UTF-8 BOM")
{
  fs::path path = TempFile("bom.txt");
  {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << "\xEF\xBB\xBFInclude: apogui.txt\r\n";
  }
  REQUIRE(*apo::ReadTextFile(path) == "Include: apogui.txt\r\n");
}

TEST_CASE("Atomic writes replace content and skip identical files")
{
  fs::path path = TempFile("atomic.txt");
  REQUIRE(apo::WriteTextFileAtomic(path, "one\r\n"));
  REQUIRE(apo::WriteTextFileAtomic(path, "two\r\n"));
  REQUIRE(*apo::ReadTextFile(path) == "two\r\n");
  auto before = fs::last_write_time(path);
  REQUIRE(apo::WriteTextFileAtomic(path, "two\r\n"));
  REQUIRE(fs::last_write_time(path) == before);
  REQUIRE_FALSE(fs::exists(TempFile("atomic.txt.tmp")));
}
