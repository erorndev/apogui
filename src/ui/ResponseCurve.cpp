#include "ui/ResponseCurve.h"

#include "dsp/Response.h"
#include "ui/Theme.h"

#include <wrl/client.h>

#include <cmath>
#include <format>
#include <string>

using Microsoft::WRL::ComPtr;

namespace apo {
namespace {

constexpr double kMinHz = 20.0;
constexpr double kMaxHz = 20000.0;
constexpr double kRangeDb = 15.0;
constexpr double kSampleRate = 48000.0;
constexpr float kLabelWidth = 32.0f;
constexpr float kLabelHeight = 20.0f;
constexpr float kMarkerRadius = 9.0f;

constexpr double kGridHz[] = {20,   50,   100,  200,   500,
                              1000, 2000, 5000, 10000, 20000};
constexpr double kLabelHz[] = {20, 50, 100, 200, 500, 1000, 2000, 5000, 10000};

struct Plot {
  D2D1_RECT_F area;

  float X(double hz) const {
    double t = std::log10(hz / kMinHz) / std::log10(kMaxHz / kMinHz);
    return area.left + static_cast<float>(t) * (area.right - area.left);
  }

  float Y(double db) const {
    float mid = (area.top + area.bottom) * 0.5f;
    float half = (area.bottom - area.top) * 0.5f;
    return mid - static_cast<float>(db / kRangeDb) * half;
  }

  double HzAt(float x) const {
    double t = (x - area.left) / (area.right - area.left);
    return kMinHz * std::pow(kMaxHz / kMinHz, t);
  }
};

std::wstring HzLabel(double hz) {
  return hz >= 1000.0 ? std::format(L"{:g}k", hz / 1000.0)
                      : std::format(L"{:g}", hz);
}

void DrawGrid(ID2D1DeviceContext *ctx, Text &text, Brushes &brushes,
              const Plot &plot, const D2D1_RECT_F &rect) {
  ID2D1SolidColorBrush *grid = brushes.Get(ctx, theme::kGrid);
  ID2D1SolidColorBrush *zero = brushes.Get(ctx, theme::kGridStrong);
  ID2D1SolidColorBrush *label = brushes.Get(ctx, theme::kTextMuted);

  for (double hz : kGridHz) {
    float x = plot.X(hz);
    ctx->DrawLine(D2D1::Point2F(x, plot.area.top),
                  D2D1::Point2F(x, plot.area.bottom), grid);
  }
  for (double hz : kLabelHz) {
    float x = plot.X(hz);
    text.Draw(ctx, HzLabel(hz),
              D2D1::RectF(x - kLabelWidth, plot.area.bottom,
                          x + kLabelWidth, plot.area.bottom + kLabelHeight),
              label, theme::kCaptionCenter);
  }

  for (int db = -15; db <= 15; db += 5) {
    float y = plot.Y(db);
    ctx->DrawLine(D2D1::Point2F(plot.area.left, y),
                  D2D1::Point2F(plot.area.right, y), db == 0 ? zero : grid);
    text.Draw(ctx, db == 0 ? std::wstring(L"0") : std::format(L"{:+}", db),
              D2D1::RectF(rect.left, y - kLabelHeight * 0.5f,
                          plot.area.left - theme::kSpaceSm,
                          y + kLabelHeight * 0.5f),
              label, theme::kCaptionRight);
  }
}

void DrawCurve(ID2D1DeviceContext *ctx, Brushes &brushes,
               const ApoConfig &config, const Plot &plot) {
  ComPtr<ID2D1Factory> factory;
  ctx->GetFactory(&factory);
  ComPtr<ID2D1PathGeometry> path;
  ComPtr<ID2D1GeometrySink> sink;
  if (FAILED(factory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink)))
    return;

  bool first = true;
  for (float x = plot.area.left; x <= plot.area.right; x += 1.0f) {
    double db = ResponseDb(config, plot.HzAt(x), kSampleRate);
    D2D1_POINT_2F point = D2D1::Point2F(x, plot.Y(db));
    if (first) {
      sink->BeginFigure(point, D2D1_FIGURE_BEGIN_HOLLOW);
      first = false;
    } else {
      sink->AddLine(point);
    }
  }
  if (!first)
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
  sink->Close();

  ctx->DrawGeometry(path.Get(), brushes.Get(ctx, theme::kAccent), 2.5f);
}

void DrawMarkers(ID2D1DeviceContext *ctx, Text &text, Brushes &brushes,
                 const ApoConfig &config, const Plot &plot) {
  size_t index = 0;
  for (const ConfigEntry &entry : config.entries) {
    const auto *band = std::get_if<Band>(&entry);
    if (!band)
      continue;
    uint32_t color = theme::BandColor(index++);
    if (band->frequencyHz < kMinHz || band->frequencyHz > kMaxHz)
      continue;

    D2D1_POINT_2F center = D2D1::Point2F(
        plot.X(band->frequencyHz),
        plot.Y(ResponseDb(config, band->frequencyHz, kSampleRate)));
    D2D1_ELLIPSE circle =
        D2D1::Ellipse(center, kMarkerRadius, kMarkerRadius);
    D2D1_RECT_F label =
        D2D1::RectF(center.x - kMarkerRadius, center.y - kMarkerRadius,
                    center.x + kMarkerRadius, center.y + kMarkerRadius);
    std::wstring number = std::to_wstring(index);

    if (band->enabled) {
      ctx->FillEllipse(circle, brushes.Get(ctx, color));
      text.Draw(ctx, number, label, brushes.Get(ctx, theme::kTextOnColor),
                theme::kBadge);
    } else {
      ctx->FillEllipse(circle, brushes.Get(ctx, theme::kSurface));
      ctx->DrawEllipse(circle, brushes.Get(ctx, theme::kTextMuted), 1.5f);
      text.Draw(ctx, number, label, brushes.Get(ctx, theme::kTextMuted),
                theme::kBadge);
    }
  }
}

}

void DrawResponseCurve(ID2D1DeviceContext *ctx, Text &text, Brushes &brushes,
                       const ApoConfig &config, const D2D1_RECT_F &rect) {
  Plot plot{D2D1::RectF(rect.left + theme::kSpaceMd + kLabelWidth,
                        rect.top + theme::kSpaceLg,
                        rect.right - theme::kSpaceLg,
                        rect.bottom - theme::kSpaceMd - kLabelHeight)};
  if (plot.area.right <= plot.area.left || plot.area.bottom <= plot.area.top)
    return;

  DrawGrid(ctx, text, brushes, plot, rect);

  D2D1_RECT_F clip = plot.area;
  clip.top -= kMarkerRadius;
  clip.bottom += kMarkerRadius;
  ctx->PushAxisAlignedClip(clip, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
  DrawCurve(ctx, brushes, config, plot);
  DrawMarkers(ctx, text, brushes, config, plot);
  ctx->PopAxisAlignedClip();
}

}
