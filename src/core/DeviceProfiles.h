#pragma once

#include "core/ApoConfig.h"
#include "core/Profile.h"

#include <filesystem>
#include <string>
#include <vector>

namespace apo
{

  inline constexpr const char *kDeviceFolder = "apogui-devices";

  std::string DeviceKey(const std::string &apoName);
  std::filesystem::path DeviceProfilePath(const std::filesystem::path &dir,
                                          const std::string &apoName);
  std::vector<Profile> LoadDeviceProfiles(const std::filesystem::path &dir);
  bool MigrateLegacyDevice(const std::filesystem::path &dir, Profile &generic);
  ApoConfig BuildApoConfig(const Profile &generic,
                           const std::vector<Profile> &devices,
                           const std::vector<std::string> &activeDevices,
                           bool enabled);

}
