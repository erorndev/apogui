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

  std::optional<size_t> MainView::HitTest(float x, float y) const
  {
    CurvePlot plot = CurvePlot::For(AbsoluteRect(curve_), rangeDb_);
    if (plot.Valid()) {
      auto centers = MarkerCenters(plot, config_, Bands());
      auto hits = [&](size_t i) {
        if (i >= centers.size() || !centers[i])
          return false;
        float dx = x - centers[i]->x;
        float dy = y - centers[i]->y;
        return dx * dx + dy * dy <= kMarkerHitRadius * kMarkerHitRadius;
      };
      if (selected_ && hits(*selected_))
        return selected_;
      for (size_t i = centers.size(); i-- > 0;) {
        if (hits(i))
          return i;
      }
    }
    if (!Contains(ListClip(), x, y))
      return std::nullopt;
    for (size_t i = 0; i < Bands().size(); ++i) {
      if (Contains(RowHighlight(RowRect(i)), x, y))
        return i;
    }
    return std::nullopt;
  }

  bool MainView::OnMouseMove(float x, float y)
  {
    if (drag_ && drag_->band >= Bands().size())
      EndDrag();
    if (drag_) {
      Band &band = Bands()[drag_->band];
      CurvePlot plot = CurvePlot::For(AbsoluteRect(curve_), drag_->rangeDb);
      band.frequencyHz =
          std::clamp(plot.HzAt(plot.X(drag_->startHz) + (x - drag_->startX)),
                     kCurveMinHz, kCurveMaxHz);
      double gain = drag_->startGain - (y - drag_->startY) * plot.DbPerPixel();
      if (HasGain(band.type))
        band.gainDb = std::clamp(gain, kMinGainDb, kMaxGainDb);
      drag_->moved = true;
      Changed(drag_->band);
      if (rangeDb_ != drag_->rangeDb) {
        drag_->startY = y;
        drag_->startGain = gain;
        drag_->rangeDb = rangeDb_;
      }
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

  bool MainView::OnMouseDown(float x, float y)
  {
    if (editor_) {
      bool rowField = editor_->field <= Field::Q;
      if (Contains(EditorRect(), x, y) &&
          (!rowField || Contains(ListClip(), x, y))) {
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
      drag_ = Drag{*hit, x, y, band.frequencyHz, band.gainDb, rangeDb_};
    }
    return true;
  }

  std::optional<MainView::Button> MainView::ButtonAt(float x, float y) const
  {
    for (const auto &[button, rect] : buttons_) {
      if (Contains(rect, x, y))
        return button;
    }
    return std::nullopt;
  }

  std::optional<D2D1_RECT_F> MainView::ButtonRect(Button button) const
  {
    for (const auto &[b, rect] : buttons_) {
      if (b == button)
        return rect;
    }
    return std::nullopt;
  }

  bool MainView::PressButton(Button button)
  {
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
      SetEnabled(!doc_.Current().enabled);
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
    case Button::Effects:
      action_ = ViewAction{ViewAction::Kind::EffectsMenu, anchor};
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
      doc_.Current().preventClipping = !doc_.Current().preventClipping;
      Refresh();
      break;
    }
    hoveredButton_.reset();
    return true;
  }

  bool MainView::OnMouseUp()
  {
    if (!drag_)
      return false;
    EndDrag();
    UpdateCurve();
    return true;
  }

  bool MainView::OnWheel(float x, float y, float notches)
  {
    if (MaxListScroll() > 0.0f && Contains(ListClip(), x, y)) {
      float scroll =
          std::clamp(listScroll_ - notches * kWheelScrollRows * kRowHeight,
                     0.0f, MaxListScroll());
      if (scroll == listScroll_)
        return false;
      listScroll_ = scroll;
      hovered_ = HitTest(x, y);
      return true;
    }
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

  bool MainView::OnKey(WPARAM key, bool shift, bool ctrl)
  {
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
      reveal_ = selected_;
      return true;
    }
    if (key == VK_ESCAPE) {
      bool had = selected_.has_value();
      selected_.reset();
      return had;
    }
    if (!selected_)
      return false;

    Profile before = doc_.Current();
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
    doc_.Checkpoint(std::move(before));
    reveal_ = selected_;
    Changed(*selected_);
    return true;
  }

  bool MainView::OnDoubleClick(float x, float y)
  {
    if (ButtonAt(x, y))
      return OnMouseDown(x, y);
    EndDrag();
    bool inCurve = Contains(AbsoluteRect(curve_), x, y);
    std::optional<size_t> hit = HitTest(x, y);
    if (!hit) {
      CurvePlot plot = CurvePlot::For(AbsoluteRect(curve_), rangeDb_);
      if (!inCurve || !plot.Valid() || !Contains(plot.area, x, y))
        return OnMouseDown(x, y);
      AddBand(std::clamp(plot.HzAt(x), kCurveMinHz, kCurveMaxHz));
      return true;
    }
    if (inCurve) {
      BeginEdit(*hit, Field::Frequency);
      return true;
    }
    D2D1_RECT_F type = Cell(RowRect(*hit), kTypeColumn);
    if (x >= type.left && x < type.right) {
      CycleType(*hit);
      return true;
    }
    std::optional<Field> field = FieldAt(*hit, x);
    if (!field)
      return OnMouseDown(x, y);
    BeginEdit(*hit, *field);
    return true;
  }

}
