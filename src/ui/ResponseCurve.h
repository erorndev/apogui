#pragma once

#include "core/ApoConfig.h"
#include "ui/Brushes.h"
#include "ui/Text.h"

#include <d2d1_1.h>

namespace apo {

void DrawResponseCurve(ID2D1DeviceContext *ctx, Text &text, Brushes &brushes,
                       const ApoConfig &config, const D2D1_RECT_F &rect);

}
