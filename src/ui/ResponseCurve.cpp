#include "ui/ResponseCurve.h"

#include "dsp/Response.h"

#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <string>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace apo
{
  namespace
  {

    constexpr double kMinRangeDb = 15.0;
    constexpr double kMaxRangeDb = 60.0;
    constexpr double kRangeStepDb = 15.0;
    constexpr int kFitSamples = 256;
    constexpr double kSampleRate = 48000.0;
    constexpr float kAxisWidth = 32.0f;
    constexpr float kLabelHeight = 20.0f;
    constexpr float kSelectionRing = 4.0f;
    constexpr float kSpectrumFloorDb = -90.0f;
    constexpr float kSpectrumAlpha = 0.10f;

    constexpr double kGridHz[] = {20,   50,   100,  200,   500,
                                  1000, 2000, 5000, 10000, 20000};
    constexpr double kLabelHz[] = {50, 100, 200, 500, 1000, 2000, 5000, 10000};

    struct SampleCache {
      ApoConfig config;
      float left = 0.0f;
      float right = -1.0f;
      float step = 0.0f;
      std::vector<double> values;
    };

    template <typename Fn>
    const std::vector<double> &Sampled(SampleCache &cache,
                                       const ApoConfig &config,
                                       const CurvePlot &plot, float step, Fn fn)
    {
      if (cache.left == plot.area.left && cache.right == plot.area.right &&
          cache.step == step && cache.config == config)
        return cache.values;
      cache.config = config;
      cache.left = plot.area.left;
      cache.right = plot.area.right;
      cache.step = step;
      cache.values.clear();
      for (float x = plot.area.left; x <= plot.area.right; x += step)
        cache.values.push_back(fn(plot.HzAt(x)));
      return cache.values;
    }

    const std::vector<double> &CurveSamples(SampleCache &cache,
                                            const ApoConfig &config,
                                            const CurvePlot &plot, float step)
    {
      return Sampled(cache, config, plot, step, [&](double hz) {
        return ResponseDb(config, hz, 48000.0);
      });
    }

    SampleCache g_curveCache;
    SampleCache g_referenceCache;
    SampleCache g_phaseCache;

    std::wstring HzLabel(double hz)
    {
      return hz >= 1000.0 ? std::format(L"{:g}k", hz / 1000.0)
                          : std::format(L"{:g}", hz);
    }

    void DrawAxes(ID2D1DeviceContext *ctx, Text &text, Brushes &brushes,
                  const Palette &palette, const CurvePlot &plot,
                  const D2D1_RECT_F &rect)
    {
      ID2D1SolidColorBrush *grid = brushes.Get(ctx, palette.grid);
      ID2D1SolidColorBrush *zero = brushes.Get(ctx, palette.gridStrong);
      ID2D1SolidColorBrush *label = brushes.Get(ctx, palette.secondaryLabel);

      for (double hz : kGridHz) {
        float x = plot.X(hz);
        ctx->DrawLine(D2D1::Point2F(x, plot.area.top),
                      D2D1::Point2F(x, plot.area.bottom), grid);
      }
      for (double hz : kLabelHz) {
        float x = plot.X(hz);
        text.Draw(ctx, HzLabel(hz),
                  D2D1::RectF(x - kAxisWidth, plot.area.bottom, x + kAxisWidth,
                              plot.area.bottom + kLabelHeight),
                  label, theme::kCaptionCenter);
      }
      text.Draw(ctx, L"Hz",
                D2D1::RectF(plot.area.right - kAxisWidth, plot.area.bottom,
                            plot.area.right, plot.area.bottom + kLabelHeight),
                label, theme::kCaptionRight);

      int range = static_cast<int>(plot.rangeDb);
      int step = range / 3;
      for (int db = -range; db <= range; db += step) {
        float y = plot.Y(db);
        ctx->DrawLine(D2D1::Point2F(plot.area.left, y),
                      D2D1::Point2F(plot.area.right, y), db == 0 ? zero : grid);
        text.Draw(ctx, db == 0 ? std::wstring(L"0") : std::format(L"{:+}", db),
                  D2D1::RectF(rect.left, y - kLabelHeight * 0.5f,
                              plot.area.left - theme::kSpaceSm,
                              y + kLabelHeight * 0.5f),
                  label, theme::kCaptionRight);
      }
      text.Draw(ctx, L"dB",
                D2D1::RectF(rect.left, plot.area.top - kLabelHeight * 1.5f,
                            plot.area.left - theme::kSpaceSm,
                            plot.area.top - kLabelHeight * 0.5f),
                label, theme::kCaptionRight);
    }

    void DrawCurve(ID2D1DeviceContext *ctx, Brushes &brushes,
                   const Palette &palette, const ApoConfig &config,
                   const CurvePlot &plot)
    {
      const std::vector<double> &samples =
          CurveSamples(g_curveCache, config, plot, 1.0f);
      std::vector<D2D1_POINT_2F> points;
      points.reserve(samples.size());
      float x = plot.area.left;
      for (double db : samples) {
        points.push_back(D2D1::Point2F(x, plot.Y(db)));
        x += 1.0f;
      }
      if (points.size() < 2)
        return;

      ComPtr<ID2D1Factory> factory;
      ctx->GetFactory(&factory);

      ComPtr<ID2D1PathGeometry> area;
      ComPtr<ID2D1GeometrySink> areaSink;
      if (SUCCEEDED(factory->CreatePathGeometry(&area)) &&
          SUCCEEDED(area->Open(&areaSink))) {
        float zero = plot.Y(0.0);
        areaSink->BeginFigure(D2D1::Point2F(points.front().x, zero),
                              D2D1_FIGURE_BEGIN_FILLED);
        areaSink->AddLines(points.data(), static_cast<UINT32>(points.size()));
        areaSink->AddLine(D2D1::Point2F(points.back().x, zero));
        areaSink->EndFigure(D2D1_FIGURE_END_CLOSED);
        areaSink->Close();
        ctx->FillGeometry(area.Get(),
                          brushes.Get(ctx, {palette.accent.rgb, 0.16f}));
      }

      ComPtr<ID2D1PathGeometry> line;
      ComPtr<ID2D1GeometrySink> lineSink;
      if (SUCCEEDED(factory->CreatePathGeometry(&line)) &&
          SUCCEEDED(line->Open(&lineSink))) {
        lineSink->BeginFigure(points.front(), D2D1_FIGURE_BEGIN_HOLLOW);
        lineSink->AddLines(points.data() + 1,
                           static_cast<UINT32>(points.size() - 1));
        lineSink->EndFigure(D2D1_FIGURE_END_OPEN);
        lineSink->Close();
        ctx->DrawGeometry(line.Get(), brushes.Get(ctx, palette.accent), 2.0f);
      }
    }

    void DrawSpectrum(ID2D1DeviceContext *ctx, Brushes &brushes,
                      const Palette &palette, const std::vector<float> &bands,
                      const CurvePlot &plot)
    {
      if (bands.size() < 2)
        return;
      float width = plot.area.right - plot.area.left;
      float height = plot.area.bottom - plot.area.top;
      auto y = [&](float db) {
        float t =
            std::clamp((db - kSpectrumFloorDb) / -kSpectrumFloorDb, 0.0f, 1.0f);
        return plot.area.bottom - t * height;
      };

      ComPtr<ID2D1Factory> factory;
      ctx->GetFactory(&factory);
      ComPtr<ID2D1PathGeometry> path;
      ComPtr<ID2D1GeometrySink> sink;
      if (FAILED(factory->CreatePathGeometry(&path)) ||
          FAILED(path->Open(&sink)))
        return;
      sink->BeginFigure(D2D1::Point2F(plot.area.left, plot.area.bottom),
                        D2D1_FIGURE_BEGIN_FILLED);
      for (size_t i = 0; i < bands.size(); ++i) {
        float x = plot.area.left + width * (static_cast<float>(i) + 0.5f) /
                                       static_cast<float>(bands.size());
        sink->AddLine(D2D1::Point2F(x, y(bands[i])));
      }
      sink->AddLine(D2D1::Point2F(plot.area.right, plot.area.bottom));
      sink->EndFigure(D2D1_FIGURE_END_CLOSED);
      sink->Close();
      ctx->FillGeometry(path.Get(),
                        brushes.Get(ctx, {palette.label.rgb, kSpectrumAlpha}));
    }

    void DrawReference(ID2D1DeviceContext *ctx, Brushes &brushes,
                       const Palette &palette, const ApoConfig &config,
                       const CurvePlot &plot)
    {
      ID2D1SolidColorBrush *ink = brushes.Get(ctx, palette.secondaryLabel);
      D2D1_POINT_2F previous{};
      bool first = true;
      float x = plot.area.left;
      for (double db : CurveSamples(g_referenceCache, config, plot, 2.0f)) {
        D2D1_POINT_2F point = D2D1::Point2F(x, plot.Y(db));
        x += 2.0f;
        if (!first)
          ctx->DrawLine(previous, point, ink, 1.0f);
        previous = point;
        first = false;
      }
    }

    void DrawPhase(ID2D1DeviceContext *ctx, Text &text, Brushes &brushes,
                   const Palette &palette, const ApoConfig &config,
                   const CurvePlot &plot)
    {
      ID2D1SolidColorBrush *ink =
          brushes.Get(ctx, {palette.secondaryLabel.rgb, 0.8f});
      auto y = [&](double degrees) {
        float t = static_cast<float>((180.0 - degrees) / 360.0);
        return plot.area.top + t * (plot.area.bottom - plot.area.top);
      };
      D2D1_POINT_2F previous{};
      double previousDeg = 0.0;
      bool first = true;
      const std::vector<double> &phase =
          Sampled(g_phaseCache, config, plot, 2.0f, [&](double hz) {
            return PhaseDegrees(config, hz, kSampleRate);
          });
      float x = plot.area.left;
      for (double deg : phase) {
        D2D1_POINT_2F point = D2D1::Point2F(x, y(deg));
        x += 2.0f;
        if (!first && std::abs(deg - previousDeg) < 180.0)
          ctx->DrawLine(previous, point, ink, 1.0f);
        previous = point;
        previousDeg = deg;
        first = false;
      }
      for (double deg : {90.0, -90.0}) {
        float labelY = y(deg);
        D2D1_RECT_F label = D2D1::RectF(plot.area.right - 48.0f, labelY - 9.0f,
                                        plot.area.right - 4.0f, labelY + 9.0f);
        text.Draw(ctx, std::format(L"{:+.0f}°", deg), label, ink,
                  theme::kCaptionRight);
      }
    }

    std::vector<size_t> MarkerDrawOrder(size_t count, const CurveState &state)
    {
      std::vector<size_t> order;
      for (size_t i = 0; i < count; ++i) {
        if (state.selected != i && state.hovered != i)
          order.push_back(i);
      }
      if (state.hovered && *state.hovered < count &&
          state.hovered != state.selected)
        order.push_back(*state.hovered);
      if (state.selected && *state.selected < count)
        order.push_back(*state.selected);
      return order;
    }

    void DrawMarkers(ID2D1DeviceContext *ctx, Text &text, Brushes &brushes,
                     const Palette &palette, const ApoConfig &config,
                     const CurvePlot &plot, const CurveState &state)
    {
      if (!state.markers)
        return;
      std::vector<std::optional<D2D1_POINT_2F>> centers =
          MarkerCenters(plot, config, *state.markers);
      for (size_t current : MarkerDrawOrder(centers.size(), state)) {
        const Band *band = &(*state.markers)[current];
        if (!centers[current])
          continue;

        D2D1_POINT_2F center = *centers[current];
        D2D1_POINT_2F onCurve = MarkerCenter(plot, config, *band);
        if (std::abs(onCurve.y - center.y) > 0.5f) {
          float edge = center.y +
                       (onCurve.y > center.y ? kMarkerRadius : -kMarkerRadius);
          ctx->DrawLine(D2D1::Point2F(center.x, edge), onCurve,
                        brushes.Get(ctx, palette.secondaryLabel), 1.0f);
          ctx->FillEllipse(D2D1::Ellipse(onCurve, 2.0f, 2.0f),
                           brushes.Get(ctx, palette.secondaryLabel));
        }
        D2D1_ELLIPSE circle =
            D2D1::Ellipse(center, kMarkerRadius, kMarkerRadius);
        D2D1_RECT_F label =
            D2D1::RectF(center.x - kMarkerRadius, center.y - kMarkerRadius,
                        center.x + kMarkerRadius, center.y + kMarkerRadius);
        std::wstring number = std::to_wstring(current + 1);

        bool selected = state.selected == current;
        bool hovered = state.hovered == current;
        if (selected || hovered) {
          float r = kMarkerRadius + kSelectionRing;
          ctx->DrawEllipse(D2D1::Ellipse(center, r, r),
                           brushes.Get(ctx, selected ? palette.label
                                                     : palette.secondaryLabel),
                           selected ? 2.0f : 1.0f);
        }

        if (band->enabled) {
          ctx->FillEllipse(circle, brushes.Get(ctx, palette.accent));
          ctx->DrawEllipse(circle, brushes.Get(ctx, palette.background), 1.5f);
          text.Draw(ctx, number, label, brushes.Get(ctx, palette.onAccent),
                    theme::kBadge);
        } else {
          ctx->FillEllipse(circle, brushes.Get(ctx, palette.background));
          ctx->DrawEllipse(circle, brushes.Get(ctx, palette.secondaryLabel),
                           1.0f);
          text.Draw(ctx, number, label,
                    brushes.Get(ctx, palette.secondaryLabel), theme::kBadge);
        }
      }
    }

  }

  CurvePlot CurvePlot::For(const D2D1_RECT_F &rect, double rangeDb)
  {
    return {D2D1::RectF(rect.left + kAxisWidth + theme::kSpaceSm,
                        rect.top + kLabelHeight * 1.5f,
                        rect.right - kMarkerRadius - kSelectionRing,
                        rect.bottom - kLabelHeight),
            rangeDb};
  }

  double PeakResponseDb(const ApoConfig &config)
  {
    double peak = -1000.0;
    for (int i = 0; i <= kFitSamples; ++i) {
      double hz = kCurveMinHz * std::pow(kCurveMaxHz / kCurveMinHz,
                                         static_cast<double>(i) / kFitSamples);
      peak = std::max(peak, ResponseDb(config, hz, kSampleRate));
    }
    return peak;
  }

  double FitRangeDb(const ApoConfig &config, const ApoConfig *reference)
  {
    double peak = 0.0;
    for (int i = 0; i <= kFitSamples; ++i) {
      double hz = kCurveMinHz * std::pow(kCurveMaxHz / kCurveMinHz,
                                         static_cast<double>(i) / kFitSamples);
      peak = std::max(peak, std::abs(ResponseDb(config, hz, kSampleRate)));
      if (reference)
        peak =
            std::max(peak, std::abs(ResponseDb(*reference, hz, kSampleRate)));
    }
    double range = std::ceil(peak / kRangeStepDb) * kRangeStepDb;
    return std::clamp(range, kMinRangeDb, kMaxRangeDb);
  }

  bool CurvePlot::Valid() const
  {
    return area.right > area.left && area.bottom > area.top;
  }

  float CurvePlot::X(double hz) const
  {
    double t =
        std::log10(hz / kCurveMinHz) / std::log10(kCurveMaxHz / kCurveMinHz);
    return area.left + static_cast<float>(t) * (area.right - area.left);
  }

  float CurvePlot::Y(double db) const
  {
    float mid = (area.top + area.bottom) * 0.5f;
    float half = (area.bottom - area.top) * 0.5f;
    return mid - static_cast<float>(db / rangeDb) * half;
  }

  double CurvePlot::HzAt(float x) const
  {
    double t = (x - area.left) / (area.right - area.left);
    return kCurveMinHz * std::pow(kCurveMaxHz / kCurveMinHz, t);
  }

  double CurvePlot::DbPerPixel() const
  {
    return 2.0 * rangeDb / (area.bottom - area.top);
  }

  D2D1_POINT_2F MarkerCenter(const CurvePlot &plot, const ApoConfig &config,
                             const Band &band)
  {
    float y = plot.Y(ResponseDb(config, band.frequencyHz, kSampleRate));
    return D2D1::Point2F(plot.X(band.frequencyHz),
                         std::clamp(y, plot.area.top, plot.area.bottom));
  }

  std::vector<std::optional<D2D1_POINT_2F>>
  MarkerCenters(const CurvePlot &plot, const ApoConfig &config,
                const std::vector<Band> &bands)
  {
    constexpr float kSpacing = kMarkerRadius * 2.0f + 2.0f;
    std::vector<std::optional<D2D1_POINT_2F>> centers(bands.size());
    std::vector<size_t> byX;
    for (size_t i = 0; i < bands.size(); ++i) {
      if (bands[i].frequencyHz < kCurveMinHz ||
          bands[i].frequencyHz > kCurveMaxHz)
        continue;
      centers[i] = MarkerCenter(plot, config, bands[i]);
      byX.push_back(i);
    }
    std::ranges::stable_sort(byX, {}, [&](size_t i) { return centers[i]->x; });

    std::vector<D2D1_POINT_2F> placed;
    auto collides = [&](D2D1_POINT_2F p) {
      return std::ranges::any_of(placed, [&](D2D1_POINT_2F q) {
        float dx = p.x - q.x, dy = p.y - q.y;
        return dx * dx + dy * dy < kSpacing * kSpacing;
      });
    };
    for (size_t i : byX) {
      D2D1_POINT_2F base = *centers[i];
      D2D1_POINT_2F best = base;
      for (int step = 1; collides(best) && step <= 6; ++step) {
        float up = base.y - kSpacing * step;
        float down = base.y + kSpacing * step;
        if (up >= plot.area.top && !collides({base.x, up}))
          best.y = up;
        else if (down <= plot.area.bottom && !collides({base.x, down}))
          best.y = down;
      }
      centers[i] = best;
      placed.push_back(best);
    }
    return centers;
  }

  void DrawResponseCurve(ID2D1DeviceContext *ctx, Text &text, Brushes &brushes,
                         const Palette &palette, const ApoConfig &config,
                         const D2D1_RECT_F &rect, const CurveState &state)
  {
    CurvePlot plot = CurvePlot::For(rect, state.rangeDb);
    if (!plot.Valid())
      return;

    DrawAxes(ctx, text, brushes, palette, plot, rect);

    ctx->PushAxisAlignedClip(plot.area, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    if (state.spectrum)
      DrawSpectrum(ctx, brushes, palette, *state.spectrum, plot);
    if (state.reference)
      DrawReference(ctx, brushes, palette, *state.reference, plot);
    if (state.showPhase)
      DrawPhase(ctx, text, brushes, palette, config, plot);
    DrawCurve(ctx, brushes, palette, config, plot);
    ctx->PopAxisAlignedClip();
    DrawMarkers(ctx, text, brushes, palette, config, plot, state);
  }

}
