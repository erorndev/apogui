#include "ui/TitleBar.h"

#include "ui/AppIcon.h"

#include <cstdint>
#include <vector>

namespace apo
{
  namespace
  {

    constexpr float kIconSize = 16.0f;
    constexpr CaptionButton kButtons[] = {
        CaptionButton::Minimize, CaptionButton::Maximize, CaptionButton::Close};

    D2D1_RECT_F ButtonRect(CaptionButton button, float width)
    {
      float index = button == CaptionButton::Close      ? 1.0f
                    : button == CaptionButton::Maximize ? 2.0f
                                                        : 3.0f;
      float left = width - index * theme::kCaptionButtonWidth;
      return {left, 0.0f, left + theme::kCaptionButtonWidth,
              theme::kTitleBarHeight};
    }

    const wchar_t *Glyph(CaptionButton button, bool maximized)
    {
      switch (button) {
      case CaptionButton::Minimize:
        return L"\xE921";
      case CaptionButton::Maximize:
        return maximized ? L"\xE923" : L"\xE922";
      default:
        return L"\xE8BB";
      }
    }

  }

  ID2D1Bitmap *TitleBar::Icon(ID2D1DeviceContext *ctx, uint32_t accent)
  {
    float dpiX = 96.0f, dpiY = 96.0f;
    ctx->GetDpi(&dpiX, &dpiY);
    int pixels = static_cast<int>(kIconSize * dpiX / 96.0f + 0.5f);
    if (icon_ && iconContext_.Get() == ctx && iconPixels_ == pixels &&
        iconAccent_ == accent)
      return icon_.Get();
    icon_.Reset();
    iconContext_ = ctx;
    iconPixels_ = pixels;
    iconAccent_ = accent;

    std::vector<uint32_t> data = AppIconPixels(pixels, accent);
    if (data.empty())
      return nullptr;
    for (uint32_t &pixel : data) {
      uint32_t alpha = pixel >> 24;
      auto scale = [alpha](uint32_t channel) {
        return (channel * alpha + 127) / 255;
      };
      pixel = (alpha << 24) | (scale((pixel >> 16) & 0xFF) << 16) |
              (scale((pixel >> 8) & 0xFF) << 8) | scale(pixel & 0xFF);
    }
    D2D1_BITMAP_PROPERTIES props =
        D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,
                                                 D2D1_ALPHA_MODE_PREMULTIPLIED),
                               dpiX, dpiY);
    ctx->CreateBitmap(D2D1::SizeU(pixels, pixels), data.data(), pixels * 4,
                      props, icon_.GetAddressOf());
    return icon_.Get();
  }

  CaptionButton TitleBar::ButtonAt(float x, float y, float width) const
  {
    if (y < 0.0f || y >= theme::kTitleBarHeight)
      return CaptionButton::None;
    for (CaptionButton button : kButtons) {
      D2D1_RECT_F r = ButtonRect(button, width);
      if (x >= r.left && x < r.right)
        return button;
    }
    return CaptionButton::None;
  }

  bool TitleBar::SetHovered(CaptionButton button)
  {
    if (hovered_ == button)
      return false;
    hovered_ = button;
    return true;
  }

  bool TitleBar::SetPressed(CaptionButton button)
  {
    if (pressed_ == button)
      return false;
    pressed_ = button;
    return true;
  }

  void TitleBar::Draw(ID2D1DeviceContext *ctx, Text &text,
                      const Palette &palette, float width, bool maximized,
                      bool active)
  {
    D2D1_RECT_F bar{0.0f, 0.0f, width, theme::kTitleBarHeight};
    ctx->FillRectangle(bar, brushes_.Get(ctx, palette.background));

    Color label = active ? palette.label : palette.secondaryLabel;
    float iconLeft = theme::kSpaceLg;
    float iconTop = (theme::kTitleBarHeight - kIconSize) * 0.5f;
    if (ID2D1Bitmap *icon = Icon(ctx, palette.accent.rgb))
      ctx->DrawBitmap(icon,
                      D2D1::RectF(iconLeft, iconTop, iconLeft + kIconSize,
                                  iconTop + kIconSize),
                      active ? 1.0f : 0.6f);
    D2D1_RECT_F title{iconLeft + kIconSize + theme::kSpaceSm, 0.0f,
                      width - 3.0f * theme::kCaptionButtonWidth,
                      theme::kTitleBarHeight};
    text.Draw(ctx, L"ApoGUI", title, brushes_.Get(ctx, label), theme::kCaption);

    for (CaptionButton button : kButtons) {
      D2D1_RECT_F r = ButtonRect(button, width);
      bool hot = hovered_ == button;
      bool down = hot && pressed_ == button;
      Color glyph = label;
      if (button == CaptionButton::Close && hot) {
        Color fill = theme::kCloseHover;
        if (down)
          fill.alpha = 0.9f;
        ctx->FillRectangle(r, brushes_.Get(ctx, fill));
        glyph = theme::kCloseGlyph;
      } else if (hot) {
        Color fill{palette.label.rgb, down ? theme::kCaptionPressedAlpha
                                           : theme::kCaptionHoverAlpha};
        ctx->FillRectangle(r, brushes_.Get(ctx, fill));
      }
      text.Draw(ctx, Glyph(button, maximized), r, brushes_.Get(ctx, glyph),
                theme::kCaptionGlyph);
    }
  }

}
