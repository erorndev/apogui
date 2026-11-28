#pragma once

#include "ui/Brushes.h"
#include "ui/Theme.h"

#include <d2d1_1.h>
#include <wrl/client.h>

#include <map>
#include <utility>

namespace apo {

class Glass {
public:
  void DrawBackdrop(ID2D1DeviceContext *ctx, const D2D1_SIZE_F &size);
  void DrawPanel(ID2D1DeviceContext *ctx, Brushes &brushes,
                 const D2D1_RECT_F &rect);

private:
  void DrawGlow(ID2D1DeviceContext *ctx, Color color, D2D1_POINT_2F center,
                float radius);

  std::map<std::pair<uint32_t, float>,
           Microsoft::WRL::ComPtr<ID2D1RadialGradientBrush>>
      glows_;
};

}
