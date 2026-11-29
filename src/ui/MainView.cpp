#include "ui/MainView.h"

#include "core/Presets.h"
#include "core/Utf8.h"
#include "core/ValueParse.h"
#include "ui/Channels.h"
#include "ui/MainViewShared.h"
#include "ui/ResponseCurve.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <string>

namespace apo
{
  using namespace mainview;

  MainView::MainView(Profile profile, std::wstring message)
      : doc_(std::move(profile)), config_(ToApoConfig(doc_.Current())),
        message_(std::move(message)), root_(YGNodeNew())
  {
    YGNodeRef root = root_.get();
    YGNodeStyleSetPadding(root, YGEdgeHorizontal, theme::kSpaceXl);
    YGNodeStyleSetPadding(root, YGEdgeVertical, theme::kSpaceLg);
    YGNodeStyleSetFlexDirection(root, YGFlexDirectionColumn);
    YGNodeStyleSetGap(root, YGGutterAll, theme::kSpaceSm);

    toolbar_ = AddChild(root);
    YGNodeStyleSetHeight(toolbar_, kToolbarHeight);

    footer_ = AddChild(root);
    YGNodeStyleSetHeight(footer_, kBannerHeight);
    YGNodeStyleSetDisplay(footer_, YGDisplayNone);

    body_ = AddChild(root);
    YGNodeStyleSetFlexGrow(body_, 1.0f);
    YGNodeStyleSetGap(body_, YGGutterAll, theme::kSpaceXl * 2.0f);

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

  void MainView::RebuildRows()
  {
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

  void MainView::Checkpoint() { doc_.Checkpoint(); }

  void MainView::StructureChanged()
  {
    editor_.reset();
    drag_.reset();
    hovered_.reset();
    RebuildRows();
    Refresh();
  }

  bool MainView::Undo()
  {
    if (!doc_.Undo())
      return false;
    RebuildRows();
    Refresh();
    return true;
  }

  bool MainView::Redo()
  {
    if (!doc_.Redo())
      return false;
    RebuildRows();
    Refresh();
    return true;
  }

  void MainView::AddBand(double frequencyHz)
  {
    selected_ = doc_.AddBand(frequencyHz);
    RebuildRows();
    Refresh();
  }

  void MainView::RemoveSelected()
  {
    if (!selected_)
      return;
    doc_.RemoveBand(*selected_);
    RebuildRows();
    if (Bands().empty())
      selected_.reset();
    else
      selected_ = std::min(*selected_, Bands().size() - 1);
    hovered_.reset();
    Refresh();
  }

  void MainView::CycleType(size_t band)
  {
    doc_.CycleType(band);
    selected_ = band;
    Refresh();
  }
  void MainView::SetPalette(const Palette &palette) { palette_ = palette; }

  void MainView::SetMessage(std::wstring message)
  {
    message_ = std::move(message);
  }

  bool MainView::TakeEdited()
  {
    bool edited = edited_;
    edited_ = false;
    return edited;
  }

  void MainView::Changed(size_t band)
  {
    RoundBand(Bands()[band]);
    Refresh();
  }

  void MainView::Refresh()
  {
    if (selected_ && *selected_ >= Bands().size())
      selected_.reset();
    if (hovered_ && *hovered_ >= Bands().size())
      hovered_.reset();
    doc_.ApplyClipGuard();
    UpdateCurve();
    edited_ = true;
  }

  void MainView::UpdateCurve()
  {
    config_ = ResponseConfig(doc_.Current(), doc_.Channel());
    reference_.reset();
    if (!doc_.Channel().empty())
      reference_ = ResponseConfig(doc_.Current(), "");
    peakDb_ = PeakResponseDb(config_);
    double fit = FitRangeDb(config_, reference_ ? &*reference_ : nullptr);
    rangeDb_ = drag_ ? std::max(rangeDb_, fit) : fit;
  }

  std::vector<Band> &MainView::Bands() { return doc_.Bands(); }

  const std::vector<Band> &MainView::Bands() const { return doc_.Bands(); }

  ChannelEq *MainView::Section() { return doc_.Section(); }

  void MainView::BeginHotkeyCapture(std::wstring target)
  {
    editor_.reset();
    capture_ = std::move(target);
  }

  bool MainView::OnHotkeyKey(UINT key, uint32_t modifiers)
  {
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
    action_ = ViewAction{ViewAction::Kind::HotkeySet,
                         {},
                         {},
                         modifiers,
                         static_cast<uint32_t>(key)};
    capture_.reset();
    return true;
  }

  void MainView::SetEnabled(bool enabled)
  {
    if (doc_.SetEnabled(enabled))
      Refresh();
  }

  void MainView::SetCrossfeed(int level)
  {
    if (doc_.SetCrossfeed(level))
      Refresh();
  }

  void MainView::SetPlugins(std::vector<VstPlugin> plugins)
  {
    if (doc_.SetPlugins(std::move(plugins)))
      Refresh();
  }

  void MainView::ReplaceEqualizer(Profile next)
  {
    doc_.ReplaceEqualizer(std::move(next));
    selected_.reset();
    StructureChanged();
  }
  void MainView::SetPresetNames(std::vector<std::wstring> names)
  {
    presetNames_ = std::move(names);
  }

  std::wstring MainView::PresetName() const
  {
    return FromUtf8(doc_.Current().preset);
  }

  void MainView::SetPresetName(const std::wstring &name)
  {
    doc_.Current().preset = ToUtf8(name);
    Refresh();
  }

  void MainView::LoadPreset(Profile preset, const std::wstring &name)
  {
    preset.preset = ToUtf8(name);
    ReplaceEqualizer(std::move(preset));
  }

  void MainView::ImportProfile(Profile imported)
  {
    imported.preset.clear();
    ReplaceEqualizer(std::move(imported));
  }

  void MainView::SwitchProfile(Profile next)
  {
    doc_.Reset(std::move(next));
    selected_.reset();
    StructureChanged();
  }
  bool MainView::SetComparing(bool comparing)
  {
    if (comparing_ == comparing)
      return false;
    comparing_ = comparing;
    return true;
  }

  bool MainView::SetSpectrum(const std::vector<float> &bands)
  {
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

  void MainView::AdjustTone(Tone tone, double deltaDb)
  {
    doc_.AdjustTone(tone, deltaDb);
    selected_.reset();
    StructureChanged();
  }

  void MainView::ApplyBulk(BulkOp op)
  {
    doc_.ApplyBulk(op);
    if (op == BulkOp::Clear || op == BulkOp::GraphicEq)
      selected_.reset();
    StructureChanged();
  }
  void MainView::SetChannel(const std::string &channel)
  {
    if (channel == doc_.Channel())
      return;
    doc_.SetChannel(channel);
    editor_.reset();
    drag_.reset();
    selected_.reset();
    hovered_.reset();
    RebuildRows();
    UpdateCurve();
  }
  void MainView::BeginNameEdit(bool rename)
  {
    editor_.reset();
    BeginEdit(0, Field::Name);
    editor_->rename = rename;
    editor_->text = rename ? PresetName() : L"";
    editor_->replaceAll = rename;
  }

  bool MainView::SetStatus(Status status, std::wstring text)
  {
    if (status == status_ && text == statusText_)
      return false;
    status_ = status;
    statusText_ = std::move(text);
    Rearrange();
    return true;
  }

  bool MainView::SetConfigWarning(bool warning)
  {
    if (configWarning_ == warning)
      return false;
    configWarning_ = warning;
    Rearrange();
    return true;
  }

  void MainView::Rearrange()
  {
    if (width_ > 0.0f && height_ > 0.0f)
      Arrange(width_, height_);
  }

  std::optional<ViewAction> MainView::TakeAction()
  {
    std::optional<ViewAction> action = std::move(action_);
    action_.reset();
    return action;
  }

  void MainView::Arrange(float width, float height)
  {
    YGNodeRef root = root_.get();
    width_ = width;
    height_ = height;
    YGNodeStyleSetDisplay(footer_,
                          BannerVisible() ? YGDisplayFlex : YGDisplayNone);
    stacked_ = width < kStackBelowWidth;
    YGNodeStyleSetFlexDirection(body_, stacked_ ? YGFlexDirectionColumn
                                                : YGFlexDirectionRow);
    if (stacked_)
      YGNodeStyleSetWidthAuto(panel_);
    else
      YGNodeStyleSetWidth(panel_, kPanelWidth);
    YGNodeStyleSetHeight(panelTitle_, doc_.Channel().empty()
                                          ? kChartHeaderHeight
                                          : kSectionHeaderHeight);

    YGNodeStyleSetWidth(root, width);
    YGNodeStyleSetHeight(root, height);
    YGNodeCalculateLayout(root, width, height, YGDirectionLTR);
  }

}
