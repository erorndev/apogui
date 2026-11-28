#pragma once

#include "ui/Text.h"

#include <cstddef>
#include <cstdint>

namespace apo::theme {

inline constexpr uint32_t kBackground = 0x0F172A;
inline constexpr uint32_t kSurface = 0x1B2336;
inline constexpr uint32_t kSurfaceRaised = 0x272F42;
inline constexpr uint32_t kBorder = 0x334155;
inline constexpr uint32_t kGrid = 0x263046;
inline constexpr uint32_t kGridStrong = 0x475569;
inline constexpr uint32_t kText = 0xF8FAFC;
inline constexpr uint32_t kTextMuted = 0x94A3B8;
inline constexpr uint32_t kTextOnColor = 0x0F172A;
inline constexpr uint32_t kAccent = 0x22C55E;

inline constexpr uint32_t kBandColors[] = {
    0x38BDF8, 0xA78BFA, 0xF472B6, 0xFB923C,
    0xFACC15, 0x2DD4BF, 0xF87171, 0x818CF8,
};

inline uint32_t BandColor(size_t index) {
  return kBandColors[index % std::size(kBandColors)];
}

inline constexpr float kSpaceXs = 4.0f;
inline constexpr float kSpaceSm = 8.0f;
inline constexpr float kSpaceMd = 12.0f;
inline constexpr float kSpaceLg = 16.0f;
inline constexpr float kRadius = 6.0f;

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
