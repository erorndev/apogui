#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace apo {

inline constexpr const char *kLatestReleaseUrl =
    "https://api.github.com/repos/erorndev/apogui/releases/latest";

struct Release {
  std::string version;
  std::string downloadUrl;
};

std::optional<Release> ParseLatestRelease(std::string_view json);
bool IsNewerVersion(std::string_view candidate, std::string_view current);

}
