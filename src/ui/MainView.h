#pragma once

#include "core/ApoConfig.h"
#include "core/Profile.h"
#include "ui/Brushes.h"
#include "ui/Layout.h"
#include "ui/Text.h"
#include "ui/Theme.h"

#include <windows.h>

#include <optional>
#include <string>
#include <vector>

namespace apo {

class MainView {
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

  bool Dragging() const { return drag_.has_value(); }
  bool TakeEdited();
  const Profile &GetProfile() const { return profile_; }

private:
  struct Drag {
    size_t band;
    float startX;
    float startY;
    double startHz;
    double startGain;
    bool moved = false;
  };

  enum class Field { Frequency, Gain, Q };

  struct Editor {
    size_t band;
    Field field;
    std::wstring text;
    bool replaceAll = true;
    std::wstring error;
  };

  enum class Button { Add, Remove };

  std::optional<size_t> HitTest(float x, float y) const;
  std::optional<Button> ButtonAt(float x, float y) const;
  D2D1_RECT_F ButtonRect(Button button) const;
  void Checkpoint();
  bool Undo();
  bool Redo();
  void AddBand(double frequencyHz);
  void RemoveSelected();
  void CycleType(size_t band);
  void RebuildRows();
  void Refresh();
  void DrawButtons(ID2D1DeviceContext *ctx, Text &text);
  std::optional<Field> FieldAt(size_t row, float x) const;
  void BeginEdit(size_t band, Field field);
  bool CommitEdit();
  bool OnEditorKey(WPARAM key, bool shift);
  void DrawEditor(ID2D1DeviceContext *ctx, Text &text, const D2D1_RECT_F &row);
  void Changed(size_t band);
  void DrawChartHeader(ID2D1DeviceContext *ctx, Text &text);
  void DrawBandList(ID2D1DeviceContext *ctx, Text &text);
  void DrawSeparator(ID2D1DeviceContext *ctx);

  Profile profile_;
  ApoConfig config_;
  std::wstring message_;
  Palette palette_ = theme::kDark;
  bool stacked_ = false;
  bool edited_ = false;
  std::optional<size_t> selected_;
  std::optional<size_t> hovered_;
  std::optional<Drag> drag_;
  std::optional<Editor> editor_;
  std::optional<Button> hoveredButton_;
  std::vector<Profile> undo_;
  std::vector<Profile> redo_;
  Brushes brushes_;
  YogaTree root_;
  YGNodeRef chartColumn_ = nullptr;
  YGNodeRef chartHeader_ = nullptr;
  YGNodeRef curve_ = nullptr;
  YGNodeRef panel_ = nullptr;
  YGNodeRef panelTitle_ = nullptr;
  YGNodeRef tableHeader_ = nullptr;
  std::vector<YGNodeRef> rows_;
};

}
