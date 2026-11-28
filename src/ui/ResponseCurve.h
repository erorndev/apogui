#pragma once

#include "core/ApoConfig.h"
#include "dsp/Response.h"
#include "ui/Brushes.h"
#include "ui/Text.h"
#include "ui/Theme.h"

#include <d2d1_1.h>

#include <optional>

namespace apo
{

  inline constexpr float kMarkerRadius = 8.0f;

  struct CurvePlot {
    D2D1_RECT_F area;
    double rangeDb = 15.0;

    static CurvePlot For(const D2D1_RECT_F &rect, double rangeDb = 15.0);
    bool Valid() const;
    float X(double hz) const;
    float Y(double db) const;
    double HzAt(float x) const;
    double DbPerPixel() const;
  };

  struct CurveState {
    std::optional<size_t> selected;
    std::optional<size_t> hovered;
    const std::vector<Band> *markers = nullptr;
    const ApoConfig *reference = nullptr;
    const std::vector<float> *spectrum = nullptr;
    double rangeDb = 15.0;
    bool showPhase = false;
  };

  double FitRangeDb(const ApoConfig &config, const ApoConfig *reference);
  double PeakResponseDb(const ApoConfig &config);

  D2D1_POINT_2F MarkerCenter(const CurvePlot &plot, const ApoConfig &config,
                             const Band &band);
  std::vector<std::optional<D2D1_POINT_2F>>
  MarkerCenters(const CurvePlot &plot, const ApoConfig &config,
                const std::vector<Band> &bands);

  void DrawResponseCurve(ID2D1DeviceContext *ctx, Text &text, Brushes &brushes,
                         const Palette &palette, const ApoConfig &config,
                         const D2D1_RECT_F &rect, const CurveState &state);

}
