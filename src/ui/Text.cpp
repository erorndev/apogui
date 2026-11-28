#include "ui/Text.h"

namespace apo {

bool Text::Initialize() {
  return SUCCEEDED(DWriteCreateFactory(
      DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
      reinterpret_cast<IUnknown **>(factory_.GetAddressOf())));
}

void Text::Draw(ID2D1DeviceContext *ctx, std::wstring_view text,
                const D2D1_RECT_F &rect, ID2D1Brush *brush,
                const TextStyle &style) {
  IDWriteTextFormat *format = Format(style);
  if (!format)
    return;
  ctx->DrawText(text.data(), static_cast<UINT32>(text.size()), format, rect,
                brush, D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

float Text::Measure(std::wstring_view text, const TextStyle &style) {
  IDWriteTextFormat *format = Format(TextStyle{style.size, style.weight,
                                               DWRITE_TEXT_ALIGNMENT_LEADING,
                                               style.icon});
  Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
  DWRITE_TEXT_METRICS metrics{};
  if (!format ||
      FAILED(factory_->CreateTextLayout(text.data(),
                                        static_cast<UINT32>(text.size()),
                                        format, 10000.0f, 100.0f, &layout)) ||
      FAILED(layout->GetMetrics(&metrics)))
    return 0.0f;
  return metrics.widthIncludingTrailingWhitespace;
}

IDWriteTextFormat *Text::Format(const TextStyle &style) {
  auto key = std::make_tuple(style.size, static_cast<int>(style.weight),
                             static_cast<int>(style.align), style.icon);
  auto it = formats_.find(key);
  if (it != formats_.end())
    return it->second.Get();

  Microsoft::WRL::ComPtr<IDWriteTextFormat> format;
  if (FAILED(factory_->CreateTextFormat(
          style.icon ? L"Segoe Fluent Icons" : L"Segoe UI", nullptr, style.weight, DWRITE_FONT_STYLE_NORMAL,
          DWRITE_FONT_STRETCH_NORMAL, style.size, L"en-us", &format)))
    return nullptr;

  format->SetTextAlignment(style.align);
  format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
  format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
  return formats_.emplace(key, format).first->second.Get();
}

}
