#pragma once

#include "ui/Theme.h"

#include <d2d1_1.h>
#include <wrl/client.h>

#include <cstdint>
#include <map>
#include <utility>

namespace apo
{

  class Brushes
  {
  public:
    ID2D1SolidColorBrush *Get(ID2D1DeviceContext *ctx, Color color);

  private:
    std::map<std::pair<uint32_t, float>,
             Microsoft::WRL::ComPtr<ID2D1SolidColorBrush>>
        cache_;
    Microsoft::WRL::ComPtr<ID2D1DeviceContext> context_;
  };

}
