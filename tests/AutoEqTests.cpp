#include "core/AutoEq.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <vector>

TEST_CASE("AutoEQ compressed entries parse")
{
  const char *text = "5.1 2\n"
                     "Mcrinacle\n"
                     "Win-ear\n"
                     "DModel One\n"
                     "A-6M105G5.5Q0.7P180G-3.3Q0.57I10000G-1.1Q0.7\n"
                     "A-6.7F6.3F2.8\n"
                     "R-0.3R-0.3\n"
                     "DModel Two\n"
                     "A-2P1000G2Q1\n";
  auto eqs = apo::ParseAutoEq(text);
  REQUIRE(eqs.size() == 2);
  REQUIRE(eqs[0].name == "Model One");
  REQUIRE(eqs[0].source == "crinacle");
  REQUIRE(eqs[0].category == "in-ear");
  REQUIRE(eqs[0].preampDb == -6.0);
  REQUIRE(eqs[0].bands.size() == 3);
  REQUIRE(eqs[0].bands[0].type == apo::Band::Type::LowShelf);
  REQUIRE(eqs[0].bands[1].gainDb == -3.3);
  REQUIRE(eqs[0].bands[2].type == apo::Band::Type::HighShelf);
  REQUIRE(eqs[1].bands[0].frequencyHz == 1000.0);
}

TEST_CASE("AutoEQ online index parses")
{
  const char *text =
      "# Index\n\n"
      "- [1MORE Aero (ANC Off)](./HypetheSonics/GRAS%20RA0045%20in-ear/"
      "1MORE%20Aero%20(ANC%20Off)) by HypetheSonics on GRAS RA0045\n"
      "- [1MORE ComfoBuds Mini](./DHRME/in-ear/1MORE%20ComfoBuds%20Mini) by "
      "DHRME\n";
  auto list = apo::ParseAutoEqIndex(text);
  REQUIRE(list.size() == 2);
  REQUIRE(list[0].name == "1MORE Aero (ANC Off)");
  REQUIRE(list[0].source == "HypetheSonics");
  REQUIRE(list[0].rig == "GRAS RA0045");
  REQUIRE(list[1].rig.empty());
  REQUIRE(apo::ParametricEqUrl(list[1]) ==
          std::string(apo::kAutoEqResultsUrl) +
              "DHRME/in-ear/1MORE%20ComfoBuds%20Mini/"
              "1MORE%20ComfoBuds%20Mini%20ParametricEQ.txt");
}

TEST_CASE("AutoEQ target names are readable")
{
  REQUIRE(apo::AutoEqTargetName("AutoEQCompressedHarman5.txt") == "Harman");
  REQUIRE(apo::AutoEqTargetName("AutoEQCompressedIEFBass5.txt") ==
          "IEF with bass boost");
  REQUIRE_NOTHROW(apo::AutoEqTargetName(L"日本語.txt"));
}

TEST_CASE("AutoEQ file search ignores non-ANSI names")
{
  std::filesystem::path dir =
      std::filesystem::temp_directory_path() / "apogui_tests" / "autoeq";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  std::ofstream(dir / L"日本語.txt") << "x";
  std::ofstream(dir / "AutoEQCompressedHarman5.txt") << "x";
  std::vector<std::filesystem::path> files;
  REQUIRE_NOTHROW(files = apo::FindAutoEqFiles(dir));
  REQUIRE(files.size() == 1);
}

TEST_CASE("AutoEQ bands with invalid values are clamped")
{
  auto eqs = apo::ParseAutoEq("5.1 2\nDModel\nA-2P1000G2Q0\n");
  REQUIRE(eqs.size() == 1);
  REQUIRE(eqs[0].bands[0].q == apo::kBandMinQ);
}
