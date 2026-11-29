#pragma once

#include "ui/Gdi.h"

#include <windows.h>

namespace apo
{

  enum class MenuAnchor { TopLeft, BottomLeft };

  UINT ShowPopupMenu(HWND owner, HMENU menu, POINT at, MenuAnchor anchor,
                     const Palette &palette, const RECT *button = nullptr);

}
