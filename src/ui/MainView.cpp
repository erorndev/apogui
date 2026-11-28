#include "ui/MainView.h"

#include "core/Presets.h"
#include "core/ValueParse.h"
#include "ui/Channels.h"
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
constexpr float kChartHeaderHeight = 32.0f;
constexpr float kPreampControlsWidth = 280.0f;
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
constexpr float kButtonPadding = 8.0f;
constexpr float kChevronWidth = 16.0f;
constexpr float kToolbarHeight = 32.0f;
constexpr float kFooterHeight = 16.0f;
constexpr float kCheckboxSize = 14.0f;
constexpr float kSwitchWidth = 32.0f;
constexpr float kSwitchHeight = 16.0f;
constexpr float kNameFieldWidth = 220.0f;
constexpr size_t kMaxNameLength = 64;
constexpr double kMinPreampDb = -30.0;
constexpr double kMaxPreampDb = 20.0;
constexpr double kMaxDelayMs = 1000.0;
constexpr double kExpandFactor = 1.25;
constexpr double kShiftOctaves = 1.0 / 3.0;
constexpr float kSpectrumFloorDb = -90.0f;
constexpr float kSpectrumDecayDb = 1.5f;
constexpr double kClipWarningDb = 0.5;
constexpr wchar_t kChevronGlyph[] = L"";
constexpr wchar_t kCheckGlyph[] = L"";
constexpr wchar_t kMoreGlyph[] = L"";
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
  return (c >= L'0' && c <= L'9') ||
         wcschr(L".,+-kKhHzZdDbBmMsS ", c) != nullptr;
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

std::wstring FromUtf8(const std::string &s) {
  int size = MultiByteToWideChar(CP_UTF8, 0, s.data(),
                                 static_cast<int>(s.size()), nullptr, 0);
  std::wstring out(size, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()),
                      out.data(), size);
  return out;
}

std::string ToUtf8(const std::wstring &s) {
  int size = WideCharToMultiByte(CP_UTF8, 0, s.data(),
                                 static_cast<int>(s.size()), nullptr, 0,
                                 nullptr, nullptr);
  std::string out(size, '\0');
  WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()),
                      out.data(), size, nullptr, nullptr);
  return out;
}

std::wstring DeviceText(const std::string &device) {
  std::string name = device;
  size_t guid = name.rfind(" {");
  if (guid != std::string::npos)
    name.resize(guid);
  if (name.empty())
    return L"Other devices";
  return FromUtf8(name);
}

bool IsNumericField(int field) { return field <= 3; }

std::wstring TypeText(Band::Type type) {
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

std::wstring HzText(double hz) {
  return hz >= 1000.0 ? std::format(L"{:.3g} kHz", hz / 1000.0)
                      : std::format(L"{:.0f} Hz", hz);
}

std::wstring DescribeBand(size_t index, const Band &band) {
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
    return prefix + verb + std::format(L" around {} by {:.1f} dB. ",
                                       HzText(band.frequencyHz), amount) +
           (band.q >= 2.0 ? L"Narrow." : band.q <= 0.7 ? L"Wide." : L"");
  case Band::Type::LowShelf:
    return prefix + verb +
           std::format(L" everything below {} by {:.1f} dB.",
                       HzText(band.frequencyHz), amount);
  case Band::Type::HighShelf:
    return prefix + verb +
           std::format(L" everything above {} by {:.1f} dB.",
                       HzText(band.frequencyHz), amount);
  case Band::Type::LowPass:
    return prefix + L"removes sound above " + HzText(band.frequencyHz) + L".";
  case Band::Type::HighPass:
    return prefix + L"removes sound below " + HzText(band.frequencyHz) + L".";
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
  YGNodeStyleSetFlexDirection(root, YGFlexDirectionColumn);
  YGNodeStyleSetGap(root, YGGutterAll, theme::kSpaceSm);

  toolbar_ = AddChild(root);
  YGNodeStyleSetHeight(toolbar_, kToolbarHeight);

  body_ = AddChild(root);
  YGNodeStyleSetFlexGrow(body_, 1.0f);
  YGNodeStyleSetGap(body_, YGGutterAll, theme::kSpaceXl * 2.0f);

  footer_ = AddChild(root);
  YGNodeStyleSetHeight(footer_, kFooterHeight);

  chartColumn_ = AddChild(body_);
  YGNodeStyleSetFlexGrow(chartColumn_, 1.0f);
  YGNodeStyleSetFlexDirection(chartColumn_, YGFlexDirectionColumn);

  chartHeader_ = AddChild(chartColumn_);
  YGNodeStyleSetHeight(chartHeader_, kChartHeaderHeight);

  curve_ = AddChild(chartColumn_);
  YGNodeStyleSetFlexGrow(curve_, 1.0f);
  YGNodeStyleSetMinHeight(curve_, kMinCurveHeight);

  panel_ = AddChild(body_);
  YGNodeStyleSetFlexDirection(panel_, YGFlexDirectionColumn);

  panelTitle_ = AddChild(panel_);
  YGNodeStyleSetHeight(panelTitle_, kSectionHeaderHeight);

  tableHeader_ = AddChild(panel_);
  YGNodeStyleSetHeight(tableHeader_, kTableHeaderHeight);
  YGNodeStyleSetWidth(tableHeader_, kPanelWidth);

  RebuildRows();
  UpdateCurve();
}

void MainView::RebuildRows() {
  for (YGNodeRef row : rows_) {
    YGNodeRemoveChild(panel_, row);
    YGNodeFree(row);
  }
  rows_.clear();
  for (size_t i = 0; i < Bands().size(); ++i) {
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
  Bands().push_back(
      Band{Band::Type::Peaking, frequencyHz, 0.0, kDefaultQ, true});
  RebuildRows();
  selected_ = Bands().size() - 1;
  Changed(*selected_);
}

void MainView::RemoveSelected() {
  if (!selected_)
    return;
  Checkpoint();
  Bands().erase(Bands().begin() +
                       static_cast<std::ptrdiff_t>(*selected_));
  RebuildRows();
  if (Bands().empty())
    selected_.reset();
  else
    selected_ = std::min(*selected_, Bands().size() - 1);
  hovered_.reset();
  Refresh();
}

void MainView::CycleType(size_t band) {
  Checkpoint();
  Band &b = Bands()[band];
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
  RoundBand(Bands()[band]);
  Refresh();
}

void MainView::Refresh() {
  if (selected_ && *selected_ >= Bands().size())
    selected_.reset();
  if (hovered_ && *hovered_ >= Bands().size())
    hovered_.reset();
  if (profile_.preventClipping)
    profile_.preampDb = ClipSafePreampDb(profile_);
  UpdateCurve();
  edited_ = true;
}

void MainView::UpdateCurve() {
  config_ = ResponseConfig(profile_, channel_);
  reference_.reset();
  if (!channel_.empty())
    reference_ = ResponseConfig(profile_, "");
  peakDb_ = PeakResponseDb(config_);
  double fit = FitRangeDb(config_, reference_ ? &*reference_ : nullptr);
  rangeDb_ = drag_ ? std::max(rangeDb_, fit) : fit;
}

std::vector<Band> &MainView::Bands() {
  if (channel_.empty())
    return profile_.bands;
  if (ChannelEq *eq = FindChannel(profile_, channel_))
    return eq->bands;
  profile_.channels.push_back(ChannelEq{channel_, {}});
  return profile_.channels.back().bands;
}

ChannelEq *MainView::Section() {
  if (channel_.empty())
    return nullptr;
  Bands();
  return FindChannel(profile_, channel_);
}

float MainView::DrawCheckbox(ID2D1DeviceContext *ctx, Text &text,
                             Button button, float x, float centerY,
                             std::wstring_view label, bool checked) {
  float width = kCheckboxSize + theme::kSpaceSm +
                text.Measure(label, theme::kCaption) + kButtonPadding * 2.0f;
  D2D1_RECT_F rect = D2D1::RectF(x, centerY - kButtonHeight * 0.5f, x + width,
                                 centerY + kButtonHeight * 0.5f);
  buttons_.emplace_back(button, rect);
  if (hoveredButton_ == button)
    ctx->FillRoundedRectangle(D2D1::RoundedRect(rect, 4.0f, 4.0f),
                              brushes_.Get(ctx, {palette_.label.rgb, 0.08f}));
  D2D1_RECT_F box = D2D1::RectF(
      rect.left + kButtonPadding, centerY - kCheckboxSize * 0.5f,
      rect.left + kButtonPadding + kCheckboxSize, centerY + kCheckboxSize * 0.5f);
  if (checked) {
    ctx->FillRoundedRectangle(D2D1::RoundedRect(box, 3.0f, 3.0f),
                              brushes_.Get(ctx, palette_.accent));
    text.Draw(ctx, kCheckGlyph, box, brushes_.Get(ctx, palette_.onAccent),
              theme::kCaptionGlyph);
  } else {
    D2D1_RECT_F outline = D2D1::RectF(box.left + 0.5f, box.top + 0.5f,
                                      box.right - 0.5f, box.bottom - 0.5f);
    ctx->DrawRoundedRectangle(D2D1::RoundedRect(outline, 3.0f, 3.0f),
                              brushes_.Get(ctx, palette_.secondaryLabel), 1.0f);
  }
  text.Draw(ctx, label,
            D2D1::RectF(box.right + theme::kSpaceSm, rect.top,
                        rect.right - kButtonPadding, rect.bottom),
            brushes_.Get(ctx, palette_.label), theme::kCaption);
  return rect.right;
}

void MainView::DrawSectionControls(ID2D1DeviceContext *ctx, Text &text,
                                   const D2D1_RECT_F &row) {
  const ChannelEq *eq = FindChannel(profile_, channel_);
  float centerY = (row.top + row.bottom) * 0.5f;
  float x = row.left - kButtonPadding;

  float labelWidth = text.Measure(L"Delay", theme::kCaption);
  text.Draw(ctx, L"Delay", D2D1::RectF(x + kButtonPadding, row.top,
                                       x + kButtonPadding + labelWidth + 2.0f,
                                       row.bottom),
            brushes_.Get(ctx, palette_.secondaryLabel), theme::kCaption);
  x += kButtonPadding + labelWidth + 2.0f;
  std::wstring value = std::format(L"{:.1f} ms", eq ? eq->delayMs : 0.0);
  float valueWidth =
      std::max(text.Measure(value, theme::kBody), 52.0f) + kButtonPadding * 2.0f;
  D2D1_RECT_F field = D2D1::RectF(x, centerY - kButtonHeight * 0.5f,
                                  x + valueWidth, centerY + kButtonHeight * 0.5f);
  buttons_.emplace_back(Button::Delay, field);
  if (!(editor_ && editor_->field == Field::Delay)) {
    if (hoveredButton_ == Button::Delay)
      ctx->FillRoundedRectangle(D2D1::RoundedRect(field, 4.0f, 4.0f),
                                brushes_.Get(ctx, {palette_.label.rgb, 0.08f}));
    text.Draw(ctx, value, field, brushes_.Get(ctx, palette_.label),
              theme::kCaptionCenter);
  }
  x = field.right + theme::kSpaceSm;
  x = DrawCheckbox(ctx, text, Button::Mute, x, centerY, L"Mute",
                   eq && eq->mute);
  DrawCheckbox(ctx, text, Button::Invert, x, centerY, L"Invert",
               eq && eq->invert);
}

const std::vector<Band> &MainView::Bands() const {
  static const std::vector<Band> kEmpty;
  if (channel_.empty())
    return profile_.bands;
  const ChannelEq *eq = FindChannel(profile_, channel_);
  return eq ? eq->bands : kEmpty;
}

void MainView::BeginHotkeyCapture(std::wstring target) {
  editor_.reset();
  capture_ = std::move(target);
}

bool MainView::OnHotkeyKey(UINT key, uint32_t modifiers) {
  if (!capture_)
    return false;
  switch (key) {
  case VK_SHIFT:
  case VK_CONTROL:
  case VK_MENU:
  case VK_LWIN:
  case VK_RWIN:
    return false;
  case VK_ESCAPE:
    capture_.reset();
    return true;
  case VK_BACK:
  case VK_DELETE:
    if (modifiers == 0) {
      action_ = ViewAction{ViewAction::Kind::HotkeyClear};
      capture_.reset();
      return true;
    }
    break;
  default:
    break;
  }
  bool function = key >= VK_F1 && key <= VK_F24;
  if (modifiers == 0 && !function)
    return true;
  action_ = ViewAction{ViewAction::Kind::HotkeySet, {}, {}, modifiers,
                       static_cast<uint32_t>(key)};
  capture_.reset();
  return true;
}

void MainView::SetEnabled(bool enabled) {
  if (profile_.enabled == enabled)
    return;
  profile_.enabled = enabled;
  Refresh();
}

void MainView::SetCrossfeed(int level) {
  if (profile_.crossfeed == level)
    return;
  Checkpoint();
  profile_.crossfeed = level;
  Refresh();
}

void MainView::SetPlugins(std::vector<VstPlugin> plugins) {
  if (profile_.plugins == plugins)
    return;
  Checkpoint();
  profile_.plugins = std::move(plugins);
  Refresh();
}

void MainView::ReplaceEqualizer(Profile next) {
  Checkpoint();
  next.device = profile_.device;
  next.crossfeed = profile_.crossfeed;
  next.plugins = profile_.plugins;
  profile_ = std::move(next);
  editor_.reset();
  drag_.reset();
  selected_.reset();
  hovered_.reset();
  RebuildRows();
  Refresh();
}

void MainView::SetPresetNames(std::vector<std::wstring> names) {
  presetNames_ = std::move(names);
}

std::wstring MainView::PresetName() const {
  return FromUtf8(profile_.preset);
}

void MainView::SetPresetName(const std::wstring &name) {
  profile_.preset = ToUtf8(name);
  Refresh();
}

void MainView::LoadPreset(Profile preset, const std::wstring &name) {
  preset.preset = ToUtf8(name);
  ReplaceEqualizer(std::move(preset));
}

void MainView::ImportProfile(Profile imported) {
  imported.preset.clear();
  ReplaceEqualizer(std::move(imported));
}

void MainView::SwitchProfile(Profile next) {
  profile_ = std::move(next);
  undo_.clear();
  redo_.clear();
  channel_.clear();
  editor_.reset();
  drag_.reset();
  selected_.reset();
  hovered_.reset();
  RebuildRows();
  Refresh();
}

bool MainView::SetComparing(bool comparing) {
  if (comparing_ == comparing)
    return false;
  comparing_ = comparing;
  return true;
}

bool MainView::SetSpectrum(const std::vector<float> &bands) {
  if (bands.empty()) {
    bool had = !spectrum_.empty();
    spectrum_.clear();
    return had;
  }
  if (spectrum_.size() != bands.size())
    spectrum_.assign(bands.size(), kSpectrumFloorDb);
  bool visible = false;
  for (size_t i = 0; i < bands.size(); ++i) {
    spectrum_[i] = std::max(bands[i], spectrum_[i] - kSpectrumDecayDb);
    visible = visible || spectrum_[i] > kSpectrumFloorDb;
  }
  bool redraw = visible || spectrumVisible_;
  spectrumVisible_ = visible;
  return redraw;
}

void MainView::AdjustTone(Tone tone, double deltaDb) {
  Checkpoint();
  apo::AdjustTone(Bands(), tone, deltaDb);
  selected_.reset();
  hovered_.reset();
  RebuildRows();
  Refresh();
}

void MainView::ApplyBulk(BulkOp op) {
  std::vector<Band> &bands = Bands();
  if (op == BulkOp::GraphicEq) {
    Checkpoint();
    bands.clear();
    for (double hz : {31.0, 63.0, 125.0, 250.0, 500.0, 1000.0, 2000.0,
                      4000.0, 8000.0, 16000.0})
      bands.push_back(Band{Band::Type::Peaking, hz, 0.0, 1.41, true});
    selected_.reset();
    hovered_.reset();
    RebuildRows();
    Refresh();
    return;
  }
  if (bands.empty())
    return;
  Checkpoint();
  if (op == BulkOp::Clear) {
    bands.clear();
    selected_.reset();
    hovered_.reset();
    RebuildRows();
    Refresh();
    return;
  }
  for (Band &band : bands) {
    switch (op) {
    case BulkOp::Flatten:
      band.gainDb = 0.0;
      break;
    case BulkOp::Expand:
      band.gainDb *= kExpandFactor;
      break;
    case BulkOp::Compress:
      band.gainDb /= kExpandFactor;
      break;
    case BulkOp::ShiftUp:
      band.frequencyHz = ShiftOctaves(band.frequencyHz, kShiftOctaves);
      break;
    case BulkOp::ShiftDown:
      band.frequencyHz = ShiftOctaves(band.frequencyHz, -kShiftOctaves);
      break;
    case BulkOp::Clear:
    case BulkOp::GraphicEq:
      break;
    }
    band.gainDb = std::clamp(band.gainDb, kMinGainDb, kMaxGainDb);
    RoundBand(band);
  }
  Refresh();
}

void MainView::SetChannel(const std::string &channel) {
  if (channel == channel_)
    return;
  channel_ = channel;
  editor_.reset();
  drag_.reset();
  selected_.reset();
  hovered_.reset();
  RebuildRows();
  UpdateCurve();
}

void MainView::BeginNameEdit(bool rename) {
  editor_.reset();
  BeginEdit(0, Field::Name);
  editor_->rename = rename;
  editor_->text = rename ? PresetName() : L"";
  editor_->replaceAll = rename;
}

bool MainView::SetStatus(Status status, std::wstring text) {
  if (status == status_ && text == statusText_)
    return false;
  status_ = status;
  statusText_ = std::move(text);
  return true;
}

bool MainView::SetConfigWarning(bool warning) {
  if (configWarning_ == warning)
    return false;
  configWarning_ = warning;
  return true;
}

std::optional<ViewAction> MainView::TakeAction() {
  std::optional<ViewAction> action = std::move(action_);
  action_.reset();
  return action;
}

void MainView::Arrange(float width, float height) {
  YGNodeRef root = root_.get();
  stacked_ = width < kStackBelowWidth;
  YGNodeStyleSetFlexDirection(body_, stacked_ ? YGFlexDirectionColumn
                                              : YGFlexDirectionRow);
  if (stacked_)
    YGNodeStyleSetWidthAuto(panel_);
  else
    YGNodeStyleSetWidth(panel_, kPanelWidth);
  YGNodeStyleSetHeight(panelTitle_, channel_.empty() ? kChartHeaderHeight
                                                     : kSectionHeaderHeight);

  YGNodeStyleSetWidth(root, width);
  YGNodeStyleSetHeight(root, height);
  YGNodeCalculateLayout(root, width, height, YGDirectionLTR);
}

std::optional<size_t> MainView::HitTest(float x, float y) const {
  CurvePlot plot = CurvePlot::For(AbsoluteRect(curve_), rangeDb_);
  if (plot.Valid()) {
    for (size_t i = Bands().size(); i-- > 0;) {
      const Band &band = Bands()[i];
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
    Band &band = Bands()[drag_->band];
    CurvePlot plot = CurvePlot::For(AbsoluteRect(curve_), rangeDb_);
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
    if (Contains(EditorRect(), x, y)) {
      editor_->replaceAll = false;
      return true;
    }
    if (editor_->field != Field::Name)
      CommitEdit();
    editor_.reset();
  }

  if (std::optional<Button> button = ButtonAt(x, y))
    return PressButton(*button);

  std::optional<size_t> hit = HitTest(x, y);
  selected_ = hit;
  if (!hit)
    return true;

  CurvePlot plot = CurvePlot::For(AbsoluteRect(curve_), rangeDb_);
  if (plot.Valid() && Contains(AbsoluteRect(curve_), x, y)) {
    const Band &band = Bands()[*hit];
    Checkpoint();
    drag_ = Drag{*hit, x, y, band.frequencyHz, band.gainDb};
  }
  return true;
}

std::optional<MainView::Button> MainView::ButtonAt(float x, float y) const {
  for (const auto &[button, rect] : buttons_) {
    if (Contains(rect, x, y))
      return button;
  }
  return std::nullopt;
}

std::optional<D2D1_RECT_F> MainView::ButtonRect(Button button) const {
  for (const auto &[b, rect] : buttons_) {
    if (b == button)
      return rect;
  }
  return std::nullopt;
}

bool MainView::PressButton(Button button) {
  D2D1_RECT_F anchor = ButtonRect(button).value_or(D2D1_RECT_F{});
  switch (button) {
  case Button::Add:
    AddBand(kDefaultFrequencyHz);
    break;
  case Button::Remove:
    RemoveSelected();
    break;
  case Button::Preset:
    action_ = ViewAction{ViewAction::Kind::PresetMenu, anchor};
    break;
  case Button::Device:
    action_ = ViewAction{ViewAction::Kind::DeviceMenu, anchor};
    break;
  case Button::Channel:
    action_ = ViewAction{ViewAction::Kind::ChannelMenu, anchor};
    break;
  case Button::Preamp:
    BeginEdit(0, Field::Preamp);
    break;
  case Button::Power:
    SetEnabled(!profile_.enabled);
    break;
  case Button::More:
    action_ = ViewAction{ViewAction::Kind::MoreMenu, anchor};
    break;
  case Button::Delay:
    BeginEdit(0, Field::Delay);
    break;
  case Button::BandMenu:
    action_ = ViewAction{ViewAction::Kind::BandMenu, anchor};
    break;
  case Button::Mute:
  case Button::Invert: {
    Checkpoint();
    ChannelEq *eq = Section();
    if (!eq)
      break;
    bool &flag = button == Button::Mute ? eq->mute : eq->invert;
    flag = !flag;
    Refresh();
    break;
  }
  case Button::FixConfig:
    action_ = ViewAction{ViewAction::Kind::FixConfig, anchor};
    break;
  case Button::Clipping:
    Checkpoint();
    profile_.preventClipping = !profile_.preventClipping;
    Refresh();
    break;
  }
  hoveredButton_.reset();
  return true;
}

void MainView::DrawButton(ID2D1DeviceContext *ctx, Text &text, Button button,
                          const D2D1_RECT_F &rect, std::wstring_view label,
                          Color ink, bool chevron) {
  buttons_.emplace_back(button, rect);
  if (hoveredButton_ == button)
    ctx->FillRoundedRectangle(D2D1::RoundedRect(rect, 4.0f, 4.0f),
                              brushes_.Get(ctx, {palette_.label.rgb, 0.08f}));
  D2D1_RECT_F inner = rect;
  inner.left += kButtonPadding;
  inner.right -= kButtonPadding;
  if (chevron) {
    D2D1_RECT_F glyph = inner;
    glyph.left = inner.right - kChevronWidth;
    inner.right = glyph.left;
    text.Draw(ctx, kChevronGlyph, glyph,
              brushes_.Get(ctx, palette_.secondaryLabel), theme::kCaptionGlyph);
  }
  text.Draw(ctx, label, inner, brushes_.Get(ctx, ink),
            chevron ? theme::kBody : theme::kCaptionCenter);
}

float MainView::DrawMenuButton(ID2D1DeviceContext *ctx, Text &text,
                               Button button, float x, float right,
                               float centerY, std::wstring_view label,
                               Color ink, float minX) {
  float chrome = kChevronWidth + kButtonPadding * 2.0f + 2.0f;
  std::wstring shown(label);
  if (right > 0.0f && minX > 0.0f) {
    float available = right - minX - chrome;
    if (available < text.Measure(L"W…", theme::kBody))
      return right;
    std::wstring base(label);
    while (base.size() > 1 && text.Measure(shown, theme::kBody) > available) {
      base.pop_back();
      while (base.size() > 1 && base.back() == L' ')
        base.pop_back();
      shown = base + L"…";
    }
  }
  float width = text.Measure(shown, theme::kBody) + chrome;
  if (right > 0.0f)
    x = right - width;
  D2D1_RECT_F rect = D2D1::RectF(x, centerY - kButtonHeight * 0.5f, x + width,
                                 centerY + kButtonHeight * 0.5f);
  DrawButton(ctx, text, button, rect, shown, ink, true);
  return x;
}

void MainView::DrawToolbar(ID2D1DeviceContext *ctx, Text &text) {
  D2D1_RECT_F bar = AbsoluteRect(toolbar_);
  float centerY = (bar.top + bar.bottom) * 0.5f;
  std::wstring preset = PresetName();
  bool editingName = editor_ && editor_->field == Field::Name;
  float after = 0.0f;
  if (editingName) {
    after = EditorRect().right;
  } else {
    DrawMenuButton(ctx, text, Button::Preset, bar.left - kButtonPadding, 0.0f,
                   centerY, preset.empty() ? L"No preset" : preset,
                   preset.empty() ? palette_.secondaryLabel : palette_.label);
    after = ButtonRect(Button::Preset)->right;
  }

  std::wstring_view state = profile_.enabled ? L"On" : L"Off";
  float powerWidth = kSwitchWidth + theme::kSpaceSm +
                     text.Measure(L"Off", theme::kCaption) +
                     kButtonPadding * 2.0f;
  D2D1_RECT_F power = D2D1::RectF(after + theme::kSpaceSm,
                                  centerY - kButtonHeight * 0.5f,
                                  after + theme::kSpaceSm + powerWidth,
                                  centerY + kButtonHeight * 0.5f);
  buttons_.emplace_back(Button::Power, power);
  if (hoveredButton_ == Button::Power)
    ctx->FillRoundedRectangle(D2D1::RoundedRect(power, 4.0f, 4.0f),
                              brushes_.Get(ctx, {palette_.label.rgb, 0.08f}));
  D2D1_RECT_F track = D2D1::RectF(
      power.left + kButtonPadding, centerY - kSwitchHeight * 0.5f,
      power.left + kButtonPadding + kSwitchWidth, centerY + kSwitchHeight * 0.5f);
  float radius = kSwitchHeight * 0.5f;
  float knob = radius - 3.0f;
  if (profile_.enabled) {
    ctx->FillRoundedRectangle(D2D1::RoundedRect(track, radius, radius),
                              brushes_.Get(ctx, palette_.accent));
    ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(track.right - radius, centerY),
                                   knob, knob),
                     brushes_.Get(ctx, palette_.onAccent));
  } else {
    D2D1_RECT_F outline = D2D1::RectF(track.left + 0.5f, track.top + 0.5f,
                                      track.right - 0.5f, track.bottom - 0.5f);
    ctx->DrawRoundedRectangle(D2D1::RoundedRect(outline, radius, radius),
                              brushes_.Get(ctx, palette_.secondaryLabel), 1.0f);
    ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(track.left + radius, centerY),
                                   knob, knob),
                     brushes_.Get(ctx, palette_.secondaryLabel));
  }
  text.Draw(ctx, state,
            D2D1::RectF(track.right + theme::kSpaceSm, power.top, power.right,
                        power.bottom),
            brushes_.Get(ctx, palette_.label), theme::kCaption);

  float right = bar.right + kButtonPadding;
  D2D1_RECT_F more =
      D2D1::RectF(right - kButtonHeight - 4.0f, centerY - kButtonHeight * 0.5f,
                  right, centerY + kButtonHeight * 0.5f);
  buttons_.emplace_back(Button::More, more);
  if (hoveredButton_ == Button::More)
    ctx->FillRoundedRectangle(D2D1::RoundedRect(more, 4.0f, 4.0f),
                              brushes_.Get(ctx, {palette_.label.rgb, 0.08f}));
  text.Draw(ctx, kMoreGlyph, more, brushes_.Get(ctx, palette_.label),
            theme::kGlyph);
  right = more.left - theme::kSpaceSm;

  if (capture_) {
    std::wstring prompt = L"Press a shortcut for " + *capture_ +
                          L". Backspace clears, Esc cancels.";
    text.Draw(ctx, prompt,
              D2D1::RectF(power.right + theme::kSpaceLg, power.top,
                          right - theme::kSpaceLg, power.bottom),
              brushes_.Get(ctx, palette_.accent), theme::kCaption);
  }

  float minX = power.right + theme::kSpaceSm;
  right = DrawMenuButton(ctx, text, Button::Channel, 0.0f, right, centerY,
                         ChannelText(channel_), palette_.label, minX);
  right = DrawMenuButton(ctx, text, Button::Device, 0.0f,
                         right - theme::kSpaceSm, centerY,
                         DeviceText(profile_.device), palette_.label, minX);

  if (!configWarning_)
    return;
  std::wstring_view fix = L"Use ApoGUI";
  float fixWidth =
      text.Measure(fix, theme::kCaption) + kButtonPadding * 2.0f + 2.0f;
  D2D1_RECT_F button = D2D1::RectF(
      right - theme::kSpaceLg - fixWidth, centerY - kButtonHeight * 0.5f,
      right - theme::kSpaceLg, centerY + kButtonHeight * 0.5f);
  DrawButton(ctx, text, Button::FixConfig, button, fix, palette_.accent,
             false);
  std::wstring_view warning = L"Equalizer APO isn't using these settings";
  float warningWidth = text.Measure(warning, theme::kCaption);
  text.Draw(ctx, warning,
            D2D1::RectF(button.left - warningWidth - 2.0f, button.top,
                        button.left, button.bottom),
            brushes_.Get(ctx, palette_.error), theme::kCaption);
}

void MainView::DrawPreampControls(ID2D1DeviceContext *ctx, Text &text,
                                  const D2D1_RECT_F &header) {
  D2D1_RECT_F row = header;
  float centerY = (row.top + row.bottom) * 0.5f;
  float right = header.right + kButtonPadding;

  std::wstring_view clipLabel = L"Prevent clipping";
  float clipWidth = kCheckboxSize + theme::kSpaceSm +
                    text.Measure(clipLabel, theme::kCaption) +
                    kButtonPadding * 2.0f;
  D2D1_RECT_F clip =
      D2D1::RectF(right - clipWidth, centerY - kButtonHeight * 0.5f, right,
                  centerY + kButtonHeight * 0.5f);
  buttons_.emplace_back(Button::Clipping, clip);
  if (hoveredButton_ == Button::Clipping)
    ctx->FillRoundedRectangle(D2D1::RoundedRect(clip, 4.0f, 4.0f),
                              brushes_.Get(ctx, {palette_.label.rgb, 0.08f}));
  D2D1_RECT_F box = D2D1::RectF(
      clip.left + kButtonPadding, centerY - kCheckboxSize * 0.5f,
      clip.left + kButtonPadding + kCheckboxSize, centerY + kCheckboxSize * 0.5f);
  if (profile_.preventClipping) {
    ctx->FillRoundedRectangle(D2D1::RoundedRect(box, 3.0f, 3.0f),
                              brushes_.Get(ctx, palette_.accent));
    text.Draw(ctx, kCheckGlyph, box, brushes_.Get(ctx, palette_.onAccent),
              theme::kCaptionGlyph);
  } else {
    D2D1_RECT_F outline = D2D1::RectF(box.left + 0.5f, box.top + 0.5f,
                                      box.right - 0.5f, box.bottom - 0.5f);
    ctx->DrawRoundedRectangle(D2D1::RoundedRect(outline, 3.0f, 3.0f),
                              brushes_.Get(ctx, palette_.secondaryLabel), 1.0f);
  }
  text.Draw(ctx, clipLabel,
            D2D1::RectF(box.right + theme::kSpaceSm, clip.top,
                        clip.right - kButtonPadding, clip.bottom),
            brushes_.Get(ctx, palette_.label), theme::kCaption);

  std::wstring value = std::format(L"{:+.1f} dB", profile_.preampDb);
  float valueWidth =
      text.Measure(value, theme::kBody) + kButtonPadding * 2.0f + 2.0f;
  D2D1_RECT_F field =
      D2D1::RectF(clip.left - theme::kSpaceSm - valueWidth, clip.top,
                  clip.left - theme::kSpaceSm, clip.bottom);
  bool locked = profile_.preventClipping;
  bool editing = editor_ && editor_->field == Field::Preamp;
  if (!locked)
    buttons_.emplace_back(Button::Preamp, field);
  if (!editing) {
    if (!locked && hoveredButton_ == Button::Preamp)
      ctx->FillRoundedRectangle(D2D1::RoundedRect(field, 4.0f, 4.0f),
                                brushes_.Get(ctx, {palette_.label.rgb, 0.08f}));
    text.Draw(ctx, value, field,
              brushes_.Get(ctx, locked ? palette_.secondaryLabel
                                       : palette_.label),
              theme::kCaptionCenter);
  }
  float labelWidth = text.Measure(L"Preamp", theme::kCaption);
  text.Draw(ctx, L"Preamp",
            D2D1::RectF(field.left - labelWidth - 2.0f, field.top, field.left,
                        field.bottom),
            brushes_.Get(ctx, palette_.secondaryLabel), theme::kCaption);
}

bool MainView::OnMouseUp() {
  if (!drag_)
    return false;
  if (!drag_->moved && !undo_.empty())
    undo_.pop_back();
  drag_.reset();
  UpdateCurve();
  return true;
}

bool MainView::OnWheel(float x, float y, float notches) {
  std::optional<size_t> target = HitTest(x, y);
  if (!target)
    target = selected_;
  if (!target)
    return false;
  Checkpoint();
  Band &band = Bands()[*target];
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

  size_t count = Bands().size();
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
  Band &band = Bands()[*selected_];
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
  buttons_.clear();
  DrawToolbar(ctx, text);
  DrawChartHeader(ctx, text);
  Palette curvePalette = palette_;
  if (!profile_.enabled || comparing_)
    curvePalette.accent = palette_.secondaryLabel;
  DrawResponseCurve(ctx, text, brushes_, curvePalette, config_,
                    AbsoluteRect(curve_),
                    CurveState{selected_, hovered_, &Bands(),
                               reference_ ? &*reference_ : nullptr,
                               spectrum_.empty() ? nullptr : &spectrum_,
                               rangeDb_, showPhase_});
  DrawSeparator(ctx);
  DrawBandList(ctx, text);
  if (!statusText_.empty()) {
    Color ink = status_ == Status::Running ? palette_.success
                : status_ == Status::Off   ? palette_.secondaryLabel
                                           : palette_.error;
    text.Draw(ctx, statusText_, AbsoluteRect(footer_),
              brushes_.Get(ctx, ink), theme::kCaption);
  }
  if (editor_)
    DrawEditor(ctx, text);
}

void MainView::DrawChartHeader(ID2D1DeviceContext *ctx, Text &text) {
  D2D1_RECT_F header = AbsoluteRect(chartHeader_);
  std::wstring summary = message_;
  Color ink = palette_.secondaryLabel;
  std::optional<size_t> focus =
      drag_ ? std::optional(drag_->band) : hovered_ ? hovered_ : selected_;
  if (!summary.empty()) {
    ink = palette_.error;
  } else if (comparing_) {
  } else if (focus && *focus < Bands().size()) {
    summary = DescribeBand(*focus, Bands()[*focus]);
    ink = palette_.label;
  } else if (peakDb_ > kClipWarningDb && profile_.enabled) {
    summary = std::format(L"Peaks at {:+.1f} dB and may distort. Lower the "
                          L"preamp or turn on Prevent clipping.",
                          peakDb_);
    ink = palette_.error;
  }
  D2D1_RECT_F line = header;
  line.right = std::max(line.left, header.right - kPreampControlsWidth);
  text.Draw(ctx, summary, line, brushes_.Get(ctx, ink), theme::kCaption);
  DrawPreampControls(ctx, text, header);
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
  D2D1_RECT_F top = channel_.empty() ? title : TopHalf(title);
  text.Draw(ctx, L"Bands", top, label, theme::kTitle);
  float right = title.left + kPanelWidth + kRowInset;
  float centerY = (top.top + top.bottom) * 0.5f;
  D2D1_RECT_F tools =
      D2D1::RectF(right - kButtonHeight, centerY - kButtonHeight * 0.5f, right,
                  centerY + kButtonHeight * 0.5f);
  buttons_.emplace_back(Button::BandMenu, tools);
  if (hoveredButton_ == Button::BandMenu)
    ctx->FillRoundedRectangle(D2D1::RoundedRect(tools, 4.0f, 4.0f),
                              brushes_.Get(ctx, {palette_.label.rgb, 0.08f}));
  text.Draw(ctx, kMoreGlyph, tools, label, theme::kGlyph);
  right = tools.left - 2.0f;
  float addWidth = text.Measure(L"Add band", theme::kCaption) +
                   kButtonPadding * 2.0f + 2.0f;
  D2D1_RECT_F add = D2D1::RectF(right - addWidth, centerY - kButtonHeight * 0.5f,
                                right, centerY + kButtonHeight * 0.5f);
  DrawButton(ctx, text, Button::Add, add, L"Add band", palette_.accent, false);
  if (selected_) {
    float removeWidth = text.Measure(L"Remove", theme::kCaption) +
                        kButtonPadding * 2.0f + 2.0f;
    D2D1_RECT_F remove = add;
    remove.right = add.left - theme::kSpaceSm;
    remove.left = remove.right - removeWidth;
    DrawButton(ctx, text, Button::Remove, remove, L"Remove", palette_.label,
               false);
  }
  if (!channel_.empty())
    DrawSectionControls(ctx, text, BottomHalf(title));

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
    const Band &band = Bands()[i];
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
      ctx->FillEllipse(circle,
                       brushes_.Get(ctx, profile_.enabled
                                             ? palette_.accent
                                             : palette_.secondaryLabel));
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

D2D1_RECT_F MainView::EditorRect() const {
  switch (editor_->field) {
  case Field::Preamp:
    return ButtonRect(Button::Preamp).value_or(D2D1_RECT_F{});
  case Field::Delay:
    return ButtonRect(Button::Delay).value_or(D2D1_RECT_F{});
  case Field::Name: {
    D2D1_RECT_F bar = AbsoluteRect(toolbar_);
    float centerY = (bar.top + bar.bottom) * 0.5f;
    return D2D1::RectF(bar.left - kButtonPadding,
                       centerY - kButtonHeight * 0.5f,
                       bar.left - kButtonPadding + kNameFieldWidth,
                       centerY + kButtonHeight * 0.5f);
  }
  default:
    return FieldRect(AbsoluteRect(rows_[editor_->band]),
                     kFieldColumns[static_cast<int>(editor_->field)]);
  }
}

void MainView::BeginEdit(size_t band, Field field) {
  if (field == Field::Preamp) {
    editor_ = Editor{0, field, std::format(L"{}", profile_.preampDb)};
    return;
  }
  if (field == Field::Name) {
    editor_ = Editor{0, field, L""};
    return;
  }
  if (field == Field::Delay) {
    const ChannelEq *eq = FindChannel(profile_, channel_);
    editor_ = Editor{0, field, std::format(L"{}", eq ? eq->delayMs : 0.0)};
    return;
  }
  const Band &b = Bands()[band];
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
  std::string text = Narrow(editor_->text);

  switch (editor_->field) {
  case Field::Name: {
    std::wstring name = editor_->text;
    if (!IsValidPresetName(name)) {
      editor_->error = L"Use up to 64 characters, without \\ / : * ? \" < > |";
      return false;
    }
    bool sameAsCurrent = editor_->rename && _wcsicmp(name.c_str(),
                                                    PresetName().c_str()) == 0;
    for (const std::wstring &existing : presetNames_) {
      if (!sameAsCurrent && _wcsicmp(existing.c_str(), name.c_str()) == 0) {
        editor_->error = L"A preset with this name already exists";
        return false;
      }
    }
    action_ = ViewAction{editor_->rename ? ViewAction::Kind::Rename
                                         : ViewAction::Kind::SaveAs,
                         {}, name};
    return true;
  }
  case Field::Preamp: {
    auto db = ParseGain(text);
    if (!db || *db < kMinPreampDb || *db > kMaxPreampDb) {
      editor_->error = L"Enter a preamp from -30 to +20 dB";
      return false;
    }
    Checkpoint();
    profile_.preampDb = RoundTo(*db, 10.0);
    Refresh();
    return true;
  }
  case Field::Delay: {
    auto ms = ParseDelay(text);
    if (!ms || *ms > kMaxDelayMs) {
      editor_->error = L"Enter a delay from 0 to 1000 ms";
      return false;
    }
    Checkpoint();
    if (ChannelEq *eq = Section())
      eq->delayMs = RoundTo(*ms, 10.0);
    Refresh();
    return true;
  }
  default:
    break;
  }

  Band &band = Bands()[editor_->band];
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
  default: {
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
    if (!IsNumericField(static_cast<int>(editor_->field)) ||
        editor_->field == Field::Preamp) {
      editor_.reset();
      return true;
    }
    size_t band = editor_->band;
    int field = static_cast<int>(editor_->field);
    size_t count = Bands().size();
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
             !HasGain(Bands()[band].type));
    BeginEdit(band, static_cast<Field>(field));
    return true;
  }
  default:
    return true;
  }
}

bool MainView::OnChar(wchar_t c) {
  if (!editor_)
    return false;
  bool name = editor_->field == Field::Name;
  if (name ? c < 0x20 : !IsFieldChar(c))
    return false;
  if (editor_->replaceAll) {
    editor_->text.clear();
    editor_->replaceAll = false;
  }
  if (editor_->text.size() < (name ? kMaxNameLength : kMaxFieldLength))
    editor_->text += c;
  editor_->error.clear();
  return true;
}

bool MainView::OnDoubleClick(float x, float y) {
  drag_.reset();
  bool inCurve = Contains(AbsoluteRect(curve_), x, y);
  std::optional<size_t> hit = HitTest(x, y);
  if (!hit) {
    CurvePlot plot = CurvePlot::For(AbsoluteRect(curve_), rangeDb_);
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

void MainView::DrawEditor(ID2D1DeviceContext *ctx, Text &text) {
  D2D1_RECT_F field = EditorRect();
  bool invalid = !editor_->error.empty();
  bool name = editor_->field == Field::Name;

  ctx->FillRectangle(field, brushes_.Get(ctx, palette_.background));
  ctx->FillRoundedRectangle(D2D1::RoundedRect(field, 4.0f, 4.0f),
                            brushes_.Get(ctx, {palette_.label.rgb, 0.08f}));
  ctx->DrawRoundedRectangle(
      D2D1::RoundedRect(field, 4.0f, 4.0f),
      brushes_.Get(ctx, invalid ? palette_.error : palette_.accent), 1.0f);

  D2D1_RECT_F inner = D2D1::RectF(field.left + kFieldPadding + 2.0f, field.top,
                                  field.right - kFieldPadding - 2.0f,
                                  field.bottom);
  TextStyle style = name ? theme::kBody : theme::kBodyRight;
  float width = std::min(text.Measure(editor_->text, theme::kBody),
                         inner.right - inner.left);
  float textLeft = name ? inner.left : inner.right - width;
  float textRight = name ? inner.left + width : inner.right;
  if (editor_->replaceAll && !editor_->text.empty())
    ctx->FillRectangle(D2D1::RectF(textLeft - 1.0f, inner.top + 4.0f,
                                   textRight + 1.0f, inner.bottom - 4.0f),
                       brushes_.Get(ctx, {palette_.accent.rgb, 0.35f}));
  if (name && editor_->text.empty())
    text.Draw(ctx, editor_->rename ? L"New name" : L"Preset name", inner,
              brushes_.Get(ctx, palette_.secondaryLabel), style);
  text.Draw(ctx, editor_->text, inner, brushes_.Get(ctx, palette_.label),
            style);
  if (!editor_->replaceAll)
    ctx->DrawLine(D2D1::Point2F(textRight + 1.0f, inner.top + 5.0f),
                  D2D1::Point2F(textRight + 1.0f, inner.bottom - 5.0f),
                  brushes_.Get(ctx, palette_.label), 1.0f);

  if (invalid) {
    float messageWidth = text.Measure(editor_->error, theme::kCaption) +
                         kRowInset * 2.0f;
    bool leftAligned = name || editor_->field == Field::Delay;
    D2D1_RECT_F message = D2D1::RectF(
        leftAligned ? field.left : field.right - messageWidth,
        field.bottom + 2.0f,
        leftAligned ? field.left + messageWidth : field.right,
        field.bottom + 2.0f + kRowHeight * 0.75f);
    if (editor_->field <= Field::Q) {
      D2D1_RECT_F row = AbsoluteRect(rows_[editor_->band]);
      message = D2D1::RectF(row.left - kRowInset, row.bottom,
                            row.right + kRowInset,
                            row.bottom + kRowHeight * 0.75f);
    }
    ctx->FillRectangle(message, brushes_.Get(ctx, palette_.background));
    message.left += kRowInset;
    text.Draw(ctx, editor_->error, message, brushes_.Get(ctx, palette_.error),
              theme::kCaption);
  }
}

}
