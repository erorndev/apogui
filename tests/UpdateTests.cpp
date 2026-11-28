#include "core/Update.h"

#include <catch2/catch_test_macros.hpp>

TEST_CASE("Latest release JSON gives the tag and exe url")
{
  const char *json =
      R"({"tag_name": "v0.3.0", "assets": [)"
      R"({"browser_download_url": "https://x/notes.txt"},)"
      R"({"browser_download_url": "https://evil.example/ApoGUI.exe"},)"
      R"({"browser_download_url": "https://github.com/erorndev/apogui/releases/download/v0.3.0/ApoGUI.exe"}]})";
  auto release = apo::ParseLatestRelease(json);
  REQUIRE(release);
  REQUIRE(release->version == "v0.3.0");
  REQUIRE(release->downloadUrl == "https://github.com/erorndev/apogui/"
                                  "releases/download/v0.3.0/ApoGUI.exe");
  REQUIRE_FALSE(apo::ParseLatestRelease(
      R"({"tag_name": "v1", "assets": [{"browser_download_url": "https://x/ApoGUI.exe"}]})"));
  REQUIRE_FALSE(apo::ParseLatestRelease(R"({"tag_name": "v1"})"));
}

TEST_CASE("Versions compare numerically")
{
  REQUIRE(apo::IsNewerVersion("v0.10.0", "0.9.5"));
  REQUIRE(apo::IsNewerVersion("v1.0.0", "0.2.0"));
  REQUIRE_FALSE(apo::IsNewerVersion("v0.2.0", "0.2.0"));
  REQUIRE_FALSE(apo::IsNewerVersion("v0.1.9", "0.2.0"));
}
