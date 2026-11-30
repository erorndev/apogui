#pragma once

#include "ui/Brushes.h"
#include "ui/Text.h"
#include "ui/Theme.h"

#include <d2d1_1.h>
#include <wrl/client.h>

namespace apo
{

  enum class CaptionButton { None, Minimize, Maximize, Close };

  class TitleBar
  {
  public:
    CaptionButton ButtonAt(float x, float y, float width) const;
    bool SetHovered(CaptionButton button);
    bool SetPressed(CaptionButton button);
    CaptionButton Pressed() const { return pressed_; }

    void Draw(ID2D1DeviceContext *ctx, Text &text, const Palette &palette,
              float width, bool maximized, bool active);

  private:
    ID2D1Bitmap *Icon(ID2D1DeviceContext *ctx, uint32_t accent);

    Brushes brushes_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap> icon_;
    Microsoft::WRL::ComPtr<ID2D1DeviceContext> iconContext_;
    int iconPixels_ = 0;
    uint32_t iconAccent_ = 0;
    CaptionButton hovered_ = CaptionButton::None;
    CaptionButton pressed_ = CaptionButton::None;
  };

}
