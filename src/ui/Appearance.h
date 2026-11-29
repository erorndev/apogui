#pragma once

#include "core/ThemeRules.h"
#include "ui/Theme.h"

#include <windows.h>

namespace apo
{

  void AllowDarkMenus();
  bool SystemPrefersDark();
  SystemAccents ReadSystemAccents();
  Palette BuildPalette(const ThemeChoice &choice);
  void ApplyWindowAppearance(HWND hwnd, const Palette &palette);

}
