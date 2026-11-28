#pragma once

#include "ui/Text.h"

#include <cstddef>
#include <cstdint>

namespace apo {

struct Color {
  uint32_t rgb = 0x000000;
  float alpha = 1.0f;
};

}

namespace apo::theme {

inline constexpr Color kBackground{0x000000};
inline constexpr Color kGlassFill{0xFFFFFF, 0.06f};
inline constexpr Color kGlassBorder{0xFFFFFF, 0.12f};
inline constexpr Color kGlassHighlight{0xFFFFFF, 0.22f};
inline constexpr Color kGrid{0xFFFFFF, 0.06f};
inline constexpr Color kGridStrong{0xFFFFFF, 0.22f};
inline constexpr Color kDivider{0xFFFFFF, 0.10f};
inline constexpr Color kText{0xFAFAFA};
inline constexpr Color kTextMuted{0xA1A1AA};
inline constexpr Color kTextOnColor{0x000000};
inline constexpr Color kAccent{0x22C55E};

inline constexpr Color kGlowGreen{0x22C55E, 0.28f};
inline constexpr Color kGlowViolet{0x8B5CF6, 0.26f};
inline constexpr Color kGlowSky{0x38BDF8, 0.16f};

inline constexpr Color kBandColors[] = {
    {0x38BDF8}, {0xA78BFA}, {0xF472B6}, {0xFB923C},
    {0xFACC15}, {0x2DD4BF}, {0xF87171}, {0x818CF8},
};

inline Color BandColor(size_t index) {
  return kBandColors[index % std::size(kBandColors)];
}

inline constexpr float kSpaceXs = 4.0f;
inline constexpr float kSpaceSm = 8.0f;
inline constexpr float kSpaceMd = 12.0f;
inline constexpr float kSpaceLg = 16.0f;
inline constexpr float kRadius = 12.0f;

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
