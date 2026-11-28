#pragma once

#include <d2d1_1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <map>
#include <string>
#include <string_view>
#include <tuple>

namespace apo
{

  struct TextStyle {
    float size = 13.0f;
    DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL;
    DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING;
    bool icon = false;
  };

  class Text
  {
  public:
    bool Initialize();
    void Draw(ID2D1DeviceContext *ctx, std::wstring_view text,
              const D2D1_RECT_F &rect, ID2D1Brush *brush,
              const TextStyle &style);
    float Measure(std::wstring_view text, const TextStyle &style);

  private:
    IDWriteTextFormat *Format(const TextStyle &style);
    void LoadEmbeddedFont();

    Microsoft::WRL::ComPtr<IDWriteFactory> factory_;
    Microsoft::WRL::ComPtr<IUnknown> fontLoader_;
    Microsoft::WRL::ComPtr<IDWriteFontCollection> collection_;
    std::wstring family_ = L"Segoe UI";
    std::map<std::tuple<float, int, int, bool>,
             Microsoft::WRL::ComPtr<IDWriteTextFormat>>
        formats_;
  };

}
