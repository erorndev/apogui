#pragma once

#include "ui/Theme.h"

#include <windows.h>

namespace apo
{

  void AllowDarkMenus();
  Palette SystemPalette();
  void ApplyWindowAppearance(HWND hwnd, const Palette &palette);

}
