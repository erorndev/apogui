#include "ui/MainView.h"

#include "ui/ResponseCurve.h"

#include <format>
#include <string>

namespace apo {
namespace {

constexpr float kStackBelowWidth = 720.0f;
constexpr float kPanelWidth = 300.0f;
constexpr float kSectionHeaderHeight = 48.0f;
constexpr float kTableHeaderHeight = 28.0f;
constexpr float kRowHeight = 32.0f;
constexpr float kMinCurveHeight = 220.0f;
constexpr float kBadgeRadius = 8.0f;

struct Column {
  float x;
  float width;
};

constexpr Column kIndexColumn{0.0f, 20.0f};
constexpr Column kTypeColumn{32.0f, 40.0f};
constexpr Column kFreqColumn{72.0f, 72.0f};
constexpr Column kGainColumn{144.0f, 64.0f};
constexpr Column kQColumn{208.0f, 44.0f};
constexpr Column kStateColumn{252.0f, 48.0f};

D2D1_RECT_F Cell(const D2D1_RECT_F &row, Column column) {
  return D2D1::RectF(row.left + column.x, row.top,
                     row.left + column.x + column.width, row.bottom);
}

D2D1_RECT_F TopHalf(D2D1_RECT_F rect) {
  rect.bottom = (rect.top + rect.bottom) * 0.5f + 2.0f;
  return rect;
}

D2D1_RECT_F BottomHalf(D2D1_RECT_F rect) {
  rect.top = (rect.top + rect.bottom) * 0.5f + 2.0f;
  return rect;
}

std::wstring FrequencyText(double hz) {
  return hz >= 1000.0 ? std::format(L"{:.3g}k", hz / 1000.0)
                      : std::format(L"{:.0f}", hz);
}

std::wstring DeviceText(const ApoConfig &config) {
  constexpr std::string_view kKey = "Device:";
  for (const ConfigEntry &entry : config.entries) {
    const auto *raw = std::get_if<std::string>(&entry);
    if (!raw || raw->compare(0, kKey.size(), kKey) != 0)
      continue;
    std::string name = raw->substr(kKey.size());
    size_t guid = name.rfind(" {");
    if (guid != std::string::npos)
      name.resize(guid);
    size_t start = name.find_first_not_of(' ');
    if (start == std::string::npos)
      break;
    return std::wstring(name.begin() + start, name.end());
  }
  return L"All devices";
}

std::wstring TypeText(Band::Type type) {
  std::string_view code = TypeCode(type);
  return std::wstring(code.begin(), code.end());
}

}

MainView::MainView(ApoConfig config, std::wstring message)
    : config_(std::move(config)), message_(std::move(message)),
      root_(YGNodeNew()) {
  YGNodeRef root = root_.get();
  YGNodeStyleSetPadding(root, YGEdgeHorizontal, theme::kSpaceXl);
  YGNodeStyleSetPadding(root, YGEdgeVertical, theme::kSpaceLg);
  YGNodeStyleSetGap(root, YGGutterAll, theme::kSpaceXl * 2.0f);

  chartColumn_ = AddChild(root);
  YGNodeStyleSetFlexGrow(chartColumn_, 1.0f);
  YGNodeStyleSetFlexDirection(chartColumn_, YGFlexDirectionColumn);

  chartHeader_ = AddChild(chartColumn_);
  YGNodeStyleSetHeight(chartHeader_, kSectionHeaderHeight);

  curve_ = AddChild(chartColumn_);
  YGNodeStyleSetFlexGrow(curve_, 1.0f);
  YGNodeStyleSetMinHeight(curve_, kMinCurveHeight);

  panel_ = AddChild(root);
  YGNodeStyleSetFlexDirection(panel_, YGFlexDirectionColumn);

  panelTitle_ = AddChild(panel_);
  YGNodeStyleSetHeight(panelTitle_, kSectionHeaderHeight);

  tableHeader_ = AddChild(panel_);
  YGNodeStyleSetHeight(tableHeader_, kTableHeaderHeight);
  YGNodeStyleSetWidth(tableHeader_, kPanelWidth);

  for (const ConfigEntry &entry : config_.entries) {
    if (const auto *band = std::get_if<Band>(&entry)) {
      YGNodeRef row = AddChild(panel_);
      YGNodeStyleSetHeight(row, kRowHeight);
      YGNodeStyleSetWidth(row, kPanelWidth);
      rows_.push_back(row);
      rowBands_.push_back(band);
    }
  }
}

void MainView::SetPalette(const Palette &palette) { palette_ = palette; }

void MainView::Arrange(float width, float height) {
  YGNodeRef root = root_.get();
  stacked_ = width < kStackBelowWidth;
  YGNodeStyleSetFlexDirection(root, stacked_ ? YGFlexDirectionColumn
                                             : YGFlexDirectionRow);
  if (stacked_)
    YGNodeStyleSetWidthAuto(panel_);
  else
    YGNodeStyleSetWidth(panel_, kPanelWidth);

  YGNodeStyleSetWidth(root, width);
  YGNodeStyleSetHeight(root, height);
  YGNodeCalculateLayout(root, width, height, YGDirectionLTR);
}

void MainView::Draw(ID2D1DeviceContext *ctx, Text &text) {
  ctx->Clear(D2D1::ColorF(palette_.background.rgb));
  DrawChartHeader(ctx, text);
  DrawResponseCurve(ctx, text, brushes_, palette_, config_,
                    AbsoluteRect(curve_));
  DrawSeparator(ctx);
  DrawBandList(ctx, text);
}

void MainView::DrawChartHeader(ID2D1DeviceContext *ctx, Text &text) {
  D2D1_RECT_F header = AbsoluteRect(chartHeader_);
  text.Draw(ctx, L"Frequency response", TopHalf(header),
            brushes_.Get(ctx, palette_.label), theme::kTitle);

  std::wstring summary = message_;
  if (summary.empty()) {
    double preamp = 0.0;
    for (const ConfigEntry &entry : config_.entries) {
      if (const auto *p = std::get_if<Preamp>(&entry))
        preamp += p->gainDb;
    }
    size_t on = 0;
    for (const Band *band : rowBands_)
      on += band->enabled ? 1 : 0;
    summary = std::format(L"Preamp {:+.1f} dB, {} of {} bands on", preamp,
                          on, rowBands_.size());
  }
  text.Draw(ctx, summary, BottomHalf(header),
            brushes_.Get(ctx, palette_.secondaryLabel), theme::kCaption);
}

void MainView::DrawSeparator(ID2D1DeviceContext *ctx) {
  D2D1_RECT_F chart = AbsoluteRect(chartColumn_);
  D2D1_RECT_F panel = AbsoluteRect(panel_);
  ID2D1SolidColorBrush *line = brushes_.Get(ctx, palette_.separator);
  if (stacked_) {
    float y = (chart.bottom + panel.top) * 0.5f;
    ctx->DrawLine(D2D1::Point2F(chart.left, y), D2D1::Point2F(chart.right, y),
                  line);
  } else {
    float x = (chart.right + panel.left) * 0.5f;
    ctx->DrawLine(D2D1::Point2F(x, chart.top + theme::kSpaceLg),
                  D2D1::Point2F(x, chart.bottom), line);
  }
}

void MainView::DrawBandList(ID2D1DeviceContext *ctx, Text &text) {
  ID2D1SolidColorBrush *label = brushes_.Get(ctx, palette_.label);
  ID2D1SolidColorBrush *secondary = brushes_.Get(ctx, palette_.secondaryLabel);

  D2D1_RECT_F title = AbsoluteRect(panelTitle_);
  text.Draw(ctx, L"Bands", TopHalf(title), label, theme::kTitle);
  text.Draw(ctx, DeviceText(config_), BottomHalf(title), secondary,
            theme::kCaption);

  D2D1_RECT_F head = AbsoluteRect(tableHeader_);
  text.Draw(ctx, L"#", Cell(head, kIndexColumn), secondary,
            theme::kCaptionCenter);
  text.Draw(ctx, L"Type", Cell(head, kTypeColumn), secondary, theme::kCaption);
  text.Draw(ctx, L"Freq (Hz)", Cell(head, kFreqColumn), secondary,
            theme::kCaptionRight);
  text.Draw(ctx, L"Gain (dB)", Cell(head, kGainColumn), secondary,
            theme::kCaptionRight);
  text.Draw(ctx, L"Q", Cell(head, kQColumn), secondary, theme::kCaptionRight);
  ctx->DrawLine(D2D1::Point2F(head.left, head.bottom - 0.5f),
                D2D1::Point2F(head.right, head.bottom - 0.5f),
                brushes_.Get(ctx, palette_.separator));

  if (rows_.empty()) {
    D2D1_RECT_F empty = head;
    empty.top = head.bottom;
    empty.bottom = empty.top + kRowHeight;
    text.Draw(ctx, L"No bands yet", empty, secondary, theme::kBody);
    return;
  }

  for (size_t i = 0; i < rows_.size(); ++i) {
    const Band &band = *rowBands_[i];
    D2D1_RECT_F row = AbsoluteRect(rows_[i]);
    ID2D1SolidColorBrush *ink = band.enabled ? label : secondary;

    D2D1_RECT_F badge = Cell(row, kIndexColumn);
    D2D1_POINT_2F center = D2D1::Point2F((badge.left + badge.right) * 0.5f,
                                         (badge.top + badge.bottom) * 0.5f);
    D2D1_ELLIPSE circle = D2D1::Ellipse(center, kBadgeRadius, kBadgeRadius);
    std::wstring number = std::to_wstring(i + 1);
    if (band.enabled) {
      ctx->FillEllipse(circle, brushes_.Get(ctx, palette_.accent));
      text.Draw(ctx, number, badge, brushes_.Get(ctx, palette_.onAccent),
                theme::kBadge);
    } else {
      ctx->DrawEllipse(circle, secondary, 1.0f);
      text.Draw(ctx, number, badge, secondary, theme::kBadge);
    }

    text.Draw(ctx, TypeText(band.type), Cell(row, kTypeColumn), ink,
              theme::kBody);
    text.Draw(ctx, FrequencyText(band.frequencyHz), Cell(row, kFreqColumn),
              ink, theme::kBodyRight);
    if (HasGain(band.type))
      text.Draw(ctx, std::format(L"{:+.1f}", band.gainDb),
                Cell(row, kGainColumn), ink, theme::kBodyRight);
    text.Draw(ctx, std::format(L"{:.2f}", band.q), Cell(row, kQColumn), ink,
              theme::kBodyRight);
    if (!band.enabled)
      text.Draw(ctx, L"Off", Cell(row, kStateColumn), secondary,
                theme::kCaptionRight);
  }
}

}
