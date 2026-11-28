#include "core/ApoInstall.h"

#include <windows.h>

#include <string>

namespace apo
{

  std::optional<std::filesystem::path> FindConfigDirectory()
  {
    constexpr const wchar_t *kKey = L"SOFTWARE\\EqualizerAPO";
    constexpr const wchar_t *kValue = L"ConfigPath";

    DWORD size = 0;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, kKey, kValue, RRF_RT_REG_SZ, nullptr,
                     nullptr, &size) != ERROR_SUCCESS)
      return std::nullopt;

    std::wstring value(size / sizeof(wchar_t), L'\0');
    if (RegGetValueW(HKEY_LOCAL_MACHINE, kKey, kValue, RRF_RT_REG_SZ, nullptr,
                     value.data(), &size) != ERROR_SUCCESS)
      return std::nullopt;

    value.resize(size / sizeof(wchar_t));
    while (!value.empty() && value.back() == L'\0')
      value.pop_back();
    if (value.empty())
      return std::nullopt;
    return std::filesystem::path(value);
  }

}
