#pragma once

#include "ui/Theme.h"

#include <windows.h>

namespace apo {

bool SystemPrefersDark();
void ApplyWindowAppearance(HWND hwnd, const Palette &palette);

}
