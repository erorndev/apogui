#include "ui/MainView.h"

#include "ui/ResponseCurve.h"

#include <wrl/client.h>

#include <format>
#include <string>

using Microsoft::WRL::ComPtr;

namespace apo {
namespace {

D2D1_RECT_F Inset(D2D1_RECT_F rect, float dx) {
  rect.left += dx;
  rect.right -= dx;
  return rect;
}

std::wstring BandLabel(const Band &band) {
  std::string_view code = TypeCode(band.type);
  std::wstring label(code.begin(), code.end());
  label += std::format(L"  {:.0f} Hz", band.frequencyHz);
  if (HasGain(band.type))
    label += std::format(L"  {:+.1f} dB", band.gainDb);
  label += std::format(L"  Q {:.2f}", band.q);
  return label;
}

}

MainView::MainView(ApoConfig config, std::wstring status)
    : config_(std::move(config)), status_(std::move(status)),
      root_(YGNodeNew()) {
  YGNodeRef root = root_.get();
  YGNodeStyleSetFlexDirection(root, YGFlexDirectionColumn);

  header_ = AddChild(root);
  YGNodeStyleSetHeight(header_, 48.0f);

  YGNodeRef body = AddChild(root);
  YGNodeStyleSetFlexDirection(body, YGFlexDirectionRow);
  YGNodeStyleSetFlexGrow(body, 1.0f);
  YGNodeStyleSetPadding(body, YGEdgeAll, 16.0f);
  YGNodeStyleSetGap(body, YGGutterColumn, 16.0f);

  curve_ = AddChild(body);
  YGNodeStyleSetFlexGrow(curve_, 1.0f);

  panel_ = AddChild(body);
  YGNodeStyleSetWidth(panel_, 300.0f);
  YGNodeStyleSetFlexDirection(panel_, YGFlexDirectionColumn);
  YGNodeStyleSetPadding(panel_, YGEdgeAll, 12.0f);
  YGNodeStyleSetGap(panel_, YGGutterRow, 4.0f);

  for (const ConfigEntry &entry : config_.entries) {
    if (const auto *band = std::get_if<Band>(&entry)) {
      YGNodeRef row = AddChild(panel_);
      YGNodeStyleSetHeight(row, 28.0f);
      rows_.push_back(row);
      rowBands_.push_back(band);
    }
  }
}

void MainView::Arrange(float width, float height) {
  YGNodeRef root = root_.get();
  YGNodeStyleSetWidth(root, width);
  YGNodeStyleSetHeight(root, height);
  YGNodeCalculateLayout(root, width, height, YGDirectionLTR);
}

void MainView::Draw(ID2D1DeviceContext *ctx, Text &text) {
  ctx->Clear(D2D1::ColorF(0x121212));

  ComPtr<ID2D1SolidColorBrush> surface;
  ComPtr<ID2D1SolidColorBrush> textBrush;
  ComPtr<ID2D1SolidColorBrush> mutedBrush;
  ctx->CreateSolidColorBrush(D2D1::ColorF(0x1E1E1E), &surface);
  ctx->CreateSolidColorBrush(D2D1::ColorF(0xE0E0E0), &textBrush);
  ctx->CreateSolidColorBrush(D2D1::ColorF(0x7A7A7A), &mutedBrush);

  D2D1_RECT_F headerRect = Inset(AbsoluteRect(header_), 16.0f);
  text.Draw(ctx, L"ApoGUI", headerRect, textBrush.Get(), 16.0f);
  headerRect.left += 80.0f;
  text.Draw(ctx, status_, headerRect, mutedBrush.Get(), 13.0f);

  D2D1_RECT_F curveRect = AbsoluteRect(curve_);
  ctx->FillRectangle(curveRect, surface.Get());
  DrawResponseCurve(ctx, text, config_, curveRect);

  ctx->FillRectangle(AbsoluteRect(panel_), surface.Get());
  for (size_t i = 0; i < rows_.size(); ++i) {
    const Band &band = *rowBands_[i];
    text.Draw(ctx, BandLabel(band), Inset(AbsoluteRect(rows_[i]), 8.0f),
              band.enabled ? textBrush.Get() : mutedBrush.Get(), 13.0f);
  }
}

}
