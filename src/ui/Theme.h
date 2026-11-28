#pragma once

#include "ui/Text.h"

#include <cstdint>

namespace apo {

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
};

}

namespace apo::theme {

inline constexpr Palette kDark{
    true,
    {0x000000},
    {0xF5F5F5},
    {0xA3A3A3},
    {0xFFFFFF, 0.08f},
    {0xFFFFFF, 0.28f},
    {0xFFFFFF, 0.14f},
};

inline constexpr Palette kLight{
    false,
    {0xFFFFFF},
    {0x111111},
    {0x595959},
    {0x000000, 0.07f},
    {0x000000, 0.28f},
    {0x000000, 0.12f},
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
inline constexpr TextStyle kBadge{11.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                                  DWRITE_TEXT_ALIGNMENT_CENTER};

}
