#pragma once

#include "ui/Theme.h"

#include <windows.h>

namespace apo {

Palette SystemPalette();
void ApplyWindowAppearance(HWND hwnd, const Palette &palette);

}
