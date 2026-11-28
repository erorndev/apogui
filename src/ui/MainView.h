#pragma once

#include "core/ApoConfig.h"
#include "ui/Brushes.h"
#include "ui/Layout.h"
#include "ui/Text.h"
#include "ui/Theme.h"

#include <string>
#include <vector>

namespace apo {

class MainView {
public:
  MainView(ApoConfig config, std::wstring message);

  void SetPalette(const Palette &palette);
  void Arrange(float width, float height);
  void Draw(ID2D1DeviceContext *ctx, Text &text);

private:
  void DrawChartHeader(ID2D1DeviceContext *ctx, Text &text);
  void DrawBandList(ID2D1DeviceContext *ctx, Text &text);
  void DrawSeparator(ID2D1DeviceContext *ctx);

  ApoConfig config_;
  std::wstring message_;
  Palette palette_ = theme::kDark;
  bool stacked_ = false;
  Brushes brushes_;
  YogaTree root_;
  YGNodeRef chartColumn_ = nullptr;
  YGNodeRef chartHeader_ = nullptr;
  YGNodeRef curve_ = nullptr;
  YGNodeRef panel_ = nullptr;
  YGNodeRef panelTitle_ = nullptr;
  YGNodeRef tableHeader_ = nullptr;
  std::vector<YGNodeRef> rows_;
  std::vector<const Band *> rowBands_;
};

}
