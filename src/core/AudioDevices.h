#pragma once

#include <string>
#include <vector>

namespace apo {

struct AudioDevice {
  std::wstring name;
  std::string apoName;
};

std::vector<AudioDevice> ListOutputDevices();
bool SameDevice(const std::string &a, const std::string &b);

}
