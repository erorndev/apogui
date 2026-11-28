#include "ui/Glass.h"

#include <algorithm>

namespace apo {

void Glass::DrawBackdrop(ID2D1DeviceContext *ctx, const D2D1_SIZE_F &size) {
  ctx->Clear(D2D1::ColorF(theme::kBackground.rgb));
  float span = std::max(size.width, size.height);
  DrawGlow(ctx, theme::kGlowGreen,
           D2D1::Point2F(size.width * 0.22f, size.height * 0.18f),
           span * 0.45f);
  DrawGlow(ctx, theme::kGlowViolet,
           D2D1::Point2F(size.width * 0.88f, size.height * 0.85f),
           span * 0.42f);
  DrawGlow(ctx, theme::kGlowSky,
           D2D1::Point2F(size.width * 0.12f, size.height * 1.0f),
           span * 0.35f);
}

void Glass::DrawPanel(ID2D1DeviceContext *ctx, Brushes &brushes,
                      const D2D1_RECT_F &rect) {
  D2D1_ROUNDED_RECT shape =
      D2D1::RoundedRect(rect, theme::kRadius, theme::kRadius);
  ctx->FillRoundedRectangle(shape, brushes.Get(ctx, theme::kGlassFill));

  D2D1_ROUNDED_RECT edge = D2D1::RoundedRect(
      D2D1::RectF(rect.left + 0.5f, rect.top + 0.5f, rect.right - 0.5f,
                  rect.bottom - 0.5f),
      theme::kRadius - 0.5f, theme::kRadius - 0.5f);
  ctx->DrawRoundedRectangle(edge, brushes.Get(ctx, theme::kGlassBorder), 1.0f);

  ctx->DrawLine(D2D1::Point2F(rect.left + theme::kRadius, rect.top + 0.5f),
                D2D1::Point2F(rect.right - theme::kRadius, rect.top + 0.5f),
                brushes.Get(ctx, theme::kGlassHighlight), 1.0f);
}

void Glass::DrawGlow(ID2D1DeviceContext *ctx, Color color,
                     D2D1_POINT_2F center, float radius) {
  auto key = std::make_pair(color.rgb, color.alpha);
  auto it = glows_.find(key);
  if (it == glows_.end()) {
    D2D1_GRADIENT_STOP stops[] = {
        {0.0f, D2D1::ColorF(color.rgb, color.alpha)},
        {0.5f, D2D1::ColorF(color.rgb, color.alpha * 0.35f)},
        {1.0f, D2D1::ColorF(color.rgb, 0.0f)},
    };
    Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> collection;
    Microsoft::WRL::ComPtr<ID2D1RadialGradientBrush> brush;
    if (FAILED(ctx->CreateGradientStopCollection(stops, 3, &collection)) ||
        FAILED(ctx->CreateRadialGradientBrush(
            D2D1::RadialGradientBrushProperties(center, D2D1::Point2F(),
                                                radius, radius),
            collection.Get(), &brush)))
      return;
    it = glows_.emplace(key, brush).first;
  }

  ID2D1RadialGradientBrush *brush = it->second.Get();
  brush->SetCenter(center);
  brush->SetRadiusX(radius);
  brush->SetRadiusY(radius);
  ctx->FillEllipse(D2D1::Ellipse(center, radius, radius), brush);
}

}
