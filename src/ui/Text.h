#pragma once

#include <d2d1_1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <map>
#include <string_view>

namespace apo {

class Text {
public:
  bool Initialize();
  void Draw(ID2D1DeviceContext *ctx, std::wstring_view text,
            const D2D1_RECT_F &rect, ID2D1Brush *brush, float size);

private:
  IDWriteTextFormat *Format(float size);

  Microsoft::WRL::ComPtr<IDWriteFactory> factory_;
  std::map<float, Microsoft::WRL::ComPtr<IDWriteTextFormat>> formats_;
};

}
