#pragma once

#include "ui/Theme.h"

#include <windows.h>

namespace apo {

enum class MenuAnchor { TopLeft, BottomLeft };

UINT ShowPopupMenu(HWND owner, HMENU menu, POINT at, MenuAnchor anchor,
                   const Palette &palette);

}
