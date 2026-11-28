#include "ui/Appearance.h"

#include <dwmapi.h>

#include <array>
#include <optional>

namespace apo {
namespace {

constexpr int kAccentLight2 = 1;
constexpr int kAccentDark1 = 4;

bool SystemPrefersDark() {
  DWORD value = 1;
  DWORD size = sizeof(value);
  if (RegGetValueW(
          HKEY_CURRENT_USER,
          L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
          L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &value,
          &size) != ERROR_SUCCESS)
    return false;
  return value == 0;
}

std::optional<uint32_t> AccentShade(int index) {
  std::array<BYTE, 32> palette{};
  DWORD size = static_cast<DWORD>(palette.size());
  if (RegGetValueW(HKEY_CURRENT_USER,
                   L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\"
                   L"Accent",
                   L"AccentPalette", RRF_RT_REG_BINARY, nullptr,
                   palette.data(), &size) != ERROR_SUCCESS ||
      size < palette.size())
    return std::nullopt;
  const BYTE *rgba = palette.data() + index * 4;
  return (uint32_t{rgba[0]} << 16) | (uint32_t{rgba[1]} << 8) | rgba[2];
}

}

Palette SystemPalette() {
  bool dark = SystemPrefersDark();
  Palette palette = dark ? theme::kDark : theme::kLight;
  if (auto accent = AccentShade(dark ? kAccentLight2 : kAccentDark1))
    palette.accent.rgb = *accent;
  return palette;
}

void ApplyWindowAppearance(HWND hwnd, const Palette &palette) {
  BOOL dark = palette.dark ? TRUE : FALSE;
  DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark,
                        sizeof(dark));
  uint32_t rgb = palette.background.rgb;
  COLORREF caption = RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
  DwmSetWindowAttribute(hwnd, DWMWA_CAPTION_COLOR, &caption, sizeof(caption));
}

}
