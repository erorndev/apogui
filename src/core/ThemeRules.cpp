#include "core/ThemeRules.h"

#include <algorithm>
#include <cmath>

namespace apo
{
  namespace
  {

    constexpr double kDarkLuminanceThreshold = 0.179;

    double LinearChannel(uint32_t channel)
    {
      double s = channel / 255.0;
      return s <= 0.03928 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4);
    }

    uint32_t Mix(uint32_t from, uint32_t to, double t)
    {
      uint32_t out = 0;
      for (int shift = 0; shift <= 16; shift += 8) {
        double a = (from >> shift) & 0xFF;
        double b = (to >> shift) & 0xFF;
        out |= static_cast<uint32_t>(std::lround(a + (b - a) * t)) << shift;
      }
      return out;
    }

    uint32_t MixUntilReadable(uint32_t from, uint32_t to, uint32_t against)
    {
      if (ContrastRatio(from, against) >= kMinTextContrast)
        return from;
      double low = 0.0, high = 1.0;
      for (int i = 0; i < 24; ++i) {
        double mid = (low + high) * 0.5;
        if (ContrastRatio(Mix(from, to, mid), against) >= kMinTextContrast)
          high = mid;
        else
          low = mid;
      }
      return Mix(from, to, high);
    }

  }

  double ContrastRatio(uint32_t a, uint32_t b)
  {
    double la = RelativeLuminance(a), lb = RelativeLuminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
  }

  uint32_t ReadableBackground(uint32_t background, uint32_t ink)
  {
    uint32_t away = RelativeLuminance(ink) > 0.5 ? kInkDarkRgb : kInkLightRgb;
    return MixUntilReadable(background, away, ink);
  }

  uint32_t ReadableInk(uint32_t preferred, uint32_t fallback,
                       uint32_t background)
  {
    return MixUntilReadable(preferred, fallback, background);
  }

  double RelativeLuminance(uint32_t rgb)
  {
    return 0.2126 * LinearChannel((rgb >> 16) & 0xFF) +
           0.7152 * LinearChannel((rgb >> 8) & 0xFF) +
           0.0722 * LinearChannel(rgb & 0xFF);
  }

  uint32_t InkOn(uint32_t fill)
  {
    return RelativeLuminance(fill) > kDarkLuminanceThreshold ? kInkDarkRgb
                                                             : kInkLightRgb;
  }

  bool IsCustomized(const ThemeSettings &theme)
  {
    return theme.accentRgb || theme.backgroundRgb;
  }

  ThemeChoice ChooseTheme(const ThemeSettings &theme, bool systemDark,
                          const SystemAccents &systemAccents)
  {
    ThemeChoice choice;
    choice.dark =
        theme.backgroundRgb
            ? RelativeLuminance(*theme.backgroundRgb) < kDarkLuminanceThreshold
            : systemDark;
    choice.background = theme.backgroundRgb;
    choice.accent = theme.accentRgb ? theme.accentRgb
                                    : (choice.dark ? systemAccents.light
                                                   : systemAccents.dark);
    return choice;
  }

}
