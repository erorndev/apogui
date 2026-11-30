#pragma once

#include "core/ApoConfig.h"
#include "core/EqDocument.h"
#include "core/Profile.h"
#include "core/Tone.h"
#include "ui/Brushes.h"
#include "ui/Layout.h"
#include "ui/Text.h"
#include "ui/Theme.h"

#include <windows.h>

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace apo
{

  struct ViewAction {
    enum class Kind {
      PresetMenu,
      DeviceMenu,
      ChannelMenu,
      SaveAs,
      Rename,
      FixConfig,
      MoreMenu,
      EffectsMenu,
      BandMenu,
      HotkeySet,
      HotkeyClear
    };
    Kind kind;
    D2D1_RECT_F anchor{};
    std::wstring name;
    uint32_t modifiers = 0;
    uint32_t key = 0;
  };

  class MainView
  {
  public:
    MainView(Profile profile, std::wstring message);

    void SetPalette(const Palette &palette);
    void SetMessage(std::wstring message);
    void Arrange(float width, float height);
    void Draw(ID2D1DeviceContext *ctx, Text &text);

    bool OnMouseMove(float x, float y);
    bool OnMouseDown(float x, float y);
    bool OnMouseUp();
    bool OnWheel(float x, float y, float notches);
    bool OnKey(WPARAM key, bool shift, bool ctrl);
    bool OnChar(wchar_t c);
    bool OnDoubleClick(float x, float y);

    void SetPresetNames(std::vector<std::wstring> names);
    std::wstring PresetName() const;
    void SetPresetName(const std::wstring &name);
    void LoadPreset(Profile preset, const std::wstring &name);
    void ImportProfile(Profile imported);
    void SwitchProfile(Profile next);
    void SetShowPhase(bool show) { showPhase_ = show; }
    using BulkOp = EqDocument::BulkOp;
    void ApplyBulk(BulkOp op);
    void AdjustTone(Tone tone, double deltaDb);
    bool SetSpectrum(const std::vector<float> &bands);
    bool SpectrumVisible() const { return spectrumVisible_; }
    bool SetComparing(bool comparing);
    bool Editing() const { return editor_.has_value() || capture_.has_value(); }
    const std::vector<Band> &CurrentBands() const { return Bands(); }
    void SetChannel(const std::string &channel);
    const std::string &Channel() const { return doc_.Channel(); }
    void BeginNameEdit(bool rename);
    bool SetConfigWarning(bool warning);
    enum class Status { Running, Off, Problem };
    bool SetStatus(Status status, std::wstring text);
    void SetEnabled(bool enabled);
    void SetCrossfeed(int level);
    void SetPlugins(std::vector<VstPlugin> plugins);
    void BeginHotkeyCapture(std::wstring target);
    bool CapturingHotkey() const { return capture_.has_value(); }
    bool OnHotkeyKey(UINT key, uint32_t modifiers);

    std::optional<ViewAction> TakeAction();
    bool Dragging() const { return drag_.has_value(); }
    bool TakeEdited();
    const Profile &GetProfile() const { return doc_.Current(); }

  private:
    struct Drag {
      size_t band;
      float startX;
      float startY;
      double startHz;
      double startGain;
      double rangeDb;
      bool moved = false;
    };

    enum class Field { Frequency, Gain, Q, Preamp, Name, Delay };

    struct Editor {
      size_t band;
      Field field;
      std::wstring text;
      bool replaceAll = true;
      std::wstring error;
      bool rename = false;
    };

    enum class Button {
      Add,
      Remove,
      Preset,
      Device,
      Channel,
      Preamp,
      Clipping,
      FixConfig,
      Power,
      More,
      Delay,
      Mute,
      Invert,
      BandMenu,
      Effects
    };

    std::optional<size_t> HitTest(float x, float y) const;
    std::optional<Button> ButtonAt(float x, float y) const;
    std::optional<D2D1_RECT_F> ButtonRect(Button button) const;
    void Checkpoint();
    void StructureChanged();
    void CancelInteraction();
    void EndDrag();
    bool Undo();
    bool Redo();
    void AddBand(double frequencyHz);
    void RemoveSelected();
    void CycleType(size_t band);
    void ReplaceEqualizer(Profile next);
    D2D1_RECT_F RowRect(size_t row) const;
    D2D1_RECT_F ListClip() const;
    float MaxListScroll() const;
    bool RowVisible(size_t row) const;
    void Refresh();
    void UpdateCurve();
    std::vector<Band> &Bands();
    ChannelEq *Section();
    float DrawCheckbox(ID2D1DeviceContext *ctx, Text &text, Button button,
                       float x, float centerY, std::wstring_view label,
                       bool checked);
    void DrawSectionControls(ID2D1DeviceContext *ctx, Text &text,
                             const D2D1_RECT_F &row);
    const std::vector<Band> &Bands() const;
    bool PressButton(Button button);
    void DrawButton(ID2D1DeviceContext *ctx, Text &text, Button button,
                    const D2D1_RECT_F &rect, std::wstring_view label, Color ink,
                    bool chevron);
    float DrawMenuButton(ID2D1DeviceContext *ctx, Text &text, Button button,
                         float x, float right, float centerY,
                         std::wstring_view label, Color ink, float minX = 0.0f);
    void DrawToolbar(ID2D1DeviceContext *ctx, Text &text);
    std::wstring EffectsText() const;
    bool BannerVisible() const;
    void DrawBanner(ID2D1DeviceContext *ctx, Text &text);
    void Rearrange();
    float DrawPreampControls(ID2D1DeviceContext *ctx, Text &text,
                             const D2D1_RECT_F &header);
    std::optional<Field> FieldAt(size_t row, float x) const;
    D2D1_RECT_F EditorRect() const;
    void BeginEdit(size_t band, Field field);
    bool CommitEdit();
    bool OnEditorKey(WPARAM key, bool shift);
    void DrawEditor(ID2D1DeviceContext *ctx, Text &text);
    void Changed(size_t band);
    void DrawChartHeader(ID2D1DeviceContext *ctx, Text &text);
    void DrawBandList(ID2D1DeviceContext *ctx, Text &text);
    void DrawSeparator(ID2D1DeviceContext *ctx);

    EqDocument doc_;
    bool showPhase_ = false;
    ApoConfig config_;
    std::optional<ApoConfig> reference_;
    std::vector<float> spectrum_;
    double rangeDb_ = 15.0;
    double peakDb_ = 0.0;
    bool comparing_ = false;
    bool spectrumVisible_ = false;
    std::wstring message_;
    Palette palette_ = theme::kDark;
    bool stacked_ = false;
    float width_ = 0.0f;
    float height_ = 0.0f;
    bool edited_ = false;
    bool configWarning_ = false;
    std::optional<std::wstring> capture_;
    std::optional<size_t> selected_;
    std::optional<size_t> hovered_;
    std::optional<Drag> drag_;
    std::optional<Editor> editor_;
    std::optional<Button> hoveredButton_;
    std::optional<ViewAction> action_;
    std::vector<std::pair<Button, D2D1_RECT_F>> buttons_;
    std::vector<std::wstring> presetNames_;
    Brushes brushes_;
    YogaTree root_;
    YGNodeRef toolbar_ = nullptr;
    YGNodeRef body_ = nullptr;
    YGNodeRef footer_ = nullptr;
    Status status_ = Status::Off;
    std::wstring statusText_;
    YGNodeRef chartColumn_ = nullptr;
    YGNodeRef chartHeader_ = nullptr;
    YGNodeRef curve_ = nullptr;
    YGNodeRef panel_ = nullptr;
    YGNodeRef panelTitle_ = nullptr;
    YGNodeRef tableHeader_ = nullptr;
    YGNodeRef list_ = nullptr;
    float listScroll_ = 0.0f;
    std::optional<size_t> reveal_;
  };

}
