#include "app/App.h"

namespace
{

  struct AboutLink {
    const wchar_t *prefix;
    const wchar_t *text;
    const wchar_t *url;
    RECT hit;
  };

  struct AboutWindow {
    HWND window = nullptr;
    float scale = 1.0f;
    HFONT title = nullptr;
    HFONT body = nullptr;
    HICON icon = nullptr;
    bool done = false;
    int hovered = -1;
    AboutLink links[3] = {
        {L"",
         L"github.com/erorndev/apogui",
         L"https://github.com/erorndev/apogui",
         {}},
        {L"Audio processing by ",
         L"Equalizer APO",
         L"https://sourceforge.net/projects/equalizerapo/",
         {}},
        {L"Headphone data from ",
         L"AutoEQ",
         L"https://github.com/jaakkopasanen/AutoEq",
         {}},
    };
  };

  AboutWindow *g_about = nullptr;

  void PaintAbout(AboutWindow &a, HDC target)
  {
    RECT client;
    GetClientRect(a.window, &client);
    apo::OffscreenDc offscreen(target, client);
    HDC dc = offscreen.Get();
    apo::FillSolid(dc, client, ToColorRef(g_app.palette.background.rgb));
    auto px = [&](int dips) { return static_cast<int>(dips * a.scale); };
    SetBkMode(dc, TRANSPARENT);

    int x = px(24), y = px(24);
    DrawIconEx(dc, x, y, a.icon, px(48), px(48), 0, nullptr, DI_NORMAL);
    int textX = x + px(64);
    SelectObject(dc, a.title);
    SetTextColor(dc, ToColorRef(g_app.palette.label.rgb));
    RECT line{textX, y + px(2), client.right - px(24), y + px(28)};
    DrawTextW(dc, L"ApoGUI", -1, &line, DT_LEFT | DT_SINGLELINE);
    SelectObject(dc, a.body);
    SetTextColor(dc, ToColorRef(g_app.palette.secondaryLabel.rgb));
    line = {textX, y + px(30), client.right - px(24), y + px(50)};
    DrawTextW(dc, L"Version " APOGUI_VERSION_W, -1, &line,
              DT_LEFT | DT_SINGLELINE);

    y += px(76);
    SetTextColor(dc, ToColorRef(g_app.palette.label.rgb));
    line = {x, y, client.right - px(24), y + px(20)};
    DrawTextW(dc, L"A modern interface for Equalizer APO.", -1, &line,
              DT_LEFT | DT_SINGLELINE);
    y += px(32);
    for (int i = 0; i < 3; ++i) {
      AboutLink &link = a.links[i];
      SIZE prefix{}, text{};
      GetTextExtentPoint32W(dc, link.prefix,
                            static_cast<int>(wcslen(link.prefix)), &prefix);
      GetTextExtentPoint32W(dc, link.text, static_cast<int>(wcslen(link.text)),
                            &text);
      SetTextColor(dc, ToColorRef(g_app.palette.secondaryLabel.rgb));
      TextOutW(dc, x, y, link.prefix, static_cast<int>(wcslen(link.prefix)));
      link.hit = {x + prefix.cx, y, x + prefix.cx + text.cx, y + text.cy};
      SetTextColor(dc, ToColorRef(g_app.palette.accent.rgb));
      TextOutW(dc, link.hit.left, y, link.text,
               static_cast<int>(wcslen(link.text)));
      if (a.hovered == i) {
        RECT underline{link.hit.left, link.hit.bottom - px(1), link.hit.right,
                       link.hit.bottom};
        apo::FillSolid(dc, underline, ToColorRef(g_app.palette.accent.rgb));
      }
      y += px(26);
    }
  }

  LRESULT CALLBACK AboutProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
  {
    AboutWindow *a = g_about;
    switch (msg) {
    case WM_ERASEBKGND:
      return 1;
    case WM_PAINT: {
      PAINTSTRUCT ps;
      HDC dc = BeginPaint(hwnd, &ps);
      if (a)
        PaintAbout(*a, dc);
      EndPaint(hwnd, &ps);
      return 0;
    }
    case WM_MOUSEMOVE:
      if (a) {
        POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int hovered = -1;
        for (int i = 0; i < 3; ++i) {
          if (PtInRect(&a->links[i].hit, p))
            hovered = i;
        }
        if (hovered != a->hovered) {
          a->hovered = hovered;
          InvalidateRect(hwnd, nullptr, FALSE);
        }
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&track);
      }
      return 0;
    case WM_MOUSELEAVE:
      if (a && a->hovered != -1) {
        a->hovered = -1;
        InvalidateRect(hwnd, nullptr, FALSE);
      }
      return 0;
    case WM_SETCURSOR:
      if (a && a->hovered != -1 && LOWORD(lp) == HTCLIENT) {
        SetCursor(LoadCursorW(nullptr, IDC_HAND));
        return TRUE;
      }
      break;
    case WM_LBUTTONUP:
      if (a && a->hovered != -1)
        ShellExecuteW(nullptr, L"open", a->links[a->hovered].url, nullptr,
                      nullptr, SW_SHOWNORMAL);
      return 0;
    case WM_KEYDOWN:
      if (a && (wp == VK_ESCAPE || wp == VK_RETURN))
        a->done = true;
      return 0;
    case WM_CLOSE:
      if (a)
        a->done = true;
      return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
  }

}

void ShowAbout(HWND owner)
{
  HINSTANCE instance = GetModuleHandleW(nullptr);
  WNDCLASSW wc{};
  wc.lpfnWndProc = AboutProc;
  wc.hInstance = instance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpszClassName = L"ApoGUI.About";
  RegisterClassW(&wc);

  AboutWindow a;
  UINT dpi = GetDpiForWindow(owner);
  a.scale = dpi / 96.0f;
  auto px = [&](int dips) { return static_cast<int>(dips * a.scale); };
  RECT ownerRect{};
  GetWindowRect(owner, &ownerRect);
  RECT frame{0, 0, px(380), px(232)};
  AdjustWindowRectExForDpi(&frame, WS_CAPTION | WS_SYSMENU, FALSE,
                           WS_EX_DLGMODALFRAME, dpi);
  int width = frame.right - frame.left, height = frame.bottom - frame.top;
  a.window = CreateWindowExW(WS_EX_DLGMODALFRAME, wc.lpszClassName,
                             L"About ApoGUI", WS_CAPTION | WS_SYSMENU,
                             (ownerRect.left + ownerRect.right - width) / 2,
                             (ownerRect.top + ownerRect.bottom - height) / 2,
                             width, height, owner, nullptr, instance, nullptr);
  if (!a.window)
    return;
  apo::ApplyWindowAppearance(a.window, g_app.palette);
  a.title = apo::CreateUiFont(px(20));
  a.body = apo::CreateUiFont(px(14));
  a.icon = static_cast<HICON>(
      LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, px(48), px(48), 0));
  g_about = &a;
  EnableWindow(owner, FALSE);
  ShowWindow(a.window, SW_SHOW);

  MSG msg{};
  while (!a.done && GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  if (msg.message == WM_QUIT)
    PostQuitMessage(static_cast<int>(msg.wParam));
  g_about = nullptr;
  EnableWindow(owner, TRUE);
  DestroyWindow(a.window);
  SetForegroundWindow(owner);
  DeleteObject(a.title);
  DeleteObject(a.body);
  if (a.icon)
    DestroyIcon(a.icon);
}
