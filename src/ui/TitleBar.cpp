#include "ui/TitleBar.h"

namespace apo
{
  namespace
  {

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
    D2D1_RECT_F title{theme::kSpaceLg, 0.0f,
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
