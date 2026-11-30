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

  std::optional<MainView::Field> MainView::FieldAt(size_t row, float x) const
  {
    D2D1_RECT_F rect = RowRect(row);
    for (int f = 0; f < 3; ++f) {
      D2D1_RECT_F field = FieldRect(rect, kFieldColumns[f]);
      if (x >= field.left && x < field.right)
        return static_cast<Field>(f);
    }
    return std::nullopt;
  }

  D2D1_RECT_F MainView::EditorRect() const
  {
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
      return FieldRect(RowRect(editor_->band),
                       kFieldColumns[static_cast<int>(editor_->field)]);
    }
  }

  void MainView::BeginEdit(size_t band, Field field)
  {
    if (field == Field::Preamp) {
      editor_ = Editor{0, field, std::format(L"{}", doc_.Current().preampDb)};
      return;
    }
    if (field == Field::Name) {
      editor_ = Editor{0, field, L""};
      return;
    }
    if (field == Field::Delay) {
      const ChannelEq *eq = FindChannel(doc_.Current(), doc_.Channel());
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
    reveal_ = band;
  }

  bool MainView::CommitEdit()
  {
    if (!editor_)
      return true;
    std::string text = Narrow(editor_->text);

    switch (editor_->field) {
    case Field::Name: {
      std::wstring name = editor_->text;
      if (!IsValidPresetName(name)) {
        editor_->error =
            L"Use up to 64 characters, without \\ / : * ? \" < > |";
        return false;
      }
      bool sameAsCurrent =
          editor_->rename && _wcsicmp(name.c_str(), PresetName().c_str()) == 0;
      for (const std::wstring &existing : presetNames_) {
        if (!sameAsCurrent && _wcsicmp(existing.c_str(), name.c_str()) == 0) {
          editor_->error = L"A preset with this name already exists";
          return false;
        }
      }
      action_ = ViewAction{editor_->rename ? ViewAction::Kind::Rename
                                           : ViewAction::Kind::SaveAs,
                           {},
                           name};
      return true;
    }
    case Field::Preamp: {
      auto db = ParseGain(text);
      if (!db || *db < kMinPreampDb || *db > kMaxPreampDb) {
        editor_->error = L"Enter a preamp from -30 to +20 dB";
        return false;
      }
      Checkpoint();
      doc_.Current().preampDb = RoundTo(*db, 10.0);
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

  bool MainView::OnEditorKey(WPARAM key, bool shift)
  {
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
      if (editor_->field != Field::Frequency && editor_->field != Field::Gain &&
          editor_->field != Field::Q) {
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

  bool MainView::OnChar(wchar_t c)
  {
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

  void MainView::DrawEditor(ID2D1DeviceContext *ctx, Text &text)
  {
    D2D1_RECT_F field = EditorRect();
    bool invalid = !editor_->error.empty();
    bool name = editor_->field == Field::Name;
    bool rowField = editor_->field <= Field::Q;
    if (rowField)
      ctx->PushAxisAlignedClip(ListClip(), D2D1_ANTIALIAS_MODE_ALIASED);

    ctx->FillRectangle(field, brushes_.Get(ctx, palette_.background));
    ctx->FillRoundedRectangle(D2D1::RoundedRect(field, 4.0f, 4.0f),
                              brushes_.Get(ctx, {palette_.label.rgb, 0.08f}));
    ctx->DrawRoundedRectangle(
        D2D1::RoundedRect(field, 4.0f, 4.0f),
        brushes_.Get(ctx, invalid ? palette_.error : palette_.accent), 1.0f);

    D2D1_RECT_F inner =
        D2D1::RectF(field.left + kFieldPadding + 2.0f, field.top,
                    field.right - kFieldPadding - 2.0f, field.bottom);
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
    if (rowField)
      ctx->PopAxisAlignedClip();

    if (invalid && (!rowField || RowVisible(editor_->band))) {
      float messageWidth =
          text.Measure(editor_->error, theme::kCaption) + kRowInset * 2.0f;
      bool leftAligned = name || editor_->field == Field::Delay;
      D2D1_RECT_F message =
          D2D1::RectF(leftAligned ? field.left : field.right - messageWidth,
                      field.bottom + 2.0f,
                      leftAligned ? field.left + messageWidth : field.right,
                      field.bottom + 2.0f + kRowHeight * 0.75f);
      if (rowField) {
        D2D1_RECT_F row = RowRect(editor_->band);
        message =
            D2D1::RectF(row.left - kRowInset, row.bottom, row.right + kRowInset,
                        row.bottom + kRowHeight * 0.75f);
      }
      ctx->FillRectangle(message, brushes_.Get(ctx, palette_.background));
      message.left += kRowInset;
      text.Draw(ctx, editor_->error, message, brushes_.Get(ctx, palette_.error),
                theme::kCaption);
    }
  }

}
