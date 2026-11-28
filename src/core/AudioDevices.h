#pragma once

#include <optional>
#include <string>
#include <vector>

namespace apo
{

  struct AudioDevice {
    std::wstring name;
    std::string apoName;
  };

  std::vector<AudioDevice> ListOutputDevices();
  std::optional<AudioDevice> DefaultOutputDevice();
  bool SameDevice(const std::string &a, const std::string &b);
  bool ApoInstalledOn(const std::string &apoName);
  std::wstring DeviceDisplayName(const std::string &apoName);

}
