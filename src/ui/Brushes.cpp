#include "ui/Brushes.h"

namespace apo {

ID2D1SolidColorBrush *Brushes::Get(ID2D1DeviceContext *ctx, uint32_t rgb,
                                   float alpha) {
  auto key = std::make_pair(rgb, alpha);
  auto it = cache_.find(key);
  if (it != cache_.end())
    return it->second.Get();

  Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
  if (FAILED(ctx->CreateSolidColorBrush(D2D1::ColorF(rgb, alpha), &brush)))
    return nullptr;
  return cache_.emplace(key, brush).first->second.Get();
}

}
