#include "ui/ResponseCurve.h"

#include "dsp/Response.h"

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
constexpr float kPadding = 12.0f;
constexpr float kLabelWidth = 32.0f;
constexpr float kLabelHeight = 16.0f;

constexpr double kGridHz[] = {20,   50,   100,  200,   500,
                              1000, 2000, 5000, 10000, 20000};
constexpr double kLabelHz[] = {100, 1000, 10000};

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

}

void DrawResponseCurve(ID2D1DeviceContext *ctx, Text &text,
                       const ApoConfig &config, const D2D1_RECT_F &rect) {
  Plot plot{D2D1::RectF(rect.left + kPadding + kLabelWidth, rect.top + kPadding,
                        rect.right - kPadding,
                        rect.bottom - kPadding - kLabelHeight)};
  if (plot.area.right <= plot.area.left || plot.area.bottom <= plot.area.top)
    return;

  ComPtr<ID2D1SolidColorBrush> gridBrush;
  ComPtr<ID2D1SolidColorBrush> zeroBrush;
  ComPtr<ID2D1SolidColorBrush> labelBrush;
  ComPtr<ID2D1SolidColorBrush> curveBrush;
  ctx->CreateSolidColorBrush(D2D1::ColorF(0x2A2A2A), &gridBrush);
  ctx->CreateSolidColorBrush(D2D1::ColorF(0x444444), &zeroBrush);
  ctx->CreateSolidColorBrush(D2D1::ColorF(0x7A7A7A), &labelBrush);
  ctx->CreateSolidColorBrush(D2D1::ColorF(0xFFA040), &curveBrush);

  for (double hz : kGridHz) {
    float x = plot.X(hz);
    ctx->DrawLine(D2D1::Point2F(x, plot.area.top),
                  D2D1::Point2F(x, plot.area.bottom), gridBrush.Get());
  }
  for (double hz : kLabelHz) {
    float x = plot.X(hz);
    text.Draw(ctx, HzLabel(hz),
              D2D1::RectF(x - kLabelWidth * 0.5f, plot.area.bottom,
                          x + kLabelWidth, plot.area.bottom + kLabelHeight),
              labelBrush.Get(), 11.0f);
  }

  for (int db = -15; db <= 15; db += 5) {
    float y = plot.Y(db);
    ctx->DrawLine(D2D1::Point2F(plot.area.left, y),
                  D2D1::Point2F(plot.area.right, y),
                  db == 0 ? zeroBrush.Get() : gridBrush.Get());
    text.Draw(ctx, db == 0 ? std::wstring(L"0") : std::format(L"{:+}", db),
              D2D1::RectF(rect.left + kPadding, y - kLabelHeight * 0.5f,
                          plot.area.left, y + kLabelHeight * 0.5f),
              labelBrush.Get(), 11.0f);
  }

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

  ctx->PushAxisAlignedClip(plot.area, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
  ctx->DrawGeometry(path.Get(), curveBrush.Get(), 2.0f);
  ctx->PopAxisAlignedClip();
}

}
