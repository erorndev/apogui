#pragma once

#include "core/Settings.h"
#include "core/ThemeRules.h"
#include "ui/Text.h"

#include <cstdint>

namespace apo
{

  struct Color {
    uint32_t rgb = 0x000000;
    float alpha = 1.0f;
  };

  struct Palette {
    bool dark = true;
    Color background;
    Color label;
    Color secondaryLabel;
    Color grid;
    Color gridStrong;
    Color separator;
    Color accent;
    Color onAccent;
    Color error;
    Color success;
  };

}

namespace apo::theme
{

  inline constexpr Palette kDark{
      true,
      {0x000000},
      {0xF5F5F5},
      {0xA3A3A3},
      {0xFFFFFF, 0.08f},
      {0xFFFFFF, 0.28f},
      {0xFFFFFF, 0.14f},
      {0x4CC2FF},
      {0x000000},
      {0xFF99A4},
      {0x6CCB5F},
  };

  inline constexpr Palette kLight{
      false,
      {0xFFFFFF},
      {0x111111},
      {0x595959},
      {0x000000, 0.07f},
      {0x000000, 0.28f},
      {0x000000, 0.12f},
      {0x0067C0},
      {0xFFFFFF},
      {0xC42B1C},
      {0x0A5E0A},
  };

  inline constexpr float kSpaceSm = 8.0f;
  inline constexpr float kSpaceMd = 12.0f;
  inline constexpr float kSpaceLg = 16.0f;
  inline constexpr float kSpaceXl = 24.0f;

  inline constexpr TextStyle kTitle{15.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD};
  inline constexpr TextStyle kBody{13.0f};
  inline constexpr TextStyle kBodyRight{13.0f, DWRITE_FONT_WEIGHT_NORMAL,
                                        DWRITE_TEXT_ALIGNMENT_TRAILING};
  inline constexpr TextStyle kCaption{12.0f};
  inline constexpr TextStyle kCaptionRight{12.0f, DWRITE_FONT_WEIGHT_NORMAL,
                                           DWRITE_TEXT_ALIGNMENT_TRAILING};
  inline constexpr TextStyle kCaptionCenter{12.0f, DWRITE_FONT_WEIGHT_NORMAL,
                                            DWRITE_TEXT_ALIGNMENT_CENTER};
  inline constexpr float kTitleBarHeight = 32.0f;
  inline constexpr float kCaptionButtonWidth = 46.0f;
  inline constexpr float kCaptionHoverAlpha = 0.08f;
  inline constexpr float kCaptionPressedAlpha = 0.05f;
  inline constexpr Color kCloseHover{0xC42B1C};
  inline constexpr Color kCloseGlyph{0xFFFFFF};
  inline constexpr TextStyle kCaptionGlyph{10.0f, DWRITE_FONT_WEIGHT_NORMAL,
                                           DWRITE_TEXT_ALIGNMENT_CENTER, true};
  inline constexpr TextStyle kGlyph{12.0f, DWRITE_FONT_WEIGHT_NORMAL,
                                    DWRITE_TEXT_ALIGNMENT_CENTER, true};
  inline constexpr TextStyle kBadge{11.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                                    DWRITE_TEXT_ALIGNMENT_CENTER};
  inline constexpr uint32_t kLogoCurveRgb = 0x4CC2FF;
  inline constexpr Color kDarkInk{kInkDarkRgb};
  inline constexpr Color kLightInk{kInkLightRgb};
  inline constexpr uint32_t kAccentSwatches[8] = {0x4CC2FF, 0x0067C0, 0x6CCB5F,
                                                  0xFF99A4, 0xF5A623, 0xB48EAD,
                                                  0x2DD4BF, 0xE11D48};
  inline constexpr uint32_t kBackgroundSwatches[8] = {
      0x000000, 0x121212, 0x1E1E1E, 0x0F172A,
      0x1C1917, 0x1E293B, 0xF3F3F3, 0xFFFFFF};

}
