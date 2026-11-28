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
  bool OnKey(WPARAM key, bool shift);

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
  };

  std::optional<size_t> HitTest(float x, float y) const;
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
