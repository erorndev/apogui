#pragma once

#include "core/AudioDevices.h"
#include "core/Band.h"

#include <d2d1.h>

#include <cmath>
#include <cwchar>
#include <format>
#include <string>

namespace apo
{
  namespace mainview
  {

    constexpr float kStackBelowWidth = 720.0f;
    constexpr float kPanelWidth = 300.0f;
    constexpr float kSectionHeaderHeight = 48.0f;
    constexpr float kChartHeaderHeight = 32.0f;
    constexpr float kPreampControlsWidth = 280.0f;
    constexpr float kTableHeaderHeight = 28.0f;
    constexpr float kRowHeight = 32.0f;
    constexpr float kRowInset = 6.0f;
    constexpr float kMinCurveHeight = 220.0f;
    constexpr float kMinStackedCurveHeight = 140.0f;
    constexpr size_t kMinStackedRows = 3;
    constexpr float kWheelScrollRows = 3.0f;
    constexpr float kBadgeRadius = 8.0f;
    constexpr float kMarkerHitRadius = 12.0f;

    constexpr double kQStep = 1.12;
    constexpr double kFreqStepOctaves = 1.0 / 24.0;
    constexpr double kFineFreqStepOctaves = 1.0 / 96.0;
    constexpr double kDefaultFrequencyHz = 1000.0;
    constexpr float kButtonHeight = 24.0f;
    constexpr float kButtonPadding = 8.0f;
    constexpr float kChevronWidth = 16.0f;
    constexpr float kFitTolerance = 0.01f;
    constexpr float kMenuButtonChrome =
        kChevronWidth + kButtonPadding * 2.0f + 2.0f;
    constexpr float kToolbarHeight = 32.0f;
    constexpr float kBannerHeight = 28.0f;
    constexpr float kCheckboxSize = 14.0f;
    constexpr float kSwitchWidth = 32.0f;
    constexpr float kSwitchHeight = 16.0f;
    constexpr float kNameFieldWidth = 220.0f;
    constexpr size_t kMaxNameLength = 64;
    constexpr double kMinPreampDb = -30.0;
    constexpr double kMaxPreampDb = 20.0;
    constexpr double kMaxDelayMs = 1000.0;
    constexpr float kSpectrumFloorDb = -90.0f;
    constexpr float kSpectrumDecayDb = 1.5f;
    constexpr double kClipWarningDb = 0.5;
    constexpr wchar_t kChevronGlyph[] = L"\xE70D";
    constexpr wchar_t kCheckGlyph[] = L"\xE73E";
    constexpr wchar_t kMoreGlyph[] = L"\xE712";
    constexpr double kGainStepDb = 0.5;
    constexpr double kFineGainStepDb = 0.1;

    struct Column {
      float x;
      float width;
    };

    constexpr Column kIndexColumn{0.0f, 20.0f};
    constexpr Column kTypeColumn{28.0f, 66.0f};
    constexpr Column kFreqColumn{94.0f, 54.0f};
    constexpr Column kGainColumn{148.0f, 60.0f};
    constexpr Column kQColumn{208.0f, 44.0f};
    constexpr Column kStateColumn{252.0f, 48.0f};

    inline D2D1_RECT_F Cell(const D2D1_RECT_F &row, Column column)
    {
      return D2D1::RectF(row.left + column.x, row.top,
                         row.left + column.x + column.width, row.bottom);
    }

    constexpr Column kFieldColumns[] = {kFreqColumn, kGainColumn, kQColumn};
    constexpr float kFieldPadding = 4.0f;
    constexpr size_t kMaxFieldLength = 12;

    inline D2D1_RECT_F FieldRect(const D2D1_RECT_F &row, Column column)
    {
      D2D1_RECT_F cell = Cell(row, column);
      return D2D1::RectF(cell.left + 2.0f, cell.top + 4.0f,
                         cell.right + kFieldPadding, cell.bottom - 4.0f);
    }

    inline bool IsFieldChar(wchar_t c)
    {
      return (c >= L'0' && c <= L'9') ||
             wcschr(L".,+-kKhHzZdDbBmMsS ", c) != nullptr;
    }

    inline std::string Narrow(const std::wstring &text)
    {
      std::string out;
      for (wchar_t c : text)
        out += static_cast<char>(c);
      return out;
    }

    inline D2D1_RECT_F TopHalf(D2D1_RECT_F rect)
    {
      rect.bottom = (rect.top + rect.bottom) * 0.5f + 2.0f;
      return rect;
    }

    inline D2D1_RECT_F BottomHalf(D2D1_RECT_F rect)
    {
      rect.top = (rect.top + rect.bottom) * 0.5f + 2.0f;
      return rect;
    }

    inline bool Contains(const D2D1_RECT_F &rect, float x, float y)
    {
      return x >= rect.left && x < rect.right && y >= rect.top &&
             y < rect.bottom;
    }

    inline D2D1_RECT_F RowHighlight(const D2D1_RECT_F &row)
    {
      return D2D1::RectF(row.left - kRowInset, row.top, row.right + kRowInset,
                         row.bottom);
    }

    inline std::wstring FrequencyText(double hz)
    {
      return hz >= 1000.0 ? std::format(L"{:.3g}k", hz / 1000.0)
                          : std::format(L"{:.0f}", hz);
    }

    inline std::wstring DeviceText(const std::string &device)
    {
      std::wstring name = DeviceDisplayName(device);
      return name.empty() ? L"Other devices" : name;
    }

    inline std::wstring TypeText(Band::Type type)
    {
      switch (type) {
      case Band::Type::Peaking:
        return L"Bell";
      case Band::Type::LowShelf:
        return L"Low shelf";
      case Band::Type::HighShelf:
        return L"High shelf";
      case Band::Type::LowPass:
        return L"High cut";
      case Band::Type::HighPass:
        return L"Low cut";
      case Band::Type::Notch:
        return L"Notch";
      case Band::Type::BandPass:
        return L"Band pass";
      case Band::Type::AllPass:
        return L"All pass";
      }
      return L"";
    }

    inline std::wstring HzText(double hz)
    {
      return hz >= 1000.0 ? std::format(L"{:.3g} kHz", hz / 1000.0)
                          : std::format(L"{:.0f} Hz", hz);
    }

    inline std::wstring DescribeBand(size_t index, const Band &band)
    {
      std::wstring prefix = std::format(L"Band {} ", index + 1);
      if (!band.enabled)
        return prefix + L"is off. Press Space to turn it on.";
      double amount = std::abs(band.gainDb);
      std::wstring verb = band.gainDb >= 0.0 ? L"boosts" : L"cuts";
      switch (band.type) {
      case Band::Type::Peaking:
        if (amount < 0.05)
          return prefix + L"is flat. Drag it up or down to change " +
                 HzText(band.frequencyHz) + L".";
        return prefix + verb +
               std::format(L" around {} by {:.1f} dB. ",
                           HzText(band.frequencyHz), amount) +
               (band.q >= 2.0   ? L"Narrow."
                : band.q <= 0.7 ? L"Wide."
                                : L"");
      case Band::Type::LowShelf:
        return prefix + verb +
               std::format(L" everything below {} by {:.1f} dB.",
                           HzText(band.frequencyHz), amount);
      case Band::Type::HighShelf:
        return prefix + verb +
               std::format(L" everything above {} by {:.1f} dB.",
                           HzText(band.frequencyHz), amount);
      case Band::Type::LowPass:
        return prefix + L"removes sound above " + HzText(band.frequencyHz) +
               L".";
      case Band::Type::HighPass:
        return prefix + L"removes sound below " + HzText(band.frequencyHz) +
               L".";
      case Band::Type::Notch:
        return prefix + L"removes a narrow slice around " +
               HzText(band.frequencyHz) + L".";
      case Band::Type::BandPass:
        return prefix + L"keeps only sound around " + HzText(band.frequencyHz) +
               L".";
      case Band::Type::AllPass:
        return prefix + L"shifts phase around " + HzText(band.frequencyHz) +
               L" without changing level.";
      }
      return prefix;
    }

  }

}
