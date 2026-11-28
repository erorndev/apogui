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

  float MainView::DrawCheckbox(ID2D1DeviceContext *ctx, Text &text,
                               Button button, float x, float centerY,
                               std::wstring_view label, bool checked)
  {
    float width = kCheckboxSize + theme::kSpaceSm +
                  text.Measure(label, theme::kCaption) + kButtonPadding * 2.0f;
    D2D1_RECT_F rect = D2D1::RectF(x, centerY - kButtonHeight * 0.5f, x + width,
                                   centerY + kButtonHeight * 0.5f);
    buttons_.emplace_back(button, rect);
    if (hoveredButton_ == button)
      ctx->FillRoundedRectangle(D2D1::RoundedRect(rect, 4.0f, 4.0f),
                                brushes_.Get(ctx, {palette_.label.rgb, 0.08f}));
    D2D1_RECT_F box =
        D2D1::RectF(rect.left + kButtonPadding, centerY - kCheckboxSize * 0.5f,
                    rect.left + kButtonPadding + kCheckboxSize,
                    centerY + kCheckboxSize * 0.5f);
    if (checked) {
      ctx->FillRoundedRectangle(D2D1::RoundedRect(box, 3.0f, 3.0f),
                                brushes_.Get(ctx, palette_.accent));
      text.Draw(ctx, kCheckGlyph, box, brushes_.Get(ctx, palette_.onAccent),
                theme::kCaptionGlyph);
    } else {
      D2D1_RECT_F outline = D2D1::RectF(box.left + 0.5f, box.top + 0.5f,
                                        box.right - 0.5f, box.bottom - 0.5f);
      ctx->DrawRoundedRectangle(D2D1::RoundedRect(outline, 3.0f, 3.0f),
                                brushes_.Get(ctx, palette_.secondaryLabel),
                                1.0f);
    }
    text.Draw(ctx, label,
              D2D1::RectF(box.right + theme::kSpaceSm, rect.top,
                          rect.right - kButtonPadding, rect.bottom),
              brushes_.Get(ctx, palette_.label), theme::kCaption);
    return rect.right;
  }

  void MainView::DrawSectionControls(ID2D1DeviceContext *ctx, Text &text,
                                     const D2D1_RECT_F &row)
  {
    const ChannelEq *eq = FindChannel(doc_.Current(), doc_.Channel());
    float centerY = (row.top + row.bottom) * 0.5f;
    float x = row.left - kButtonPadding;

    float labelWidth = text.Measure(L"Delay", theme::kCaption);
    text.Draw(ctx, L"Delay",
              D2D1::RectF(x + kButtonPadding, row.top,
                          x + kButtonPadding + labelWidth + 2.0f, row.bottom),
              brushes_.Get(ctx, palette_.secondaryLabel), theme::kCaption);
    x += kButtonPadding + labelWidth + 2.0f;
    std::wstring value = std::format(L"{:.1f} ms", eq ? eq->delayMs : 0.0);
    float valueWidth = std::max(text.Measure(value, theme::kBody), 52.0f) +
                       kButtonPadding * 2.0f;
    D2D1_RECT_F field =
        D2D1::RectF(x, centerY - kButtonHeight * 0.5f, x + valueWidth,
                    centerY + kButtonHeight * 0.5f);
    buttons_.emplace_back(Button::Delay, field);
    if (!(editor_ && editor_->field == Field::Delay)) {
      if (hoveredButton_ == Button::Delay)
        ctx->FillRoundedRectangle(
            D2D1::RoundedRect(field, 4.0f, 4.0f),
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

  void MainView::DrawButton(ID2D1DeviceContext *ctx, Text &text, Button button,
                            const D2D1_RECT_F &rect, std::wstring_view label,
                            Color ink, bool chevron)
  {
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
                brushes_.Get(ctx, palette_.secondaryLabel),
                theme::kCaptionGlyph);
    }
    text.Draw(ctx, label, inner, brushes_.Get(ctx, ink),
              chevron ? theme::kBody : theme::kCaptionCenter);
  }

  float MainView::DrawMenuButton(ID2D1DeviceContext *ctx, Text &text,
                                 Button button, float x, float right,
                                 float centerY, std::wstring_view label,
                                 Color ink, float minX)
  {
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

  void MainView::DrawToolbar(ID2D1DeviceContext *ctx, Text &text)
  {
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

    std::wstring_view state = doc_.Current().enabled ? L"On" : L"Off";
    float powerWidth = kSwitchWidth + theme::kSpaceSm +
                       text.Measure(L"Off", theme::kCaption) +
                       kButtonPadding * 2.0f;
    D2D1_RECT_F power = D2D1::RectF(
        after + theme::kSpaceSm, centerY - kButtonHeight * 0.5f,
        after + theme::kSpaceSm + powerWidth, centerY + kButtonHeight * 0.5f);
    buttons_.emplace_back(Button::Power, power);
    if (hoveredButton_ == Button::Power)
      ctx->FillRoundedRectangle(D2D1::RoundedRect(power, 4.0f, 4.0f),
                                brushes_.Get(ctx, {palette_.label.rgb, 0.08f}));
    D2D1_RECT_F track =
        D2D1::RectF(power.left + kButtonPadding, centerY - kSwitchHeight * 0.5f,
                    power.left + kButtonPadding + kSwitchWidth,
                    centerY + kSwitchHeight * 0.5f);
    float radius = kSwitchHeight * 0.5f;
    float knob = radius - 3.0f;
    if (doc_.Current().enabled) {
      ctx->FillRoundedRectangle(D2D1::RoundedRect(track, radius, radius),
                                brushes_.Get(ctx, palette_.accent));
      ctx->FillEllipse(
          D2D1::Ellipse(D2D1::Point2F(track.right - radius, centerY), knob,
                        knob),
          brushes_.Get(ctx, palette_.onAccent));
    } else {
      D2D1_RECT_F outline =
          D2D1::RectF(track.left + 0.5f, track.top + 0.5f, track.right - 0.5f,
                      track.bottom - 0.5f);
      ctx->DrawRoundedRectangle(D2D1::RoundedRect(outline, radius, radius),
                                brushes_.Get(ctx, palette_.secondaryLabel),
                                1.0f);
      ctx->FillEllipse(
          D2D1::Ellipse(D2D1::Point2F(track.left + radius, centerY), knob,
                        knob),
          brushes_.Get(ctx, palette_.secondaryLabel));
    }
    text.Draw(ctx, state,
              D2D1::RectF(track.right + theme::kSpaceSm, power.top, power.right,
                          power.bottom),
              brushes_.Get(ctx, palette_.label), theme::kCaption);

    float right = bar.right + kButtonPadding;
    D2D1_RECT_F more = D2D1::RectF(right - kButtonHeight - 4.0f,
                                   centerY - kButtonHeight * 0.5f, right,
                                   centerY + kButtonHeight * 0.5f);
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
                           ChannelText(doc_.Channel()), palette_.label, minX);
    right = DrawMenuButton(
        ctx, text, Button::Device, 0.0f, right - theme::kSpaceSm, centerY,
        DeviceText(doc_.Current().device), palette_.label, minX);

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
                                    const D2D1_RECT_F &header)
  {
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
    D2D1_RECT_F box =
        D2D1::RectF(clip.left + kButtonPadding, centerY - kCheckboxSize * 0.5f,
                    clip.left + kButtonPadding + kCheckboxSize,
                    centerY + kCheckboxSize * 0.5f);
    if (doc_.Current().preventClipping) {
      ctx->FillRoundedRectangle(D2D1::RoundedRect(box, 3.0f, 3.0f),
                                brushes_.Get(ctx, palette_.accent));
      text.Draw(ctx, kCheckGlyph, box, brushes_.Get(ctx, palette_.onAccent),
                theme::kCaptionGlyph);
    } else {
      D2D1_RECT_F outline = D2D1::RectF(box.left + 0.5f, box.top + 0.5f,
                                        box.right - 0.5f, box.bottom - 0.5f);
      ctx->DrawRoundedRectangle(D2D1::RoundedRect(outline, 3.0f, 3.0f),
                                brushes_.Get(ctx, palette_.secondaryLabel),
                                1.0f);
    }
    text.Draw(ctx, clipLabel,
              D2D1::RectF(box.right + theme::kSpaceSm, clip.top,
                          clip.right - kButtonPadding, clip.bottom),
              brushes_.Get(ctx, palette_.label), theme::kCaption);

    std::wstring value = std::format(L"{:+.1f} dB", doc_.Current().preampDb);
    float valueWidth =
        text.Measure(value, theme::kBody) + kButtonPadding * 2.0f + 2.0f;
    D2D1_RECT_F field =
        D2D1::RectF(clip.left - theme::kSpaceSm - valueWidth, clip.top,
                    clip.left - theme::kSpaceSm, clip.bottom);
    bool locked = doc_.Current().preventClipping;
    bool editing = editor_ && editor_->field == Field::Preamp;
    if (!locked)
      buttons_.emplace_back(Button::Preamp, field);
    if (!editing) {
      if (!locked && hoveredButton_ == Button::Preamp)
        ctx->FillRoundedRectangle(
            D2D1::RoundedRect(field, 4.0f, 4.0f),
            brushes_.Get(ctx, {palette_.label.rgb, 0.08f}));
      text.Draw(
          ctx, value, field,
          brushes_.Get(ctx, locked ? palette_.secondaryLabel : palette_.label),
          theme::kCaptionCenter);
    }
    float labelWidth = text.Measure(L"Preamp", theme::kCaption);
    text.Draw(ctx, L"Preamp",
              D2D1::RectF(field.left - labelWidth - 2.0f, field.top, field.left,
                          field.bottom),
              brushes_.Get(ctx, palette_.secondaryLabel), theme::kCaption);
  }

  void MainView::Draw(ID2D1DeviceContext *ctx, Text &text)
  {
    ctx->Clear(D2D1::ColorF(palette_.background.rgb));
    buttons_.clear();
    DrawToolbar(ctx, text);
    DrawChartHeader(ctx, text);
    Palette curvePalette = palette_;
    if (!doc_.Current().enabled || comparing_)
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
      text.Draw(ctx, statusText_, AbsoluteRect(footer_), brushes_.Get(ctx, ink),
                theme::kCaption);
    }
    if (editor_)
      DrawEditor(ctx, text);
  }

  void MainView::DrawChartHeader(ID2D1DeviceContext *ctx, Text &text)
  {
    D2D1_RECT_F header = AbsoluteRect(chartHeader_);
    std::wstring summary = message_;
    Color ink = palette_.secondaryLabel;
    std::optional<size_t> focus = drag_      ? std::optional(drag_->band)
                                  : hovered_ ? hovered_
                                             : selected_;
    if (!summary.empty()) {
      ink = palette_.error;
    } else if (comparing_) {
    } else if (focus && *focus < Bands().size()) {
      summary = DescribeBand(*focus, Bands()[*focus]);
      ink = palette_.label;
    } else if (peakDb_ > kClipWarningDb && doc_.Current().enabled) {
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

  void MainView::DrawSeparator(ID2D1DeviceContext *ctx)
  {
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

  void MainView::DrawBandList(ID2D1DeviceContext *ctx, Text &text)
  {
    ID2D1SolidColorBrush *label = brushes_.Get(ctx, palette_.label);
    ID2D1SolidColorBrush *secondary =
        brushes_.Get(ctx, palette_.secondaryLabel);

    D2D1_RECT_F title = AbsoluteRect(panelTitle_);
    D2D1_RECT_F top = doc_.Channel().empty() ? title : TopHalf(title);
    text.Draw(ctx, L"Bands", top, label, theme::kTitle);
    float right = title.left + kPanelWidth + kRowInset;
    float centerY = (top.top + top.bottom) * 0.5f;
    D2D1_RECT_F tools =
        D2D1::RectF(right - kButtonHeight, centerY - kButtonHeight * 0.5f,
                    right, centerY + kButtonHeight * 0.5f);
    buttons_.emplace_back(Button::BandMenu, tools);
    if (hoveredButton_ == Button::BandMenu)
      ctx->FillRoundedRectangle(D2D1::RoundedRect(tools, 4.0f, 4.0f),
                                brushes_.Get(ctx, {palette_.label.rgb, 0.08f}));
    text.Draw(ctx, kMoreGlyph, tools, label, theme::kGlyph);
    right = tools.left - 2.0f;
    float addWidth = text.Measure(L"Add band", theme::kCaption) +
                     kButtonPadding * 2.0f + 2.0f;
    D2D1_RECT_F add =
        D2D1::RectF(right - addWidth, centerY - kButtonHeight * 0.5f, right,
                    centerY + kButtonHeight * 0.5f);
    DrawButton(ctx, text, Button::Add, add, L"Add band", palette_.accent,
               false);
    if (selected_) {
      float removeWidth = text.Measure(L"Remove", theme::kCaption) +
                          kButtonPadding * 2.0f + 2.0f;
      D2D1_RECT_F remove = add;
      remove.right = add.left - theme::kSpaceSm;
      remove.left = remove.right - removeWidth;
      DrawButton(ctx, text, Button::Remove, remove, L"Remove", palette_.label,
                 false);
    }
    if (!doc_.Channel().empty())
      DrawSectionControls(ctx, text, BottomHalf(title));

    D2D1_RECT_F head = AbsoluteRect(tableHeader_);
    text.Draw(ctx, L"#", Cell(head, kIndexColumn), secondary,
              theme::kCaptionCenter);
    text.Draw(ctx, L"Type", Cell(head, kTypeColumn), secondary,
              theme::kCaption);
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
                         brushes_.Get(ctx, doc_.Current().enabled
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

}
