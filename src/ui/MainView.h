#pragma once

#include "core/ApoConfig.h"
#include "ui/Brushes.h"
#include "ui/Glass.h"
#include "ui/Layout.h"
#include "ui/Text.h"

#include <string>
#include <vector>

namespace apo {

class MainView {
public:
  MainView(ApoConfig config, std::wstring status);

  void Arrange(float width, float height);
  void Draw(ID2D1DeviceContext *ctx, Text &text);

private:
  void DrawBandPanel(ID2D1DeviceContext *ctx, Text &text);

  ApoConfig config_;
  std::wstring status_;
  Brushes brushes_;
  Glass glass_;
  YogaTree root_;
  YGNodeRef header_ = nullptr;
  YGNodeRef curve_ = nullptr;
  YGNodeRef panel_ = nullptr;
  YGNodeRef panelHeader_ = nullptr;
  std::vector<YGNodeRef> rows_;
  std::vector<const Band *> rowBands_;
};

}
