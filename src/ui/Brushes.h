#pragma once

#include <d2d1_1.h>
#include <wrl/client.h>

#include <cstdint>
#include <map>
#include <utility>

namespace apo {

class Brushes {
public:
  ID2D1SolidColorBrush *Get(ID2D1DeviceContext *ctx, uint32_t rgb,
                            float alpha = 1.0f);

private:
  std::map<std::pair<uint32_t, float>,
           Microsoft::WRL::ComPtr<ID2D1SolidColorBrush>>
      cache_;
};

}
