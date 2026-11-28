#include "core/DeviceProfiles.h"

#include "core/StringUtil.h"

#include <algorithm>
#include <cctype>
#include <system_error>

namespace apo
{
  namespace
  {

    bool HasKey(const std::vector<Profile> &profiles, const std::string &key)
    {
      return std::ranges::any_of(profiles, [&](const Profile &p) {
        return DeviceKey(p.device) == key;
      });
    }

  }

  std::string DeviceKey(const std::string &apoName)
  {
    size_t open = apoName.rfind('{');
    size_t close = apoName.rfind('}');
    if (open == std::string::npos || close == std::string::npos || close < open)
      return {};
    std::string key =
        ToLower(std::string_view(apoName).substr(open + 1, close - open - 1));
    bool isGuid = std::ranges::all_of(key, [](char c) {
      return std::isxdigit(static_cast<unsigned char>(c)) || c == '-';
    });
    return isGuid ? key : std::string();
  }

  std::filesystem::path DeviceProfilePath(const std::filesystem::path &dir,
                                          const std::string &apoName)
  {
    std::string key = DeviceKey(apoName);
    if (key.empty())
      return {};
    return dir / kDeviceFolder / (key + ".yaml");
  }

  std::vector<Profile> LoadDeviceProfiles(const std::filesystem::path &dir)
  {
    std::vector<Profile> profiles;
    std::error_code ec;
    for (const auto &entry :
         std::filesystem::directory_iterator(dir / kDeviceFolder, ec)) {
      if (entry.path().extension() != ".yaml")
        continue;
      auto profile = LoadProfile(entry.path());
      if (profile && !DeviceKey(profile->device).empty())
        profiles.push_back(std::move(*profile));
    }
    std::ranges::sort(profiles, {}, &Profile::device);
    return profiles;
  }

  bool MigrateLegacyDevice(const std::filesystem::path &dir, Profile &generic)
  {
    if (DeviceKey(generic.device).empty())
      return false;
    std::filesystem::path path = DeviceProfilePath(dir, generic.device);
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
      std::filesystem::create_directories(path.parent_path(), ec);
      Profile device = generic;
      device.enabled = true;
      if (!SaveProfile(path, device))
        return false;
    }
    Profile flat;
    flat.enabled = generic.enabled;
    generic = flat;
    return true;
  }

  ApoConfig BuildApoConfig(const Profile &generic,
                           const std::vector<Profile> &devices,
                           const std::vector<std::string> &activeDevices,
                           bool enabled)
  {
    ApoConfig config;
    if (!enabled) {
      config.entries.emplace_back(std::string("# Equalizer off"));
      return config;
    }
    auto append = [&](Profile profile) {
      profile.enabled = true;
      for (ConfigEntry &entry : ToApoConfig(profile).entries)
        config.entries.push_back(std::move(entry));
    };
    for (const Profile &device : devices)
      append(device);

    Profile rest = generic;
    if (devices.empty()) {
      rest.device.clear();
      append(rest);
      return config;
    }
    std::string others;
    for (const std::string &name : activeDevices) {
      if (HasKey(devices, DeviceKey(name)))
        continue;
      others += (others.empty() ? "" : "; ") + name;
    }
    if (!others.empty()) {
      rest.device = others;
      append(rest);
    }
    return config;
  }

}
