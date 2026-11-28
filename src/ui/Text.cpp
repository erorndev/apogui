#include "ui/Text.h"

namespace apo {

bool Text::Initialize() {
  return SUCCEEDED(DWriteCreateFactory(
      DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
      reinterpret_cast<IUnknown **>(factory_.GetAddressOf())));
}

void Text::Draw(ID2D1DeviceContext *ctx, std::wstring_view text,
                const D2D1_RECT_F &rect, ID2D1Brush *brush, float size) {
  IDWriteTextFormat *format = Format(size);
  if (!format)
    return;
  ctx->DrawText(text.data(), static_cast<UINT32>(text.size()), format, rect,
                brush, D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

IDWriteTextFormat *Text::Format(float size) {
  auto it = formats_.find(size);
  if (it != formats_.end())
    return it->second.Get();

  Microsoft::WRL::ComPtr<IDWriteTextFormat> format;
  if (FAILED(factory_->CreateTextFormat(
          L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
          DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"en-us",
          &format)))
    return nullptr;

  format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
  format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
  return formats_.emplace(size, format).first->second.Get();
}

}
