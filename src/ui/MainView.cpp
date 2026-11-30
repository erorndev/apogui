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
    YGNodeStyleSetFlexBasis(body_, 0.0f);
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

    list_ = AddChild(panel_);
    YGNodeStyleSetFlexGrow(list_, 1.0f);
    YGNodeStyleSetFlexShrink(list_, 1.0f);
    YGNodeStyleSetFlexBasis(list_, 0.0f);

    UpdateCurve();
  }

  D2D1_RECT_F MainView::RowRect(size_t row) const
  {
    D2D1_RECT_F list = AbsoluteRect(list_);
    float top = list.top + static_cast<float>(row) * kRowHeight - listScroll_;
    return D2D1::RectF(list.left, top, list.left + kPanelWidth,
                       top + kRowHeight);
  }

  D2D1_RECT_F MainView::ListClip() const
  {
    D2D1_RECT_F list = AbsoluteRect(list_);
    return RowHighlight(
        D2D1::RectF(list.left, list.top, list.left + kPanelWidth, list.bottom));
  }

  float MainView::MaxListScroll() const
  {
    D2D1_RECT_F list = AbsoluteRect(list_);
    float content = static_cast<float>(Bands().size()) * kRowHeight;
    return std::max(0.0f, content - (list.bottom - list.top));
  }

  bool MainView::RowVisible(size_t row) const
  {
    D2D1_RECT_F rect = RowRect(row);
    D2D1_RECT_F clip = ListClip();
    return rect.top >= clip.top - 0.5f && rect.bottom <= clip.bottom + 0.5f;
  }

  void MainView::Checkpoint() { doc_.Checkpoint(); }

  void MainView::EndDrag()
  {
    if (drag_ && !drag_->moved)
      doc_.DropCheckpoint();
    drag_.reset();
  }

  void MainView::CancelInteraction()
  {
    editor_.reset();
    EndDrag();
    hovered_.reset();
  }

  void MainView::StructureChanged()
  {
    editor_.reset();
    drag_.reset();
    hovered_.reset();
    Refresh();
  }

  bool MainView::Undo()
  {
    CancelInteraction();
    if (!doc_.Undo())
      return false;
    StructureChanged();
    return true;
  }

  bool MainView::Redo()
  {
    CancelInteraction();
    if (!doc_.Redo())
      return false;
    StructureChanged();
    return true;
  }

  void MainView::AddBand(double frequencyHz)
  {
    CancelInteraction();
    selected_ = doc_.AddBand(frequencyHz);
    reveal_ = selected_;
    Refresh();
  }

  void MainView::RemoveSelected()
  {
    if (!selected_)
      return;
    CancelInteraction();
    doc_.RemoveBand(*selected_);
    if (Bands().empty())
      selected_.reset();
    else
      selected_ = std::min(*selected_, Bands().size() - 1);
    reveal_ = selected_;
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
    CancelInteraction();
    doc_.ReplaceEqualizer(std::move(next));
    selected_.reset();
    listScroll_ = 0.0f;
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
    CancelInteraction();
    doc_.Reset(std::move(next));
    selected_.reset();
    listScroll_ = 0.0f;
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
    CancelInteraction();
    doc_.AdjustTone(tone, deltaDb);
    selected_.reset();
    StructureChanged();
  }

  void MainView::ApplyBulk(BulkOp op)
  {
    CancelInteraction();
    doc_.ApplyBulk(op);
    if (op == BulkOp::Clear || op == BulkOp::GraphicEq)
      selected_.reset();
    StructureChanged();
  }
  void MainView::SetChannel(const std::string &channel)
  {
    if (channel == doc_.Channel())
      return;
    CancelInteraction();
    doc_.SetChannel(channel);
    selected_.reset();
    listScroll_ = 0.0f;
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
    float titleHeight =
        doc_.Channel().empty() ? kChartHeaderHeight : kSectionHeaderHeight;
    YGNodeStyleSetHeight(panelTitle_, titleHeight);
    if (stacked_) {
      size_t count = Bands().size();
      float chrome = titleHeight + kTableHeaderHeight;
      float content = static_cast<float>(std::max<size_t>(count, 1));
      float minimum =
          static_cast<float>(std::clamp<size_t>(count, 1, kMinStackedRows));
      YGNodeStyleSetWidthAuto(panel_);
      YGNodeStyleSetFlexShrink(panel_, 1.0f);
      YGNodeStyleSetFlexBasis(panel_, chrome + content * kRowHeight);
      YGNodeStyleSetMinHeight(panel_, chrome + minimum * kRowHeight);
      YGNodeStyleSetMinHeight(curve_, kMinStackedCurveHeight);
    } else {
      YGNodeStyleSetWidth(panel_, kPanelWidth);
      YGNodeStyleSetFlexShrink(panel_, 0.0f);
      YGNodeStyleSetFlexBasisAuto(panel_);
      YGNodeStyleSetMinHeight(panel_, 0.0f);
      YGNodeStyleSetMinHeight(curve_, kMinCurveHeight);
    }

    YGNodeStyleSetWidth(root, width);
    YGNodeStyleSetHeight(root, height);
    YGNodeCalculateLayout(root, width, height, YGDirectionLTR);

    if (reveal_ && *reveal_ < Bands().size()) {
      D2D1_RECT_F list = AbsoluteRect(list_);
      float view = list.bottom - list.top;
      float top = static_cast<float>(*reveal_) * kRowHeight;
      if (top < listScroll_)
        listScroll_ = top;
      else if (top + kRowHeight > listScroll_ + view)
        listScroll_ = top + kRowHeight - view;
    }
    reveal_.reset();
    listScroll_ = std::clamp(listScroll_, 0.0f, MaxListScroll());
  }

}
