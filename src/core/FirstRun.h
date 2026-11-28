#pragma once

#include "core/ApoConfig.h"
#include "core/Profile.h"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace apo
{

  inline constexpr const char *kProfileFile = "apogui.yaml";
  inline constexpr const char *kApoFile = "apogui.txt";
  inline constexpr const char *kConfigFile = "config.txt";
  inline constexpr const char *kBackupFile = "config.txt.apogui-backup";

  struct ImportResult {
    Profile profile;
    std::vector<std::string> unsupported;
  };

  ApoConfig LoadResolved(const std::filesystem::path &file);
  ImportResult ImportProfile(const ApoConfig &resolved);
  std::optional<std::string>
  RunFirstTimeSetup(const std::filesystem::path &dir);
  bool UsesApoGui(const std::filesystem::path &dir);
  std::optional<std::string>
  PointConfigToApoGui(const std::filesystem::path &dir);

}
