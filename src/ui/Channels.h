#pragma once

#include <string>

namespace apo
{

  struct ChannelChoice {
    const char *code;
    const wchar_t *label;
  };

  inline constexpr ChannelChoice kChannels[] = {
      {"", L"All channels"}, {"L", L"Left"},        {"R", L"Right"},
      {"C", L"Center"},      {"SUB", L"Subwoofer"}, {"RL", L"Rear left"},
      {"RR", L"Rear right"}, {"SL", L"Side left"},  {"SR", L"Side right"},
  };

  inline std::wstring ChannelText(const std::string &code)
  {
    for (const ChannelChoice &choice : kChannels) {
      if (code == choice.code)
        return choice.label;
    }
    return L"Channels " + std::wstring(code.begin(), code.end());
  }

}
