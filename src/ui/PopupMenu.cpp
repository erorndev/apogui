#include "ui/PopupMenu.h"

#include <dwmapi.h>
#include <windowsx.h>

#include <algorithm>
#include <string>
#include <vector>

namespace apo
{
  namespace
  {

    constexpr wchar_t kClassName[] = L"ApoGUI.Menu";
    constexpr int kPadding = 4;
    constexpr int kRowHeight = 30;
    constexpr int kSeparatorHeight = 9;
    constexpr int kGutter = 32;
    constexpr int kTrailing = 16;
    constexpr int kShortcutGap = 32;
    constexpr int kChevronWidth = 20;
    constexpr int kMinWidth = 160;
    constexpr int kRadius = 4;
    constexpr int kMaxHeight = 480;
    constexpr size_t kSearchThreshold = 8;
    constexpr size_t kMaxFilterLength = 64;

    struct Item {
      std::wstring text;
      std::wstring shortcut;
      UINT id = 0;
      HMENU sub = nullptr;
      bool separator = false;
      bool disabled = false;
      bool checked = false;
      int top = 0;
      int height = 0;
    };

    struct Popup {
      HWND hwnd = nullptr;
      std::vector<Item> all;
      std::vector<Item> items;
      std::wstring filter;
      bool searchable = false;
      bool selected = false;
      int header = 0;
      int hover = -1;
      RECT rect{};
      int scroll = 0;
      int content = 0;
    };

    struct Session {
      const Palette *palette = nullptr;
      HWND owner = nullptr;
      float scale = 1.0f;
      HFONT font = nullptr;
      HFONT icons = nullptr;
      std::vector<Popup> stack;
      UINT result = 0;
      bool done = false;
      bool armed = false;
      POINT opened{};
    };

    Session *g_session = nullptr;

    int Px(int dips)
    {
      return static_cast<int>(dips * g_session->scale + 0.5f);
    }

    std::vector<Item> ReadItems(HMENU menu)
    {
      std::vector<Item> items;
      int count = GetMenuItemCount(menu);
      for (int i = 0; i < count; ++i) {
        wchar_t buffer[256]{};
        MENUITEMINFOW info{sizeof(info)};
        info.fMask =
            MIIM_FTYPE | MIIM_STATE | MIIM_ID | MIIM_SUBMENU | MIIM_STRING;
        info.dwTypeData = buffer;
        info.cch = 255;
        if (!GetMenuItemInfoW(menu, i, TRUE, &info))
          continue;
        Item item;
        item.separator = info.fType & MFT_SEPARATOR;
        item.disabled = info.fState & MFS_DISABLED;
        item.checked = info.fState & MFS_CHECKED;
        item.id = info.wID;
        item.sub = info.hSubMenu;
        std::wstring text = buffer;
        size_t tab = text.find(L'\t');
        if (tab != std::wstring::npos) {
          item.shortcut = text.substr(tab + 1);
          text.resize(tab);
        }
        std::erase(text, L'&');
        item.text = text;
        items.push_back(std::move(item));
      }
      return items;
    }

    SIZE Layout(Popup &popup, HDC dc)
    {
      SelectObject(dc, g_session->font);
      int textWidth = 0, shortcutWidth = 0, y = Px(kPadding) + popup.header;
      bool anySub = false;
      for (Item &item : popup.items) {
        item.top = y;
        item.height = Px(item.separator ? kSeparatorHeight : kRowHeight);
        y += item.height;
        SIZE size{};
        GetTextExtentPoint32W(dc, item.text.c_str(),
                              static_cast<int>(item.text.size()), &size);
        textWidth = std::max<int>(textWidth, size.cx);
        if (!item.shortcut.empty()) {
          GetTextExtentPoint32W(dc, item.shortcut.c_str(),
                                static_cast<int>(item.shortcut.size()), &size);
          shortcutWidth = std::max<int>(shortcutWidth, size.cx);
        }
        anySub = anySub || item.sub;
      }
      int width = Px(kPadding) * 2 + Px(kGutter) + textWidth + Px(kTrailing);
      if (shortcutWidth)
        width += Px(kShortcutGap) + shortcutWidth;
      if (anySub)
        width += Px(kChevronWidth);
      return SIZE{std::max(width, Px(kMinWidth)), y + Px(kPadding)};
    }

    void Paint(Popup &popup, HDC target)
    {
      const Palette &palette = *g_session->palette;
      RECT client{};
      GetClientRect(popup.hwnd, &client);
      OffscreenDc offscreen(target, client);
      HDC dc = offscreen.Get();
      FillSolid(dc, client, ToColorRef(palette.background.rgb));
      SetBkMode(dc, TRANSPARENT);

      int inset = Px(kPadding);
      for (size_t i = 0; i < popup.items.size(); ++i) {
        const Item &item = popup.items[i];
        int top = item.top - popup.scroll;
        if (top + item.height <= 0 || top >= client.bottom)
          continue;
        RECT row{inset, top, client.right - inset, top + item.height};
        if (item.separator) {
          int mid = (row.top + row.bottom) / 2;
          RECT line{row.left + Px(8), mid, row.right - Px(8), mid + 1};
          FillSolid(dc, line, Blend(palette.label, palette.background, 0.14f));
          continue;
        }
        if (static_cast<int>(i) == popup.hover && !item.disabled)
          FillRoundRect(dc, row, static_cast<float>(Px(kRadius)),
                        Blend(palette.label, palette.background, 0.09f));
        COLORREF ink = item.disabled
                           ? Blend(palette.label, palette.background, 0.38f)
                           : ToColorRef(palette.label.rgb);
        if (item.checked) {
          SelectObject(dc, g_session->icons);
          SetTextColor(dc,
                       item.disabled ? ink : ToColorRef(palette.accent.rgb));
          RECT check{row.left, row.top, row.left + Px(kGutter), row.bottom};
          DrawTextW(dc, L"\xE73E", 1, &check,
                    DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        SelectObject(dc, g_session->font);
        SetTextColor(dc, ink);
        RECT text{row.left + Px(kGutter), row.top, row.right - Px(kTrailing),
                  row.bottom};
        DrawTextW(dc, item.text.c_str(), static_cast<int>(item.text.size()),
                  &text,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX |
                      DT_END_ELLIPSIS);
        if (!item.shortcut.empty()) {
          SetTextColor(dc, item.disabled ? ink
                                         : Blend(palette.label,
                                                 palette.background, 0.6f));
          DrawTextW(dc, item.shortcut.c_str(),
                    static_cast<int>(item.shortcut.size()), &text,
                    DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
        if (item.sub) {
          SelectObject(dc, g_session->icons);
          SetTextColor(dc, Blend(palette.label, palette.background, 0.6f));
          RECT chevron{row.right - Px(kChevronWidth) - Px(4), row.top,
                       row.right - Px(4), row.bottom};
          DrawTextW(dc, L"\xE76C", 1, &chevron,
                    DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        }
      }

      if (popup.searchable) {
        RECT bar{0, 0, client.right, popup.header};
        FillSolid(dc, bar, ToColorRef(palette.background.rgb));
        COLORREF muted = Blend(palette.label, palette.background, 0.6f);
        SelectObject(dc, g_session->icons);
        SetTextColor(dc, muted);
        RECT glyph{inset, 0, inset + Px(kGutter), popup.header};
        DrawTextW(dc, L"\xE721", 1, &glyph,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(dc, g_session->font);
        RECT text{inset + Px(kGutter), 0, client.right - Px(kTrailing),
                  popup.header};
        bool empty = popup.filter.empty();
        const std::wstring &shown =
            empty ? std::wstring(L"Type to search") : popup.filter;
        SIZE extent{};
        if (!empty)
          GetTextExtentPoint32W(dc, popup.filter.c_str(),
                                static_cast<int>(popup.filter.size()), &extent);
        int textRight = std::min<int>(text.left + extent.cx, text.right);
        int mid = popup.header / 2;
        if (!empty && popup.selected) {
          RECT mark{text.left - Px(2), mid - Px(9), textRight + Px(2),
                    mid + Px(9)};
          FillRoundRect(dc, mark, static_cast<float>(Px(2)),
                        Blend(palette.accent, palette.background, 0.35f));
        }
        SetTextColor(dc, empty ? muted : ToColorRef(palette.label.rgb));
        DrawTextW(dc, shown.c_str(), static_cast<int>(shown.size()), &text,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX |
                      DT_END_ELLIPSIS);
        if (!empty && !popup.selected) {
          int caretX = std::min<int>(textRight + Px(1), text.right);
          RECT caret{caretX, mid - Px(8), caretX + Px(1), mid + Px(8)};
          FillSolid(dc, caret, ToColorRef(palette.accent.rgb));
        }
        RECT line{inset + Px(8), popup.header - 1, client.right - inset - Px(8),
                  popup.header};
        FillSolid(dc, line, Blend(palette.label, palette.background, 0.14f));
      }

      int strip = Px(14);
      SelectObject(dc, g_session->icons);
      SetTextColor(dc, Blend(palette.label, palette.background, 0.6f));
      if (popup.scroll > 0) {
        RECT top{0, popup.header, client.right, popup.header + strip};
        FillSolid(dc, top, ToColorRef(palette.background.rgb));
        DrawTextW(dc, L"\xE70E", 1, &top,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
      }
      if (popup.scroll + client.bottom < popup.content) {
        RECT bottom{0, client.bottom - strip, client.right, client.bottom};
        FillSolid(dc, bottom, ToColorRef(palette.background.rgb));
        DrawTextW(dc, L"\xE70D", 1, &bottom,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
      }
    }

    Popup *FindPopup(HWND hwnd)
    {
      if (!g_session)
        return nullptr;
      for (Popup &popup : g_session->stack)
        if (popup.hwnd == hwnd)
          return &popup;
      return nullptr;
    }

    size_t Depth(HWND hwnd)
    {
      for (size_t i = 0; i < g_session->stack.size(); ++i)
        if (g_session->stack[i].hwnd == hwnd)
          return i;
      return 0;
    }

    int ItemAt(const Popup &popup, int y)
    {
      if (y < popup.header)
        return -1;
      y += popup.scroll;
      for (size_t i = 0; i < popup.items.size(); ++i) {
        const Item &item = popup.items[i];
        if (y >= item.top && y < item.top + item.height)
          return static_cast<int>(i);
      }
      return -1;
    }

    void CloseAbove(size_t depth)
    {
      while (g_session->stack.size() > depth + 1) {
        DestroyWindow(g_session->stack.back().hwnd);
        g_session->stack.pop_back();
      }
    }

    void OpenPopup(HMENU menu, POINT at, MenuAnchor anchor, const RECT *parent);

    void OpenSubmenu(size_t depth, int index)
    {
      CloseAbove(depth);
      Popup &popup = g_session->stack[depth];
      const Item &item = popup.items[index];
      if (!item.sub || item.disabled)
        return;
      RECT parent = popup.rect;
      POINT at{parent.right - Px(2),
               parent.top + item.top - popup.scroll - Px(kPadding)};
      OpenPopup(item.sub, at, MenuAnchor::TopLeft, &parent);
    }

    void ScrollTo(Popup &popup, int scroll)
    {
      RECT client{};
      GetClientRect(popup.hwnd, &client);
      int limit = std::max(0, popup.content - static_cast<int>(client.bottom));
      scroll = std::clamp(scroll, 0, limit);
      if (scroll == popup.scroll)
        return;
      popup.scroll = scroll;
      InvalidateRect(popup.hwnd, nullptr, FALSE);
    }

    void EnsureVisible(Popup &popup, int index)
    {
      RECT client{};
      GetClientRect(popup.hwnd, &client);
      const Item &item = popup.items[index];
      int pad = Px(kPadding);
      if (item.top - pad - popup.header < popup.scroll)
        ScrollTo(popup, item.top - pad - popup.header);
      else if (item.top + item.height + pad > popup.scroll + client.bottom)
        ScrollTo(popup, item.top + item.height + pad - client.bottom);
    }

    void SetHover(size_t depth, int index, bool openSub)
    {
      Popup &popup = g_session->stack[depth];
      if (popup.hover != index) {
        popup.hover = index;
        InvalidateRect(popup.hwnd, nullptr, FALSE);
      }
      if (!openSub)
        return;
      if (index >= 0 && popup.items[index].sub)
        OpenSubmenu(depth, index);
      else
        CloseAbove(depth);
    }

    void Choose(size_t depth, int index)
    {
      if (index < 0)
        return;
      const Item &item = g_session->stack[depth].items[index];
      if (item.separator || item.disabled)
        return;
      if (item.sub) {
        OpenSubmenu(depth, index);
        return;
      }
      g_session->result = item.id;
      g_session->done = true;
    }

    void Step(size_t depth, int direction)
    {
      Popup &popup = g_session->stack[depth];
      int count = static_cast<int>(popup.items.size());
      int index = popup.hover;
      for (int tries = 0; tries < count; ++tries) {
        index = index < 0 ? (direction > 0 ? 0 : count - 1)
                          : (index + direction + count) % count;
        const Item &item = popup.items[index];
        if (!item.separator && !item.disabled) {
          EnsureVisible(popup, index);
          SetHover(depth, index, false);
          return;
        }
      }
    }

    bool Matches(const Item &item, const std::wstring &filter)
    {
      return FindStringOrdinal(FIND_FROMSTART, item.text.c_str(),
                               static_cast<int>(item.text.size()),
                               filter.c_str(), static_cast<int>(filter.size()),
                               TRUE) >= 0;
    }

    void ApplyFilter(size_t depth)
    {
      CloseAbove(depth);
      Popup &popup = g_session->stack[depth];
      popup.items.clear();
      for (const Item &item : popup.all) {
        if (popup.filter.empty())
          popup.items.push_back(item);
        else if (!item.separator && !item.sub && Matches(item, popup.filter))
          popup.items.push_back(item);
      }
      if (popup.items.empty()) {
        Item none;
        none.text = L"No matches";
        none.disabled = true;
        popup.items.push_back(none);
      }
      HDC screen = GetDC(nullptr);
      popup.content = Layout(popup, screen).cy;
      ReleaseDC(nullptr, screen);
      popup.scroll = 0;
      popup.selected = false;
      popup.hover = -1;
      if (!popup.filter.empty()) {
        for (size_t i = 0; i < popup.items.size(); ++i) {
          if (!popup.items[i].disabled) {
            popup.hover = static_cast<int>(i);
            break;
          }
        }
      }
      InvalidateRect(popup.hwnd, nullptr, FALSE);
    }

    int SearchTarget()
    {
      for (size_t depth = g_session->stack.size(); depth-- > 0;)
        if (g_session->stack[depth].searchable)
          return static_cast<int>(depth);
      return -1;
    }

    LRESULT CALLBACK MenuProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
    {
      switch (msg) {
      case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
      case WM_ERASEBKGND:
        return 1;
      case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        if (Popup *popup = FindPopup(hwnd))
          Paint(*popup, dc);
        EndPaint(hwnd, &ps);
        return 0;
      }
      case WM_MOUSEMOVE: {
        Popup *popup = FindPopup(hwnd);
        if (!popup)
          break;
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, hwnd};
        TrackMouseEvent(&track);
        POINT cursor{};
        GetCursorPos(&cursor);
        int slop = Px(4);
        if (std::abs(cursor.x - g_session->opened.x) > slop ||
            std::abs(cursor.y - g_session->opened.y) > slop)
          g_session->armed = true;
        int index = ItemAt(*popup, static_cast<short>(HIWORD(lp)));
        if (index >= 0 && popup->items[index].separator)
          index = -1;
        if (index != popup->hover)
          SetHover(Depth(hwnd), index, true);
        return 0;
      }
      case WM_MOUSELEAVE: {
        Popup *popup = FindPopup(hwnd);
        if (popup && Depth(hwnd) + 1 == g_session->stack.size() &&
            popup->hover >= 0 && !popup->items[popup->hover].sub) {
          popup->hover = -1;
          InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
      }
      case WM_LBUTTONUP:
      case WM_RBUTTONUP: {
        Popup *popup = FindPopup(hwnd);
        if (popup && g_session->armed)
          Choose(Depth(hwnd), ItemAt(*popup, static_cast<short>(HIWORD(lp))));
        return 0;
      }
      case WM_LBUTTONDOWN:
      case WM_RBUTTONDOWN:
        if (g_session)
          g_session->armed = true;
        return 0;
      }
      return DefWindowProcW(hwnd, msg, wp, lp);
    }

    void RegisterMenuClass()
    {
      static bool registered = false;
      if (registered)
        return;
      registered = true;
      WNDCLASSW wc{};
      wc.style = CS_DROPSHADOW;
      wc.lpfnWndProc = MenuProc;
      wc.hInstance = GetModuleHandleW(nullptr);
      wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
      wc.lpszClassName = kClassName;
      RegisterClassW(&wc);
    }

    void OpenPopup(HMENU menu, POINT at, MenuAnchor anchor, const RECT *parent)
    {
      Popup popup;
      popup.all = ReadItems(menu);
      popup.items = popup.all;
      size_t choices = std::ranges::count_if(
          popup.all, [](const Item &item) { return !item.separator; });
      popup.searchable = choices > kSearchThreshold;
      popup.header = popup.searchable ? Px(kRowHeight) : 0;
      HDC screen = GetDC(nullptr);
      SIZE size = Layout(popup, screen);
      ReleaseDC(nullptr, screen);
      popup.content = size.cy;

      MONITORINFO monitor{sizeof(monitor)};
      GetMonitorInfoW(MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST), &monitor);
      RECT work = monitor.rcWork;
      int below = work.bottom - at.y;
      int above = at.y - work.top;
      bool down = anchor == MenuAnchor::TopLeft;
      if (!parent && size.cy > (down ? below : above))
        down = below >= above;
      int room = parent ? work.bottom - work.top : (down ? below : above);
      size.cy = std::min<int>({size.cy, room, Px(kMaxHeight)});
      int x = at.x;
      int y = down ? at.y : at.y - size.cy;
      if (x + size.cx > work.right)
        x = parent ? parent->left - size.cx + Px(2) : work.right - size.cx;
      if (y + size.cy > work.bottom)
        y = std::max<int>(work.top, work.bottom - size.cy);
      x = std::max<int>(x, work.left);
      y = std::max<int>(y, work.top);
      popup.rect = RECT{x, y, x + size.cx, y + size.cy};

      HWND owner = g_session->stack.empty() ? g_session->owner
                                            : g_session->stack[0].hwnd;
      popup.hwnd =
          CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
                          kClassName, L"", WS_POPUP, x, y, size.cx, size.cy,
                          owner, nullptr, GetModuleHandleW(nullptr), nullptr);
      if (!popup.hwnd)
        return;
      const Palette &palette = *g_session->palette;
      COLORREF border = Blend(palette.label, palette.background, 0.2f);
      DwmSetWindowAttribute(popup.hwnd, DWMWA_BORDER_COLOR, &border,
                            sizeof(border));
      DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_ROUND;
      DwmSetWindowAttribute(popup.hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corner,
                            sizeof(corner));
      g_session->stack.push_back(std::move(popup));
      ShowWindow(g_session->stack.back().hwnd, SW_SHOWNOACTIVATE);
    }

    bool InsideAny(POINT p)
    {
      for (const Popup &popup : g_session->stack)
        if (PtInRect(&popup.rect, p))
          return true;
      return false;
    }

    void HandleKey(WPARAM key)
    {
      size_t depth = g_session->stack.size() - 1;
      Popup &popup = g_session->stack[depth];
      int target = SearchTarget();
      bool filtering = target >= 0 && !g_session->stack[target].filter.empty();
      switch (key) {
      case VK_BACK:
        if (filtering) {
          Popup &search = g_session->stack[target];
          if (search.selected || GetKeyState(VK_CONTROL) < 0)
            search.filter.clear();
          else
            search.filter.pop_back();
          ApplyFilter(static_cast<size_t>(target));
        }
        break;
      case VK_ESCAPE:
        if (filtering) {
          g_session->stack[target].filter.clear();
          ApplyFilter(static_cast<size_t>(target));
        } else if (depth == 0)
          g_session->done = true;
        else
          CloseAbove(depth - 1);
        break;
      case VK_DOWN:
        Step(depth, 1);
        break;
      case VK_UP:
        Step(depth, -1);
        break;
      case VK_RIGHT:
        if (popup.hover >= 0 && popup.items[popup.hover].sub) {
          OpenSubmenu(depth, popup.hover);
          if (g_session->stack.size() > depth + 1)
            Step(depth + 1, 1);
        }
        break;
      case VK_LEFT:
        if (depth > 0)
          CloseAbove(depth - 1);
        break;
      case VK_SPACE:
        if (filtering)
          break;
        [[fallthrough]];
      case VK_RETURN:
        Choose(depth, popup.hover);
        if (!g_session->done && g_session->stack.size() > depth + 1)
          Step(depth + 1, 1);
        break;
      }
    }

  }

  UINT ShowPopupMenu(HWND owner, HMENU menu, POINT at, MenuAnchor anchor,
                     const Palette &palette, const RECT *button)
  {
    if (g_session)
      return 0;
    RegisterMenuClass();
    Session session;
    session.palette = &palette;
    session.owner = owner;
    session.scale = GetDpiForWindow(owner) / 96.0f;
    if (session.scale <= 0.0f)
      session.scale = 1.0f;
    g_session = &session;
    session.font = CreateUiFont(Px(13));
    session.icons = CreateFaceFont(L"Segoe Fluent Icons", Px(12));

    GetCursorPos(&session.opened);
    HWND foreground = GetForegroundWindow();
    OpenPopup(menu, at, anchor, nullptr);

    MSG msg{};
    MSG replay{};
    bool quit = false;
    while (!session.done && !session.stack.empty()) {
      if (GetForegroundWindow() != foreground)
        break;
      if (!PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 50, QS_ALLINPUT);
        continue;
      }
      if (msg.message == WM_QUIT) {
        quit = true;
        break;
      }
      bool ours = FindPopup(msg.hwnd) != nullptr;
      switch (msg.message) {
      case WM_LBUTTONDOWN:
      case WM_RBUTTONDOWN:
      case WM_MBUTTONDOWN:
      case WM_LBUTTONDBLCLK:
      case WM_RBUTTONDBLCLK:
      case WM_NCLBUTTONDOWN:
      case WM_NCRBUTTONDOWN:
      case WM_NCLBUTTONDBLCLK:
        if (!ours) {
          POINT p{};
          GetCursorPos(&p);
          if (!InsideAny(p)) {
            session.done = true;
            if (!button || !PtInRect(button, p))
              replay = msg;
            continue;
          }
        }
        break;
      case WM_MOUSEWHEEL: {
        POINT p{GET_X_LPARAM(msg.lParam), GET_Y_LPARAM(msg.lParam)};
        for (size_t depth = 0; depth < session.stack.size(); ++depth) {
          Popup &popup = session.stack[depth];
          if (!PtInRect(&popup.rect, p))
            continue;
          int notches = GET_WHEEL_DELTA_WPARAM(msg.wParam) / WHEEL_DELTA;
          int before = popup.scroll;
          ScrollTo(popup, popup.scroll - notches * Px(kRowHeight) * 3);
          if (popup.scroll != before) {
            CloseAbove(depth);
            int index = ItemAt(session.stack[depth], p.y - popup.rect.top);
            if (index >= 0 && session.stack[depth].items[index].separator)
              index = -1;
            SetHover(depth, index, false);
          }
          break;
        }
        continue;
      }
      case WM_KEYDOWN:
      case WM_SYSKEYDOWN:
        TranslateMessage(&msg);
        HandleKey(msg.wParam);
        continue;
      case WM_CHAR: {
        constexpr wchar_t kCtrlA = 0x01;
        constexpr wchar_t kCtrlBackspace = 0x7F;
        int target = SearchTarget();
        wchar_t c = static_cast<wchar_t>(msg.wParam);
        if (target >= 0 && c == kCtrlA) {
          Popup &popup = session.stack[target];
          if (!popup.filter.empty()) {
            popup.selected = true;
            InvalidateRect(popup.hwnd, nullptr, FALSE);
          }
        } else if (target >= 0 && c >= L' ' && c != kCtrlBackspace) {
          Popup &popup = session.stack[target];
          if (popup.selected)
            popup.filter.clear();
          bool leadingSpace = c == L' ' && popup.filter.empty();
          if (!leadingSpace && popup.filter.size() < kMaxFilterLength) {
            popup.filter += c;
            ApplyFilter(static_cast<size_t>(target));
          }
        }
        continue;
      }
      case WM_SYSCHAR:
      case WM_KEYUP:
      case WM_SYSKEYUP:
        continue;
      }
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }

    MSG stray{};
    while (PeekMessageW(&stray, nullptr, WM_CHAR, WM_CHAR, PM_REMOVE)) {
    }
    for (auto it = session.stack.rbegin(); it != session.stack.rend(); ++it)
      DestroyWindow(it->hwnd);
    session.stack.clear();
    DeleteObject(session.font);
    DeleteObject(session.icons);
    g_session = nullptr;
    if (replay.hwnd && IsWindow(replay.hwnd))
      PostMessageW(replay.hwnd, replay.message, replay.wParam, replay.lParam);
    if (quit)
      PostQuitMessage(static_cast<int>(msg.wParam));
    return session.done ? session.result : 0;
  }

}
