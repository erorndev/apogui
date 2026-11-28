#include "ui/MainView.h"

#include "ui/ResponseCurve.h"
#include "ui/Theme.h"

#include <format>
#include <string>

namespace apo {
namespace {

constexpr float kHeaderHeight = 44.0f;
constexpr float kPanelWidth = 320.0f;
constexpr float kPanelHeaderHeight = 28.0f;
constexpr float kRowHeight = 32.0f;
constexpr float kBadgeRadius = 9.0f;

struct Column {
  float x;
  float width;
};

constexpr Column kIndexColumn{0.0f, 24.0f};
constexpr Column kTypeColumn{32.0f, 40.0f};
constexpr Column kFreqColumn{72.0f, 72.0f};
constexpr Column kGainColumn{144.0f, 64.0f};
constexpr Column kQColumn{208.0f, 48.0f};
constexpr Column kStateColumn{256.0f, 40.0f};

D2D1_RECT_F Cell(const D2D1_RECT_F &row, Column column) {
  return D2D1::RectF(row.left + column.x, row.top,
                     row.left + column.x + column.width, row.bottom);
}

std::wstring FrequencyText(double hz) {
  return hz >= 1000.0 ? std::format(L"{:.3g}k", hz / 1000.0)
                      : std::format(L"{:.0f}", hz);
}

std::wstring TypeText(Band::Type type) {
  std::string_view code = TypeCode(type);
  return std::wstring(code.begin(), code.end());
}

}

MainView::MainView(ApoConfig config, std::wstring status)
    : config_(std::move(config)), status_(std::move(status)),
      root_(YGNodeNew()) {
  YGNodeRef root = root_.get();
  YGNodeStyleSetFlexDirection(root, YGFlexDirectionColumn);

  header_ = AddChild(root);
  YGNodeStyleSetHeight(header_, kHeaderHeight);

  YGNodeRef body = AddChild(root);
  YGNodeStyleSetFlexDirection(body, YGFlexDirectionRow);
  YGNodeStyleSetFlexGrow(body, 1.0f);
  YGNodeStyleSetPadding(body, YGEdgeHorizontal, theme::kSpaceLg);
  YGNodeStyleSetPadding(body, YGEdgeBottom, theme::kSpaceLg);
  YGNodeStyleSetGap(body, YGGutterColumn, theme::kSpaceMd);

  curve_ = AddChild(body);
  YGNodeStyleSetFlexGrow(curve_, 1.0f);

  panel_ = AddChild(body);
  YGNodeStyleSetWidth(panel_, kPanelWidth);
  YGNodeStyleSetFlexDirection(panel_, YGFlexDirectionColumn);
  YGNodeStyleSetPadding(panel_, YGEdgeAll, theme::kSpaceMd);
  YGNodeStyleSetGap(panel_, YGGutterRow, 2.0f);

  panelHeader_ = AddChild(panel_);
  YGNodeStyleSetHeight(panelHeader_, kPanelHeaderHeight);

  for (const ConfigEntry &entry : config_.entries) {
    if (const auto *band = std::get_if<Band>(&entry)) {
      YGNodeRef row = AddChild(panel_);
      YGNodeStyleSetHeight(row, kRowHeight);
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
  ctx->Clear(D2D1::ColorF(theme::kBackground));

  D2D1_RECT_F header = AbsoluteRect(header_);
  header.left += theme::kSpaceLg;
  header.right -= theme::kSpaceLg;
  text.Draw(ctx, L"ApoGUI", header, brushes_.Get(ctx, theme::kText),
            theme::kTitle);
  header.left += 72.0f;
  text.Draw(ctx, status_, header, brushes_.Get(ctx, theme::kTextMuted),
            theme::kCaption);

  D2D1_RECT_F curveRect = AbsoluteRect(curve_);
  ctx->FillRoundedRectangle(
      D2D1::RoundedRect(curveRect, theme::kRadius, theme::kRadius),
      brushes_.Get(ctx, theme::kSurface));
  DrawResponseCurve(ctx, text, brushes_, config_, curveRect);

  DrawBandPanel(ctx, text);
}

void MainView::DrawBandPanel(ID2D1DeviceContext *ctx, Text &text) {
  ctx->FillRoundedRectangle(D2D1::RoundedRect(AbsoluteRect(panel_),
                                              theme::kRadius, theme::kRadius),
                            brushes_.Get(ctx, theme::kSurface));

  ID2D1SolidColorBrush *muted = brushes_.Get(ctx, theme::kTextMuted);
  ID2D1SolidColorBrush *body = brushes_.Get(ctx, theme::kText);

  D2D1_RECT_F head = AbsoluteRect(panelHeader_);
  text.Draw(ctx, L"#", Cell(head, kIndexColumn), muted, theme::kCaptionCenter);
  text.Draw(ctx, L"Type", Cell(head, kTypeColumn), muted, theme::kCaption);
  text.Draw(ctx, L"Freq Hz", Cell(head, kFreqColumn), muted,
            theme::kCaptionRight);
  text.Draw(ctx, L"Gain dB", Cell(head, kGainColumn), muted,
            theme::kCaptionRight);
  text.Draw(ctx, L"Q", Cell(head, kQColumn), muted, theme::kCaptionRight);
  ctx->DrawLine(D2D1::Point2F(head.left, head.bottom),
                D2D1::Point2F(head.right, head.bottom),
                brushes_.Get(ctx, theme::kBorder));

  if (rows_.empty()) {
    D2D1_RECT_F empty = head;
    empty.top = head.bottom + theme::kSpaceSm;
    empty.bottom = empty.top + kRowHeight;
    text.Draw(ctx, L"No bands", empty, muted, theme::kBody);
    return;
  }

  for (size_t i = 0; i < rows_.size(); ++i) {
    const Band &band = *rowBands_[i];
    D2D1_RECT_F row = AbsoluteRect(rows_[i]);
    ID2D1SolidColorBrush *ink = band.enabled ? body : muted;

    D2D1_RECT_F badge = Cell(row, kIndexColumn);
    D2D1_POINT_2F center = D2D1::Point2F((badge.left + badge.right) * 0.5f,
                                         (badge.top + badge.bottom) * 0.5f);
    D2D1_ELLIPSE circle = D2D1::Ellipse(center, kBadgeRadius, kBadgeRadius);
    if (band.enabled) {
      ctx->FillEllipse(circle, brushes_.Get(ctx, theme::BandColor(i)));
      text.Draw(ctx, std::to_wstring(i + 1), badge,
                brushes_.Get(ctx, theme::kTextOnColor), theme::kBadge);
    } else {
      ctx->DrawEllipse(circle, muted, 1.5f);
      text.Draw(ctx, std::to_wstring(i + 1), badge, muted, theme::kBadge);
    }

    text.Draw(ctx, TypeText(band.type), Cell(row, kTypeColumn), ink,
              theme::kBody);
    text.Draw(ctx, FrequencyText(band.frequencyHz), Cell(row, kFreqColumn),
              ink, theme::kBodyRight);
    text.Draw(ctx,
              HasGain(band.type) ? std::format(L"{:+.1f}", band.gainDb)
                                 : std::wstring(L"—"),
              Cell(row, kGainColumn), ink, theme::kBodyRight);
    text.Draw(ctx, std::format(L"{:.2f}", band.q), Cell(row, kQColumn), ink,
              theme::kBodyRight);
    if (!band.enabled)
      text.Draw(ctx, L"off", Cell(row, kStateColumn), muted,
                theme::kCaptionRight);
  }
}

}
