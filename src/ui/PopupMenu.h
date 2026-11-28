#pragma once

#include "ui/Theme.h"

#include <windows.h>

namespace apo {

enum class MenuAnchor { TopLeft, BottomLeft };

HFONT CreateUiFont(int pixelHeight);
void FillRoundRect(HDC dc, const RECT &rect, float radius, COLORREF color);

UINT ShowPopupMenu(HWND owner, HMENU menu, POINT at, MenuAnchor anchor,
                   const Palette &palette);

}
