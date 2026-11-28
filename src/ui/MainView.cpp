#include "ui/MainView.h"

#include "core/ValueParse.h"
#include "ui/ResponseCurve.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <format>
#include <string>

namespace apo {
namespace {

constexpr float kStackBelowWidth = 720.0f;
constexpr float kPanelWidth = 300.0f;
constexpr float kSectionHeaderHeight = 48.0f;
constexpr float kTableHeaderHeight = 28.0f;
constexpr float kRowHeight = 32.0f;
constexpr float kRowInset = 6.0f;
constexpr float kMinCurveHeight = 220.0f;
constexpr float kBadgeRadius = 8.0f;
constexpr float kMarkerHitRadius = 12.0f;

constexpr double kMinGainDb = -20.0;
constexpr double kMaxGainDb = 20.0;
constexpr double kMinQ = 0.1;
constexpr double kMaxQ = 20.0;
constexpr double kQStep = 1.12;
constexpr double kFreqStepOctaves = 1.0 / 24.0;
constexpr double kFineFreqStepOctaves = 1.0 / 96.0;
constexpr double kDefaultFrequencyHz = 1000.0;
constexpr double kDefaultQ = 1.41;
constexpr size_t kMaxUndo = 100;
constexpr float kButtonHeight = 24.0f;
constexpr float kAddButtonWidth = 72.0f;
constexpr float kRemoveButtonWidth = 64.0f;
constexpr double kGainStepDb = 0.5;
constexpr double kFineGainStepDb = 0.1;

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

constexpr Column kFieldColumns[] = {kFreqColumn, kGainColumn, kQColumn};
constexpr float kFieldPadding = 4.0f;
constexpr size_t kMaxFieldLength = 12;

D2D1_RECT_F FieldRect(const D2D1_RECT_F &row, Column column) {
  D2D1_RECT_F cell = Cell(row, column);
  return D2D1::RectF(cell.left + 2.0f, cell.top + 4.0f,
                     cell.right + kFieldPadding, cell.bottom - 4.0f);
}

bool IsFieldChar(wchar_t c) {
  return (c >= L'0' && c <= L'9') || wcschr(L".,+-kKhHzZdDbB ", c) != nullptr;
}

std::string Narrow(const std::wstring &text) {
  std::string out;
  for (wchar_t c : text)
    out += static_cast<char>(c);
  return out;
}

D2D1_RECT_F TopHalf(D2D1_RECT_F rect) {
  rect.bottom = (rect.top + rect.bottom) * 0.5f + 2.0f;
  return rect;
}

D2D1_RECT_F BottomHalf(D2D1_RECT_F rect) {
  rect.top = (rect.top + rect.bottom) * 0.5f + 2.0f;
  return rect;
}

bool Contains(const D2D1_RECT_F &rect, float x, float y) {
  return x >= rect.left && x < rect.right && y >= rect.top && y < rect.bottom;
}

D2D1_RECT_F RowHighlight(const D2D1_RECT_F &row) {
  return D2D1::RectF(row.left - kRowInset, row.top, row.right + kRowInset,
                     row.bottom);
}

std::wstring FrequencyText(double hz) {
  return hz >= 1000.0 ? std::format(L"{:.3g}k", hz / 1000.0)
                      : std::format(L"{:.0f}", hz);
}

std::wstring DeviceText(const std::string &device) {
  std::string name = device;
  size_t guid = name.rfind(" {");
  if (guid != std::string::npos)
    name.resize(guid);
  if (name.empty())
    return L"All devices";
  return std::wstring(name.begin(), name.end());
}

std::wstring TypeText(Band::Type type) {
  std::string_view code = TypeCode(type);
  return std::wstring(code.begin(), code.end());
}

double RoundTo(double value, double perUnit) {
  return std::round(value * perUnit) / perUnit;
}

void RoundBand(Band &band) {
  band.frequencyHz =
      RoundTo(band.frequencyHz, band.frequencyHz < 100.0 ? 10.0 : 1.0);
  band.gainDb = RoundTo(band.gainDb, 10.0);
  band.q = RoundTo(band.q, 100.0);
}

double ShiftOctaves(double hz, double octaves) {
  return std::clamp(hz * std::pow(2.0, octaves), kCurveMinHz, kCurveMaxHz);
}

}

MainView::MainView(Profile profile, std::wstring message)
    : profile_(std::move(profile)), config_(ToApoConfig(profile_)),
      message_(std::move(message)), root_(YGNodeNew()) {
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

  RebuildRows();
}

void MainView::RebuildRows() {
  for (YGNodeRef row : rows_) {
    YGNodeRemoveChild(panel_, row);
    YGNodeFree(row);
  }
  rows_.clear();
  for (size_t i = 0; i < profile_.bands.size(); ++i) {
    YGNodeRef row = AddChild(panel_);
    YGNodeStyleSetHeight(row, kRowHeight);
    YGNodeStyleSetWidth(row, kPanelWidth);
    rows_.push_back(row);
  }
}

void MainView::Checkpoint() {
  undo_.push_back(profile_);
  if (undo_.size() > kMaxUndo)
    undo_.erase(undo_.begin());
  redo_.clear();
}

bool MainView::Undo() {
  if (undo_.empty())
    return false;
  redo_.push_back(profile_);
  profile_ = std::move(undo_.back());
  undo_.pop_back();
  RebuildRows();
  Refresh();
  return true;
}

bool MainView::Redo() {
  if (redo_.empty())
    return false;
  undo_.push_back(profile_);
  profile_ = std::move(redo_.back());
  redo_.pop_back();
  RebuildRows();
  Refresh();
  return true;
}

void MainView::AddBand(double frequencyHz) {
  Checkpoint();
  profile_.bands.push_back(
      Band{Band::Type::Peaking, frequencyHz, 0.0, kDefaultQ, true});
  RebuildRows();
  selected_ = profile_.bands.size() - 1;
  Changed(*selected_);
}

void MainView::RemoveSelected() {
  if (!selected_)
    return;
  Checkpoint();
  profile_.bands.erase(profile_.bands.begin() +
                       static_cast<std::ptrdiff_t>(*selected_));
  RebuildRows();
  if (profile_.bands.empty())
    selected_.reset();
  else
    selected_ = std::min(*selected_, profile_.bands.size() - 1);
  hovered_.reset();
  Refresh();
}

void MainView::CycleType(size_t band) {
  Checkpoint();
  Band &b = profile_.bands[band];
  size_t next = 0;
  for (size_t i = 0; i < std::size(kBandTypes); ++i) {
    if (kBandTypes[i] == b.type)
      next = (i + 1) % std::size(kBandTypes);
  }
  b.type = kBandTypes[next];
  selected_ = band;
  Changed(band);
}

void MainView::SetPalette(const Palette &palette) { palette_ = palette; }

void MainView::SetMessage(std::wstring message) {
  message_ = std::move(message);
}

bool MainView::TakeEdited() {
  bool edited = edited_;
  edited_ = false;
  return edited;
}

void MainView::Changed(size_t band) {
  RoundBand(profile_.bands[band]);
  Refresh();
}

void MainView::Refresh() {
  if (selected_ && *selected_ >= profile_.bands.size())
    selected_.reset();
  if (hovered_ && *hovered_ >= profile_.bands.size())
    hovered_.reset();
  config_ = ToApoConfig(profile_);
  edited_ = true;
}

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

std::optional<size_t> MainView::HitTest(float x, float y) const {
  CurvePlot plot = CurvePlot::For(AbsoluteRect(curve_));
  if (plot.Valid()) {
    for (size_t i = profile_.bands.size(); i-- > 0;) {
      const Band &band = profile_.bands[i];
      if (band.frequencyHz < kCurveMinHz || band.frequencyHz > kCurveMaxHz)
        continue;
      D2D1_POINT_2F c = MarkerCenter(plot, config_, band);
      float dx = x - c.x;
      float dy = y - c.y;
      if (dx * dx + dy * dy <= kMarkerHitRadius * kMarkerHitRadius)
        return i;
    }
  }
  for (size_t i = 0; i < rows_.size(); ++i) {
    if (Contains(RowHighlight(AbsoluteRect(rows_[i])), x, y))
      return i;
  }
  return std::nullopt;
}

bool MainView::OnMouseMove(float x, float y) {
  if (drag_) {
    Band &band = profile_.bands[drag_->band];
    CurvePlot plot = CurvePlot::For(AbsoluteRect(curve_));
    band.frequencyHz = std::clamp(
        plot.HzAt(plot.X(drag_->startHz) + (x - drag_->startX)), kCurveMinHz,
        kCurveMaxHz);
    if (HasGain(band.type))
      band.gainDb =
          std::clamp(drag_->startGain - (y - drag_->startY) * plot.DbPerPixel(),
                     kMinGainDb, kMaxGainDb);
    drag_->moved = true;
    Changed(drag_->band);
    return true;
  }

  std::optional<size_t> hovered = HitTest(x, y);
  std::optional<Button> button = ButtonAt(x, y);
  if (hovered == hovered_ && button == hoveredButton_)
    return false;
  hovered_ = hovered;
  hoveredButton_ = button;
  return true;
}

bool MainView::OnMouseDown(float x, float y) {
  if (editor_) {
    D2D1_RECT_F field =
        FieldRect(AbsoluteRect(rows_[editor_->band]),
                  kFieldColumns[static_cast<int>(editor_->field)]);
    if (Contains(field, x, y)) {
      editor_->replaceAll = false;
      return true;
    }
    CommitEdit();
    editor_.reset();
  }

  if (std::optional<Button> button = ButtonAt(x, y)) {
    if (*button == Button::Add)
      AddBand(kDefaultFrequencyHz);
    else
      RemoveSelected();
    return true;
  }

  std::optional<size_t> hit = HitTest(x, y);
  selected_ = hit;
  if (!hit)
    return true;

  CurvePlot plot = CurvePlot::For(AbsoluteRect(curve_));
  if (plot.Valid() && Contains(AbsoluteRect(curve_), x, y)) {
    const Band &band = profile_.bands[*hit];
    Checkpoint();
    drag_ = Drag{*hit, x, y, band.frequencyHz, band.gainDb};
  }
  return true;
}

std::optional<MainView::Button> MainView::ButtonAt(float x, float y) const {
  if (Contains(ButtonRect(Button::Add), x, y))
    return Button::Add;
  if (selected_ && Contains(ButtonRect(Button::Remove), x, y))
    return Button::Remove;
  return std::nullopt;
}

D2D1_RECT_F MainView::ButtonRect(Button button) const {
  D2D1_RECT_F title = TopHalf(AbsoluteRect(panelTitle_));
  float right = title.left + kPanelWidth + kRowInset;
  float height = kButtonHeight;
  float top = (title.top + title.bottom - height) * 0.5f;
  float width = button == Button::Add ? kAddButtonWidth : kRemoveButtonWidth;
  if (button == Button::Remove)
    right -= kAddButtonWidth + theme::kSpaceSm;
  return D2D1::RectF(right - width, top, right, top + height);
}

void MainView::DrawButtons(ID2D1DeviceContext *ctx, Text &text) {
  auto draw = [&](Button button, std::wstring_view label, Color ink) {
    D2D1_RECT_F rect = ButtonRect(button);
    if (hoveredButton_ == button)
      ctx->FillRoundedRectangle(D2D1::RoundedRect(rect, 4.0f, 4.0f),
                                brushes_.Get(ctx, {palette_.label.rgb, 0.08f}));
    text.Draw(ctx, label, rect, brushes_.Get(ctx, ink), theme::kCaptionCenter);
  };
  draw(Button::Add, L"Add band", palette_.accent);
  if (selected_)
    draw(Button::Remove, L"Remove", palette_.label);
}

bool MainView::OnMouseUp() {
  if (!drag_)
    return false;
  if (!drag_->moved && !undo_.empty())
    undo_.pop_back();
  drag_.reset();
  return true;
}

bool MainView::OnWheel(float x, float y, float notches) {
  std::optional<size_t> target = HitTest(x, y);
  if (!target)
    target = selected_;
  if (!target)
    return false;
  Checkpoint();
  Band &band = profile_.bands[*target];
  band.q = std::clamp(band.q * std::pow(kQStep, notches), kMinQ, kMaxQ);
  selected_ = target;
  Changed(*target);
  return true;
}

bool MainView::OnKey(WPARAM key, bool shift, bool ctrl) {
  if (editor_)
    return OnEditorKey(key, shift);

  if (ctrl && key == 'Z')
    return shift ? Redo() : Undo();
  if (ctrl && key == 'Y')
    return Redo();
  if (key == VK_INSERT) {
    AddBand(kDefaultFrequencyHz);
    return true;
  }
  if (key == VK_DELETE) {
    bool had = selected_.has_value();
    RemoveSelected();
    return had;
  }

  size_t count = profile_.bands.size();
  if (count == 0)
    return false;

  if ((key == VK_RETURN || key == VK_F2) && selected_) {
    BeginEdit(*selected_, Field::Frequency);
    return true;
  }

  if (key == VK_TAB) {
    if (!selected_)
      selected_ = shift ? count - 1 : 0;
    else
      selected_ = (*selected_ + (shift ? count - 1 : 1)) % count;
    return true;
  }
  if (key == VK_ESCAPE) {
    bool had = selected_.has_value();
    selected_.reset();
    return had;
  }
  if (!selected_)
    return false;

  Profile before = profile_;
  Band &band = profile_.bands[*selected_];
  double freqStep = shift ? kFineFreqStepOctaves : kFreqStepOctaves;
  double gainStep = shift ? kFineGainStepDb : kGainStepDb;
  switch (key) {
  case VK_LEFT:
    band.frequencyHz = ShiftOctaves(band.frequencyHz, -freqStep);
    break;
  case VK_RIGHT:
    band.frequencyHz = ShiftOctaves(band.frequencyHz, freqStep);
    break;
  case VK_UP:
    if (!HasGain(band.type))
      return false;
    band.gainDb = std::clamp(band.gainDb + gainStep, kMinGainDb, kMaxGainDb);
    break;
  case VK_DOWN:
    if (!HasGain(band.type))
      return false;
    band.gainDb = std::clamp(band.gainDb - gainStep, kMinGainDb, kMaxGainDb);
    break;
  case VK_PRIOR:
    band.q = std::clamp(band.q * kQStep, kMinQ, kMaxQ);
    break;
  case VK_NEXT:
    band.q = std::clamp(band.q / kQStep, kMinQ, kMaxQ);
    break;
  case VK_SPACE:
    band.enabled = !band.enabled;
    break;
  default:
    return false;
  }
  undo_.push_back(std::move(before));
  if (undo_.size() > kMaxUndo)
    undo_.erase(undo_.begin());
  redo_.clear();
  Changed(*selected_);
  return true;
}

void MainView::Draw(ID2D1DeviceContext *ctx, Text &text) {
  ctx->Clear(D2D1::ColorF(palette_.background.rgb));
  DrawChartHeader(ctx, text);
  DrawResponseCurve(ctx, text, brushes_, palette_, config_,
                    AbsoluteRect(curve_), CurveState{selected_, hovered_});
  DrawSeparator(ctx);
  DrawBandList(ctx, text);
}

void MainView::DrawChartHeader(ID2D1DeviceContext *ctx, Text &text) {
  D2D1_RECT_F header = AbsoluteRect(chartHeader_);
  text.Draw(ctx, L"Frequency response", TopHalf(header),
            brushes_.Get(ctx, palette_.label), theme::kTitle);

  std::wstring summary = message_;
  if (summary.empty()) {
    size_t on = 0;
    for (const Band &band : profile_.bands)
      on += band.enabled ? 1 : 0;
    summary = std::format(L"Preamp {:+.1f} dB, {} of {} bands on",
                          profile_.preampDb, on, profile_.bands.size());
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
  DrawButtons(ctx, text);
  text.Draw(ctx, DeviceText(profile_.device), BottomHalf(title), secondary,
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
    text.Draw(ctx, L"No bands yet. Select Add band to create one.", empty,
              secondary, theme::kBody);
    return;
  }

  for (size_t i = 0; i < rows_.size(); ++i) {
    const Band &band = profile_.bands[i];
    D2D1_RECT_F row = AbsoluteRect(rows_[i]);
    ID2D1SolidColorBrush *ink = band.enabled ? label : secondary;

    if (selected_ == i || hovered_ == i) {
      Color tint = selected_ == i ? Color{palette_.accent.rgb, 0.16f}
                                  : Color{palette_.label.rgb, 0.06f};
      ctx->FillRoundedRectangle(
          D2D1::RoundedRect(RowHighlight(row), 4.0f, 4.0f),
          brushes_.Get(ctx, tint));
    }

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

    auto editing = [&](Field field) {
      return editor_ && editor_->band == i && editor_->field == field;
    };

    text.Draw(ctx, TypeText(band.type), Cell(row, kTypeColumn), ink,
              theme::kBody);
    if (!editing(Field::Frequency))
      text.Draw(ctx, FrequencyText(band.frequencyHz), Cell(row, kFreqColumn),
                ink, theme::kBodyRight);
    if (HasGain(band.type) && !editing(Field::Gain))
      text.Draw(ctx, std::format(L"{:+.1f}", band.gainDb),
                Cell(row, kGainColumn), ink, theme::kBodyRight);
    if (!editing(Field::Q))
      text.Draw(ctx, std::format(L"{:.2f}", band.q), Cell(row, kQColumn), ink,
                theme::kBodyRight);
    if (!band.enabled)
      text.Draw(ctx, L"Off", Cell(row, kStateColumn), secondary,
                theme::kCaptionRight);
  }

  if (editor_)
    DrawEditor(ctx, text, AbsoluteRect(rows_[editor_->band]));
}

std::optional<MainView::Field> MainView::FieldAt(size_t row, float x) const {
  D2D1_RECT_F rect = AbsoluteRect(rows_[row]);
  for (int f = 0; f < 3; ++f) {
    D2D1_RECT_F field = FieldRect(rect, kFieldColumns[f]);
    if (x >= field.left && x < field.right)
      return static_cast<Field>(f);
  }
  return std::nullopt;
}

void MainView::BeginEdit(size_t band, Field field) {
  const Band &b = profile_.bands[band];
  if (field == Field::Gain && !HasGain(b.type))
    field = Field::Q;
  double value = field == Field::Frequency ? b.frequencyHz
                 : field == Field::Gain    ? b.gainDb
                                           : b.q;
  editor_ = Editor{band, field, std::format(L"{}", value)};
  selected_ = band;
}

bool MainView::CommitEdit() {
  if (!editor_)
    return true;
  Band &band = profile_.bands[editor_->band];
  std::string text = Narrow(editor_->text);

  switch (editor_->field) {
  case Field::Frequency: {
    auto hz = ParseFrequency(text);
    if (!hz || *hz < kCurveMinHz || *hz > kCurveMaxHz) {
      editor_->error = L"Enter a frequency from 20 Hz to 20 kHz";
      return false;
    }
    Checkpoint();
    band.frequencyHz = *hz;
    break;
  }
  case Field::Gain: {
    auto db = ParseGain(text);
    if (!db || *db < kMinGainDb || *db > kMaxGainDb) {
      editor_->error = L"Enter a gain from -20 to +20 dB";
      return false;
    }
    Checkpoint();
    band.gainDb = *db;
    break;
  }
  case Field::Q: {
    auto q = ParseQ(text);
    if (!q || *q < kMinQ || *q > kMaxQ) {
      editor_->error = L"Enter a Q from 0.1 to 20";
      return false;
    }
    Checkpoint();
    band.q = *q;
    break;
  }
  }
  Changed(editor_->band);
  return true;
}

bool MainView::OnEditorKey(WPARAM key, bool shift) {
  switch (key) {
  case VK_RETURN:
    if (CommitEdit())
      editor_.reset();
    return true;
  case VK_ESCAPE:
    editor_.reset();
    return true;
  case VK_BACK:
    if (editor_->replaceAll)
      editor_->text.clear();
    else if (!editor_->text.empty())
      editor_->text.pop_back();
    editor_->replaceAll = false;
    editor_->error.clear();
    return true;
  case VK_TAB: {
    if (!CommitEdit())
      return true;
    size_t band = editor_->band;
    int field = static_cast<int>(editor_->field);
    size_t count = profile_.bands.size();
    do {
      field += shift ? -1 : 1;
      if (field > 2) {
        field = 0;
        band = (band + 1) % count;
      } else if (field < 0) {
        field = 2;
        band = (band + count - 1) % count;
      }
    } while (static_cast<Field>(field) == Field::Gain &&
             !HasGain(profile_.bands[band].type));
    BeginEdit(band, static_cast<Field>(field));
    return true;
  }
  default:
    return true;
  }
}

bool MainView::OnChar(wchar_t c) {
  if (!editor_ || !IsFieldChar(c))
    return false;
  if (editor_->replaceAll) {
    editor_->text.clear();
    editor_->replaceAll = false;
  }
  if (editor_->text.size() < kMaxFieldLength)
    editor_->text += c;
  editor_->error.clear();
  return true;
}

bool MainView::OnDoubleClick(float x, float y) {
  drag_.reset();
  bool inCurve = Contains(AbsoluteRect(curve_), x, y);
  std::optional<size_t> hit = HitTest(x, y);
  if (!hit) {
    CurvePlot plot = CurvePlot::For(AbsoluteRect(curve_));
    if (!inCurve || !plot.Valid() || !Contains(plot.area, x, y))
      return false;
    AddBand(std::clamp(plot.HzAt(x), kCurveMinHz, kCurveMaxHz));
    return true;
  }
  if (inCurve) {
    BeginEdit(*hit, Field::Frequency);
    return true;
  }
  D2D1_RECT_F type = Cell(AbsoluteRect(rows_[*hit]), kTypeColumn);
  if (x >= type.left && x < type.right) {
    CycleType(*hit);
    return true;
  }
  std::optional<Field> field = FieldAt(*hit, x);
  if (!field)
    return false;
  BeginEdit(*hit, *field);
  return true;
}

void MainView::DrawEditor(ID2D1DeviceContext *ctx, Text &text,
                          const D2D1_RECT_F &row) {
  D2D1_RECT_F field =
      FieldRect(row, kFieldColumns[static_cast<int>(editor_->field)]);
  bool invalid = !editor_->error.empty();

  ctx->FillRectangle(field, brushes_.Get(ctx, palette_.background));
  ctx->FillRoundedRectangle(D2D1::RoundedRect(field, 4.0f, 4.0f),
                            brushes_.Get(ctx, {palette_.label.rgb, 0.08f}));
  ctx->DrawRoundedRectangle(
      D2D1::RoundedRect(field, 4.0f, 4.0f),
      brushes_.Get(ctx, invalid ? palette_.error : palette_.accent), 1.0f);

  D2D1_RECT_F inner = D2D1::RectF(field.left + kFieldPadding, field.top,
                                  field.right - kFieldPadding - 2.0f,
                                  field.bottom);
  if (editor_->replaceAll && !editor_->text.empty())
    ctx->FillRectangle(D2D1::RectF(inner.left, inner.top + 3.0f,
                                   inner.right + 2.0f, inner.bottom - 3.0f),
                       brushes_.Get(ctx, {palette_.accent.rgb, 0.35f}));
  text.Draw(ctx, editor_->text, inner, brushes_.Get(ctx, palette_.label),
            theme::kBodyRight);
  if (!editor_->replaceAll)
    ctx->DrawLine(D2D1::Point2F(inner.right + 1.0f, inner.top + 4.0f),
                  D2D1::Point2F(inner.right + 1.0f, inner.bottom - 4.0f),
                  brushes_.Get(ctx, palette_.label), 1.0f);

  if (invalid) {
    D2D1_RECT_F message = D2D1::RectF(row.left - kRowInset, row.bottom,
                                      row.right + kRowInset,
                                      row.bottom + kRowHeight * 0.75f);
    ctx->FillRectangle(message, brushes_.Get(ctx, palette_.background));
    message.left += kRowInset;
    text.Draw(ctx, editor_->error, message,
              brushes_.Get(ctx, palette_.error), theme::kCaption);
  }
}

}
