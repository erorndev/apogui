#pragma once

#include <d2d1.h>
#include <yoga/Yoga.h>

#include <memory>

namespace apo
{

  struct YogaNodeDeleter {
    void operator()(YGNodeRef node) const { YGNodeFreeRecursive(node); }
  };

  using YogaTree = std::unique_ptr<YGNode, YogaNodeDeleter>;

  YGNodeRef AddChild(YGNodeRef parent);
  D2D1_RECT_F AbsoluteRect(YGNodeRef node);

}
