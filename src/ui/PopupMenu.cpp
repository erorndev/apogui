#include "ui/PopupMenu.h"

#include <d2d1.h>
#include <dwmapi.h>
#include <wrl/client.h>

#include <algorithm>
#include <string>
#include <vector>

namespace apo {
namespace {

constexpr wchar_t kClassName[] = L"ApoGUI.Menu";
constexpr int kInterResource = 2;
constexpr int kPadding = 4;
constexpr int kRowHeight = 30;
constexpr int kSeparatorHeight = 9;
constexpr int kGutter = 32;
constexpr int kTrailing = 16;
constexpr int kShortcutGap = 32;
constexpr int kChevronWidth = 20;
constexpr int kMinWidth = 160;
constexpr int kRadius = 4;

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
  std::vector<Item> items;
  int hover = -1;
  RECT rect{};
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
};

Session *g_session = nullptr;

COLORREF Ref(uint32_t rgb) {
  return RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
}

COLORREF Mix(Color over, Color under, float alpha) {
  auto channel = [&](int shift) {
    float a = static_cast<float>((over.rgb >> shift) & 0xFF);
    float b = static_cast<float>((under.rgb >> shift) & 0xFF);
    return static_cast<BYTE>(a * alpha + b * (1.0f - alpha));
  };
  return RGB(channel(16), channel(8), channel(0));
}

int Px(int dips) { return static_cast<int>(dips * g_session->scale + 0.5f); }

void EnsureInterLoaded() {
  static bool loaded = false;
  if (loaded)
    return;
  loaded = true;
  HMODULE module = GetModuleHandleW(nullptr);
  HRSRC resource =
      FindResourceW(module, MAKEINTRESOURCEW(kInterResource), RT_RCDATA);
  HGLOBAL handle = resource ? LoadResource(module, resource) : nullptr;
  void *data = handle ? LockResource(handle) : nullptr;
  if (!data)
    return;
  DWORD count = 0;
  AddFontMemResourceEx(data, SizeofResource(module, resource), nullptr,
                       &count);
}

HFONT MakeFont(const wchar_t *face, int size) {
  LOGFONTW font{};
  font.lfHeight = -Px(size);
  font.lfQuality = CLEARTYPE_QUALITY;
  font.lfCharSet = DEFAULT_CHARSET;
  wcscpy_s(font.lfFaceName, face);
  return CreateFontIndirectW(&font);
}

HFONT MakeTextFont() {
  EnsureInterLoaded();
  for (const wchar_t *face :
       {L"Inter Variable Text", L"Inter Variable", L"Inter", L"Segoe UI"}) {
    HFONT font = MakeFont(face, 13);
    HDC dc = GetDC(nullptr);
    HGDIOBJ old = SelectObject(dc, font);
    wchar_t actual[LF_FACESIZE]{};
    GetTextFaceW(dc, LF_FACESIZE, actual);
    SelectObject(dc, old);
    ReleaseDC(nullptr, dc);
    if (_wcsicmp(actual, face) == 0)
      return font;
    DeleteObject(font);
  }
  return MakeFont(L"Segoe UI", 13);
}

std::vector<Item> ReadItems(HMENU menu) {
  std::vector<Item> items;
  int count = GetMenuItemCount(menu);
  for (int i = 0; i < count; ++i) {
    wchar_t buffer[256]{};
    MENUITEMINFOW info{sizeof(info)};
    info.fMask = MIIM_FTYPE | MIIM_STATE | MIIM_ID | MIIM_SUBMENU | MIIM_STRING;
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

SIZE Layout(Popup &popup, HDC dc) {
  SelectObject(dc, g_session->font);
  int textWidth = 0, shortcutWidth = 0, y = Px(kPadding);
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

void Paint(Popup &popup, HDC target) {
  const Palette &palette = *g_session->palette;
  RECT client{};
  GetClientRect(popup.hwnd, &client);
  HDC dc = CreateCompatibleDC(target);
  HBITMAP bitmap = CreateCompatibleBitmap(target, client.right, client.bottom);
  HGDIOBJ oldBitmap = SelectObject(dc, bitmap);

  HBRUSH background = CreateSolidBrush(Ref(palette.background.rgb));
  FillRect(dc, &client, background);
  DeleteObject(background);
  SetBkMode(dc, TRANSPARENT);

  int inset = Px(kPadding);
  for (size_t i = 0; i < popup.items.size(); ++i) {
    const Item &item = popup.items[i];
    RECT row{inset, item.top, client.right - inset, item.top + item.height};
    if (item.separator) {
      int mid = (row.top + row.bottom) / 2;
      RECT line{row.left + Px(8), mid, row.right - Px(8), mid + 1};
      HBRUSH brush =
          CreateSolidBrush(Mix(palette.label, palette.background, 0.14f));
      FillRect(dc, &line, brush);
      DeleteObject(brush);
      continue;
    }
    if (static_cast<int>(i) == popup.hover && !item.disabled)
      FillRoundRect(dc, row, static_cast<float>(Px(kRadius)),
                    Mix(palette.label, palette.background, 0.09f));
    COLORREF ink = item.disabled
                       ? Mix(palette.label, palette.background, 0.38f)
                       : Ref(palette.label.rgb);
    if (item.checked) {
      SelectObject(dc, g_session->icons);
      SetTextColor(dc, item.disabled ? ink : Ref(palette.accent.rgb));
      RECT check{row.left, row.top, row.left + Px(kGutter), row.bottom};
      DrawTextW(dc, L"\xE73E", 1, &check,
                DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    SelectObject(dc, g_session->font);
    SetTextColor(dc, ink);
    RECT text{row.left + Px(kGutter), row.top, row.right - Px(kTrailing),
              row.bottom};
    DrawTextW(dc, item.text.c_str(), static_cast<int>(item.text.size()), &text,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX |
                  DT_END_ELLIPSIS);
    if (!item.shortcut.empty()) {
      SetTextColor(dc, item.disabled
                           ? ink
                           : Mix(palette.label, palette.background, 0.6f));
      DrawTextW(dc, item.shortcut.c_str(),
                static_cast<int>(item.shortcut.size()), &text,
                DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    if (item.sub) {
      SelectObject(dc, g_session->icons);
      SetTextColor(dc, Mix(palette.label, palette.background, 0.6f));
      RECT chevron{row.right - Px(kChevronWidth) - Px(4), row.top,
                   row.right - Px(4), row.bottom};
      DrawTextW(dc, L"\xE76C", 1, &chevron,
                DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
  }

  BitBlt(target, 0, 0, client.right, client.bottom, dc, 0, 0, SRCCOPY);
  SelectObject(dc, oldBitmap);
  DeleteObject(bitmap);
  DeleteDC(dc);
}

Popup *FindPopup(HWND hwnd) {
  if (!g_session)
    return nullptr;
  for (Popup &popup : g_session->stack)
    if (popup.hwnd == hwnd)
      return &popup;
  return nullptr;
}

size_t Depth(HWND hwnd) {
  for (size_t i = 0; i < g_session->stack.size(); ++i)
    if (g_session->stack[i].hwnd == hwnd)
      return i;
  return 0;
}

int ItemAt(const Popup &popup, int y) {
  for (size_t i = 0; i < popup.items.size(); ++i) {
    const Item &item = popup.items[i];
    if (y >= item.top && y < item.top + item.height)
      return static_cast<int>(i);
  }
  return -1;
}

void CloseAbove(size_t depth) {
  while (g_session->stack.size() > depth + 1) {
    DestroyWindow(g_session->stack.back().hwnd);
    g_session->stack.pop_back();
  }
}

void OpenPopup(HMENU menu, POINT at, MenuAnchor anchor, const RECT *parent);

void OpenSubmenu(size_t depth, int index) {
  CloseAbove(depth);
  Popup &popup = g_session->stack[depth];
  const Item &item = popup.items[index];
  if (!item.sub || item.disabled)
    return;
  RECT parent = popup.rect;
  POINT at{parent.right - Px(2), parent.top + item.top - Px(kPadding)};
  OpenPopup(item.sub, at, MenuAnchor::TopLeft, &parent);
}

void SetHover(size_t depth, int index, bool openSub) {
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

void Choose(size_t depth, int index) {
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

void Step(size_t depth, int direction) {
  Popup &popup = g_session->stack[depth];
  int count = static_cast<int>(popup.items.size());
  int index = popup.hover;
  for (int tries = 0; tries < count; ++tries) {
    index = index < 0 ? (direction > 0 ? 0 : count - 1)
                      : (index + direction + count) % count;
    const Item &item = popup.items[index];
    if (!item.separator && !item.disabled) {
      SetHover(depth, index, false);
      return;
    }
  }
}

LRESULT CALLBACK MenuProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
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
    if (popup)
      Choose(Depth(hwnd), ItemAt(*popup, static_cast<short>(HIWORD(lp))));
    return 0;
  }
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

void RegisterMenuClass() {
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

void OpenPopup(HMENU menu, POINT at, MenuAnchor anchor, const RECT *parent) {
  Popup popup;
  popup.items = ReadItems(menu);
  HDC screen = GetDC(nullptr);
  SIZE size = Layout(popup, screen);
  ReleaseDC(nullptr, screen);

  MONITORINFO monitor{sizeof(monitor)};
  GetMonitorInfoW(MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST), &monitor);
  RECT work = monitor.rcWork;
  int x = at.x;
  int y = anchor == MenuAnchor::BottomLeft ? at.y - size.cy : at.y;
  if (x + size.cx > work.right)
    x = parent ? parent->left - size.cx + Px(2) : work.right - size.cx;
  if (y + size.cy > work.bottom)
    y = std::max<int>(work.top, work.bottom - size.cy);
  x = std::max<int>(x, work.left);
  y = std::max<int>(y, work.top);
  popup.rect = RECT{x, y, x + size.cx, y + size.cy};

  HWND owner = g_session->stack.empty() ? g_session->owner
                                         : g_session->stack[0].hwnd;
  popup.hwnd = CreateWindowExW(
      WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, kClassName, L"",
      WS_POPUP, x, y, size.cx, size.cy, owner, nullptr,
      GetModuleHandleW(nullptr), nullptr);
  if (!popup.hwnd)
    return;
  const Palette &palette = *g_session->palette;
  COLORREF border = Mix(palette.label, palette.background, 0.2f);
  DwmSetWindowAttribute(popup.hwnd, DWMWA_BORDER_COLOR, &border,
                        sizeof(border));
  DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_ROUND;
  DwmSetWindowAttribute(popup.hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corner,
                        sizeof(corner));
  g_session->stack.push_back(std::move(popup));
  ShowWindow(g_session->stack.back().hwnd, SW_SHOWNOACTIVATE);
}

bool InsideAny(POINT p) {
  for (const Popup &popup : g_session->stack)
    if (PtInRect(&popup.rect, p))
      return true;
  return false;
}

void HandleKey(WPARAM key) {
  size_t depth = g_session->stack.size() - 1;
  Popup &popup = g_session->stack[depth];
  switch (key) {
  case VK_ESCAPE:
    if (depth == 0)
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
      Step(depth + 1, 1);
    }
    break;
  case VK_LEFT:
    if (depth > 0)
      CloseAbove(depth - 1);
    break;
  case VK_RETURN:
  case VK_SPACE:
    Choose(depth, popup.hover);
    if (!g_session->done && g_session->stack.size() > depth + 1)
      Step(depth + 1, 1);
    break;
  }
}

}

HFONT CreateUiFont(int pixelHeight) {
  EnsureInterLoaded();
  for (const wchar_t *face :
       {L"Inter Variable Text", L"Inter Variable", L"Inter", L"Segoe UI"}) {
    LOGFONTW font{};
    font.lfHeight = -pixelHeight;
    font.lfQuality = CLEARTYPE_QUALITY;
    font.lfCharSet = DEFAULT_CHARSET;
    wcscpy_s(font.lfFaceName, face);
    HFONT handle = CreateFontIndirectW(&font);
    HDC dc = GetDC(nullptr);
    HGDIOBJ old = SelectObject(dc, handle);
    wchar_t actual[LF_FACESIZE]{};
    GetTextFaceW(dc, LF_FACESIZE, actual);
    SelectObject(dc, old);
    ReleaseDC(nullptr, dc);
    if (_wcsicmp(actual, face) == 0)
      return handle;
    DeleteObject(handle);
  }
  return nullptr;
}

void FillRoundRect(HDC dc, const RECT &rect, float radius, COLORREF color) {
  using Microsoft::WRL::ComPtr;
  static ComPtr<ID2D1Factory> factory;
  static ComPtr<ID2D1DCRenderTarget> target;
  if (!target) {
    if (!factory && FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,
                                             factory.GetAddressOf())))
      return;
    D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,
                          D2D1_ALPHA_MODE_IGNORE),
        96.0f, 96.0f);
    if (FAILED(factory->CreateDCRenderTarget(&props, &target)))
      return;
  }
  if (FAILED(target->BindDC(dc, &rect)))
    return;
  ComPtr<ID2D1SolidColorBrush> brush;
  target->BeginDraw();
  target->CreateSolidColorBrush(
      D2D1::ColorF(GetRValue(color) / 255.0f, GetGValue(color) / 255.0f,
                   GetBValue(color) / 255.0f),
      &brush);
  float w = static_cast<float>(rect.right - rect.left);
  float h = static_cast<float>(rect.bottom - rect.top);
  if (brush)
    target->FillRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(0, 0, w, h), radius, radius),
        brush.Get());
  if (target->EndDraw() == D2DERR_RECREATE_TARGET)
    target.Reset();
}

UINT ShowPopupMenu(HWND owner, HMENU menu, POINT at, MenuAnchor anchor,
                   const Palette &palette) {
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
  session.font = MakeTextFont();
  session.icons = MakeFont(L"Segoe Fluent Icons", 12);

  HWND foreground = GetForegroundWindow();
  OpenPopup(menu, at, anchor, nullptr);

  MSG msg{};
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
    case WM_NCLBUTTONDOWN:
    case WM_NCRBUTTONDOWN:
      if (!ours) {
        POINT p{};
        GetCursorPos(&p);
        if (!InsideAny(p)) {
          session.done = true;
          continue;
        }
      }
      break;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
      HandleKey(msg.wParam);
      continue;
    case WM_CHAR:
    case WM_SYSCHAR:
    case WM_KEYUP:
    case WM_SYSKEYUP:
      continue;
    }
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }

  for (auto it = session.stack.rbegin(); it != session.stack.rend(); ++it)
    DestroyWindow(it->hwnd);
  session.stack.clear();
  DeleteObject(session.font);
  DeleteObject(session.icons);
  g_session = nullptr;
  if (quit)
    PostQuitMessage(static_cast<int>(msg.wParam));
  return session.done ? session.result : 0;
}

}
