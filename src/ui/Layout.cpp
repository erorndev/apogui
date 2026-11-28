#include "ui/Layout.h"

namespace apo
{

  YGNodeRef AddChild(YGNodeRef parent)
  {
    YGNodeRef child = YGNodeNew();
    YGNodeInsertChild(parent, child, YGNodeGetChildCount(parent));
    return child;
  }

  D2D1_RECT_F AbsoluteRect(YGNodeRef node)
  {
    float left = 0.0f;
    float top = 0.0f;
    for (YGNodeRef n = node; n; n = YGNodeGetParent(n)) {
      left += YGNodeLayoutGetLeft(n);
      top += YGNodeLayoutGetTop(n);
    }
    return D2D1::RectF(left, top, left + YGNodeLayoutGetWidth(node),
                       top + YGNodeLayoutGetHeight(node));
  }

}
