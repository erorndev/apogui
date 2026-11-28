#pragma once

#include "core/ApoConfig.h"

#include <filesystem>
#include <optional>

namespace apo
{

  std::optional<ApoConfig> LoadConfig(const std::filesystem::path &path);
  bool SaveConfig(const std::filesystem::path &path, const ApoConfig &config);

}
