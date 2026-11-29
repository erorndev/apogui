#pragma once

#include "core/Settings.h"

#include <cstdint>
#include <optional>

namespace apo
{

  inline constexpr uint32_t kInkDarkRgb = 0x000000;
  inline constexpr uint32_t kInkLightRgb = 0xFFFFFF;

  struct SystemAccents {
    std::optional<uint32_t> light;
    std::optional<uint32_t> dark;
  };

  struct ThemeChoice {
    bool dark = true;
    std::optional<uint32_t> background;
    std::optional<uint32_t> accent;
  };

  inline constexpr double kMinTextContrast = 7.0;

  double RelativeLuminance(uint32_t rgb);
  double ContrastRatio(uint32_t a, uint32_t b);
  uint32_t InkOn(uint32_t fill);
  uint32_t ReadableBackground(uint32_t background, uint32_t ink);
  uint32_t ReadableInk(uint32_t preferred, uint32_t fallback,
                       uint32_t background);
  bool IsCustomized(const ThemeSettings &theme);
  ThemeChoice ChooseTheme(const ThemeSettings &theme, bool systemDark,
                          const SystemAccents &systemAccents);

}
