#pragma once

#include "core/Profile.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace apo
{

  inline constexpr const char *kPresetFolder = "apogui-presets";

  bool IsValidPresetName(std::wstring_view name);
  std::filesystem::path PresetPath(const std::filesystem::path &folder,
                                   std::wstring_view name);
  std::vector<std::wstring> ListPresets(const std::filesystem::path &folder);
  std::optional<Profile> LoadPreset(const std::filesystem::path &folder,
                                    std::wstring_view name);
  bool SavePreset(const std::filesystem::path &folder, std::wstring_view name,
                  const Profile &profile);
  bool RenamePreset(const std::filesystem::path &folder, std::wstring_view from,
                    std::wstring_view to);
  bool DeletePreset(const std::filesystem::path &folder,
                    std::wstring_view name);

}
