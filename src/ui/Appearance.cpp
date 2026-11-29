#include "ui/Appearance.h"

#include "ui/Gdi.h"

#include <dwmapi.h>

#include <array>

namespace apo
{
  namespace
  {

    constexpr wchar_t kPersonalizeKey[] =
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
    constexpr wchar_t kAccentKey[] =
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Accent";
    constexpr int kAccentLight2Index = 1;
    constexpr int kAccentDark1Index = 4;
    constexpr WORD kAllowDarkModeForWindowOrdinal = 133;
    constexpr WORD kSetPreferredAppModeOrdinal = 135;
    constexpr WORD kFlushMenuThemesOrdinal = 136;

    std::optional<uint32_t> AccentShade(int index)
    {
      std::array<BYTE, 32> palette{};
      DWORD size = static_cast<DWORD>(palette.size());
      if (RegGetValueW(HKEY_CURRENT_USER, kAccentKey, L"AccentPalette",
                       RRF_RT_REG_BINARY, nullptr, palette.data(),
                       &size) != ERROR_SUCCESS ||
          size < palette.size())
        return std::nullopt;
      const BYTE *rgba = palette.data() + index * 4;
      return (uint32_t{rgba[0]} << 16) | (uint32_t{rgba[1]} << 8) | rgba[2];
    }

  }

  bool SystemPrefersDark()
  {
    DWORD value = 1;
    DWORD size = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, kPersonalizeKey, L"AppsUseLightTheme",
                     RRF_RT_REG_DWORD, nullptr, &value, &size) != ERROR_SUCCESS)
      return false;
    return value == 0;
  }

  SystemAccents ReadSystemAccents()
  {
    return {AccentShade(kAccentLight2Index), AccentShade(kAccentDark1Index)};
  }

  void AllowDarkMenus()
  {
    HMODULE uxtheme =
        LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!uxtheme)
      return;
    using SetPreferredAppMode = int(WINAPI *)(int);
    using FlushMenuThemes = void(WINAPI *)();
    auto setMode = reinterpret_cast<SetPreferredAppMode>(
        GetProcAddress(uxtheme, MAKEINTRESOURCEA(kSetPreferredAppModeOrdinal)));
    auto flush = reinterpret_cast<FlushMenuThemes>(
        GetProcAddress(uxtheme, MAKEINTRESOURCEA(kFlushMenuThemesOrdinal)));
    constexpr int kAllowDark = 1;
    if (setMode)
      setMode(kAllowDark);
    if (flush)
      flush();
  }

  Palette BuildPalette(const ThemeChoice &choice)
  {
    Palette palette = choice.dark ? theme::kDark : theme::kLight;
    if (choice.background) {
      uint32_t background =
          ReadableBackground(*choice.background, palette.label.rgb);
      palette.background.rgb = background;
      palette.secondaryLabel.rgb = ReadableInk(palette.secondaryLabel.rgb,
                                               palette.label.rgb, background);
      palette.error.rgb =
          ReadableInk(palette.error.rgb, palette.label.rgb, background);
    }
    if (choice.accent)
      palette.accent.rgb = *choice.accent;
    palette.onAccent = Color{InkOn(palette.accent.rgb)};
    return palette;
  }

  void ApplyWindowAppearance(HWND hwnd, const Palette &palette)
  {
    if (HMODULE uxtheme = GetModuleHandleW(L"uxtheme.dll")) {
      using AllowDarkModeForWindow = bool(WINAPI *)(HWND, bool);
      if (auto allow = reinterpret_cast<AllowDarkModeForWindow>(GetProcAddress(
              uxtheme, MAKEINTRESOURCEA(kAllowDarkModeForWindowOrdinal))))
        allow(hwnd, palette.dark);
    }
    BOOL dark = palette.dark ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark,
                          sizeof(dark));
    COLORREF caption = ToColorRef(palette.background.rgb);
    DwmSetWindowAttribute(hwnd, DWMWA_CAPTION_COLOR, &caption, sizeof(caption));
  }

}
