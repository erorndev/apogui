#include "ui/Appearance.h"

#include <dwmapi.h>

namespace apo {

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

void ApplyWindowAppearance(HWND hwnd, const Palette &palette) {
  BOOL dark = palette.dark ? TRUE : FALSE;
  DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark,
                        sizeof(dark));
  uint32_t rgb = palette.background.rgb;
  COLORREF caption = RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
  DwmSetWindowAttribute(hwnd, DWMWA_CAPTION_COLOR, &caption, sizeof(caption));
}

}
