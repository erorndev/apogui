#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace apo
{

  inline constexpr const char *kLatestReleaseUrl =
      "https://api.github.com/repos/erorndev/apogui/releases/latest";
  inline constexpr std::string_view kReleaseDownloadPrefix =
      "https://github.com/erorndev/apogui/releases/download/";
  inline constexpr size_t kMaxUpdateBytes = 50 * 1024 * 1024;

  struct Release {
    std::string version;
    std::string downloadUrl;
    std::string checksumUrl;
  };

  std::optional<Release> ParseLatestRelease(std::string_view json);
  std::optional<std::string> ParseSha256(std::string_view text);
  bool IsNewerVersion(std::string_view candidate, std::string_view current);

}
