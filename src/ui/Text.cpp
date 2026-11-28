#include "ui/Text.h"

#include <dwrite_3.h>

namespace apo
{
  namespace
  {

    constexpr int kInterResource = 2;

  }

  bool Text::Initialize()
  {
    if (FAILED(DWriteCreateFactory(
            DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
            reinterpret_cast<IUnknown **>(factory_.GetAddressOf()))))
      return false;
    LoadEmbeddedFont();
    return true;
  }

  void Text::LoadEmbeddedFont()
  {
    using Microsoft::WRL::ComPtr;
    HMODULE module = GetModuleHandleW(nullptr);
    HRSRC resource =
        FindResourceW(module, MAKEINTRESOURCEW(kInterResource), RT_RCDATA);
    HGLOBAL handle = resource ? LoadResource(module, resource) : nullptr;
    const void *data = handle ? LockResource(handle) : nullptr;
    if (!data)
      return;
    DWORD size = SizeofResource(module, resource);

    ComPtr<IDWriteFactory5> factory;
    ComPtr<IDWriteInMemoryFontFileLoader> loader;
    ComPtr<IDWriteFontFile> file;
    ComPtr<IDWriteFontSetBuilder1> builder;
    ComPtr<IDWriteFontSet> set;
    ComPtr<IDWriteFontCollection1> collection;
    ComPtr<IDWriteFontFamily> family;
    ComPtr<IDWriteLocalizedStrings> names;
    if (FAILED(factory_.As(&factory)) ||
        FAILED(factory->CreateInMemoryFontFileLoader(&loader)) ||
        FAILED(factory->RegisterFontFileLoader(loader.Get())))
      return;
    fontLoader_ = loader;
    UINT32 length = 0;
    if (FAILED(loader->CreateInMemoryFontFileReference(factory.Get(), data,
                                                       size, nullptr, &file)) ||
        FAILED(factory->CreateFontSetBuilder(&builder)) ||
        FAILED(builder->AddFontFile(file.Get())) ||
        FAILED(builder->CreateFontSet(&set)) ||
        FAILED(
            factory->CreateFontCollectionFromFontSet(set.Get(), &collection)) ||
        collection->GetFontFamilyCount() == 0 ||
        FAILED(collection->GetFontFamily(0, &family)) ||
        FAILED(family->GetFamilyNames(&names)) ||
        FAILED(names->GetStringLength(0, &length)))
      return;
    std::wstring name(length + 1, L'\0');
    if (FAILED(names->GetString(0, name.data(), length + 1)))
      return;
    name.resize(length);
    collection_ = collection;
    family_ = name;
  }

  void Text::Draw(ID2D1DeviceContext *ctx, std::wstring_view text,
                  const D2D1_RECT_F &rect, ID2D1Brush *brush,
                  const TextStyle &style)
  {
    IDWriteTextFormat *format = Format(style);
    if (!format)
      return;
    ctx->DrawText(text.data(), static_cast<UINT32>(text.size()), format, rect,
                  brush, D2D1_DRAW_TEXT_OPTIONS_CLIP);
  }

  float Text::Measure(std::wstring_view text, const TextStyle &style)
  {
    IDWriteTextFormat *format = Format(TextStyle{
        style.size, style.weight, DWRITE_TEXT_ALIGNMENT_LEADING, style.icon});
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

  IDWriteTextFormat *Text::Format(const TextStyle &style)
  {
    auto key = std::make_tuple(style.size, static_cast<int>(style.weight),
                               static_cast<int>(style.align), style.icon);
    auto it = formats_.find(key);
    if (it != formats_.end())
      return it->second.Get();

    Microsoft::WRL::ComPtr<IDWriteTextFormat> format;
    if (FAILED(factory_->CreateTextFormat(
            style.icon ? L"Segoe Fluent Icons" : family_.c_str(),
            style.icon ? nullptr : collection_.Get(), style.weight,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, style.size,
            L"en-us", &format)))
      return nullptr;

    format->SetTextAlignment(style.align);
    format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    return formats_.emplace(key, format).first->second.Get();
  }

}
