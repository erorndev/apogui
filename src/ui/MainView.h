#pragma once

#include "core/ApoConfig.h"
#include "ui/Layout.h"
#include "ui/Text.h"

#include <vector>

namespace apo {

class MainView {
public:
  explicit MainView(ApoConfig config);

  void Arrange(float width, float height);
  void Draw(ID2D1DeviceContext *ctx, Text &text);

private:
  ApoConfig config_;
  YogaTree root_;
  YGNodeRef header_ = nullptr;
  YGNodeRef curve_ = nullptr;
  YGNodeRef panel_ = nullptr;
  std::vector<YGNodeRef> rows_;
  std::vector<const Band *> rowBands_;
};

}
