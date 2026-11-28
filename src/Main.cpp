#include "core/ApoInstall.h"
#include "core/ConfigFile.h"
#include "core/FirstRun.h"
#include "core/Profile.h"
#include "ui/Appearance.h"
#include "ui/MainView.h"
#include "ui/Renderer.h"
#include "ui/Text.h"
#include "ui/TitleBar.h"

#include <windows.h>
#include <shellapi.h>
#include <windowsx.h>

#include <cwchar>

#include <filesystem>
#include <memory>
#include <string>

namespace {

std::filesystem::path g_profileArg;

std::wstring Widen(const std::string &s) {
  int size = MultiByteToWideChar(CP_ACP, 0, s.data(),
                                 static_cast<int>(s.size()), nullptr, 0);
  std::wstring out(size, L'\0');
  MultiByteToWideChar(CP_ACP, 0, s.data(), static_cast<int>(s.size()),
                      out.data(), size);
  return out;
}

void OfferFirstTimeSetup(HWND hwnd, const std::filesystem::path &dir) {
  std::wstring prompt =
      L"ApoGUI will import your current Equalizer APO settings into "
      L"apogui.yaml and point config.txt to apogui.txt.\n\n"
      L"Your current config.txt is saved as config.txt.apogui-backup, and "
      L"files like peace.txt are left untouched.\n\nContinue?";
  if (MessageBoxW(hwnd, prompt.c_str(), L"ApoGUI",
                  MB_YESNO | MB_ICONQUESTION) != IDYES)
    return;

  if (auto error = apo::RunFirstTimeSetup(dir))
    MessageBoxW(hwnd, Widen(*error).c_str(), L"ApoGUI",
                MB_OK | MB_ICONWARNING);
}

constexpr UINT_PTR kSaveTimer = 1;
constexpr UINT kSaveDelayMs = 300;

std::filesystem::path g_profilePath;

std::unique_ptr<apo::MainView> CreateView(HWND hwnd) {
  std::filesystem::path path = g_profileArg;
  if (path.empty()) {
    auto dir = apo::FindConfigDirectory();
    if (!dir)
      return std::make_unique<apo::MainView>(apo::Profile{},
                                             L"Equalizer APO not found");
    path = *dir / apo::kProfileFile;
    if (!std::filesystem::exists(path))
      OfferFirstTimeSetup(hwnd, *dir);
  }

  if (!std::filesystem::exists(path))
    return std::make_unique<apo::MainView>(
        apo::Profile{}, L"No profile yet. Your Equalizer APO settings "
                        L"weren't imported.");

  auto profile = apo::LoadProfile(path);
  if (!profile)
    return std::make_unique<apo::MainView>(
        apo::Profile{},
        L"apogui.yaml couldn't be read. Check the file for errors.");

  g_profilePath = path;
  return std::make_unique<apo::MainView>(std::move(*profile), L"");
}

apo::Renderer g_renderer;
apo::Text g_text;
std::unique_ptr<apo::MainView> g_view;
apo::TitleBar g_titleBar;
apo::Palette g_palette;

void SaveNow() {
  if (g_profilePath.empty())
    return;
  const apo::Profile &profile = g_view->GetProfile();
  std::filesystem::path apoFile = g_profilePath.parent_path() / apo::kApoFile;
  bool saved = apo::SaveProfile(g_profilePath, profile) &&
               apo::SaveConfig(apoFile, apo::ToApoConfig(profile));
  g_view->SetMessage(saved ? L""
                           : L"Couldn't save. Check that the Equalizer APO "
                             L"config folder is writable.");
}

void AfterInput(HWND hwnd, bool redraw) {
  if (g_view->TakeEdited())
    SetTimer(hwnd, kSaveTimer, kSaveDelayMs, nullptr);
  if (redraw)
    InvalidateRect(hwnd, nullptr, FALSE);
}

float ToDips(int pixels) {
  return pixels * 96.0f / g_renderer.Dpi();
}

float ViewY(int pixels) {
  return ToDips(pixels) - apo::theme::kTitleBarHeight;
}

void ApplyAppearance(HWND hwnd) {
  g_palette = apo::SystemPalette();
  g_view->SetPalette(g_palette);
  apo::ApplyWindowAppearance(hwnd, g_palette);
}

int ResizeBorder(HWND hwnd) {
  UINT dpi = GetDpiForWindow(hwnd);
  return GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) +
         GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
}

float ClientWidthDips(HWND hwnd) {
  RECT r;
  GetClientRect(hwnd, &r);
  return ToDips(r.right - r.left);
}

apo::CaptionButton CaptionAt(HWND hwnd, LPARAM lp) {
  POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
  ScreenToClient(hwnd, &p);
  return g_titleBar.ButtonAt(ToDips(p.x), ToDips(p.y), ClientWidthDips(hwnd));
}

LRESULT HitTest(HWND hwnd, LPARAM lp) {
  POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
  ScreenToClient(hwnd, &p);
  if (!IsZoomed(hwnd) && p.y >= 0 && p.y < ResizeBorder(hwnd))
    return HTTOP;
  if (ToDips(p.y) >= apo::theme::kTitleBarHeight)
    return HTCLIENT;
  switch (g_titleBar.ButtonAt(ToDips(p.x), ToDips(p.y),
                              ClientWidthDips(hwnd))) {
  case apo::CaptionButton::Minimize:
    return HTMINBUTTON;
  case apo::CaptionButton::Maximize:
    return HTMAXBUTTON;
  case apo::CaptionButton::Close:
    return HTCLOSE;
  default:
    return HTCAPTION;
  }
}

void PressCaption(HWND hwnd, apo::CaptionButton button) {
  switch (button) {
  case apo::CaptionButton::Minimize:
    ShowWindow(hwnd, SW_MINIMIZE);
    break;
  case apo::CaptionButton::Maximize:
    ShowWindow(hwnd, IsZoomed(hwnd) ? SW_RESTORE : SW_MAXIMIZE);
    break;
  case apo::CaptionButton::Close:
    PostMessageW(hwnd, WM_CLOSE, 0, 0);
    break;
  default:
    break;
  }
}

void Draw(HWND hwnd) {
  ID2D1DeviceContext *ctx = g_renderer.Context();
  D2D1_SIZE_F size = ctx->GetSize();
  float top = apo::theme::kTitleBarHeight;
  g_view->Arrange(size.width, size.height - top);

  g_renderer.BeginFrame();
  ctx->SetTransform(D2D1::Matrix3x2F::Translation(0.0f, top));
  g_view->Draw(ctx, g_text);
  ctx->SetTransform(D2D1::Matrix3x2F::Identity());
  g_titleBar.Draw(ctx, g_text, g_palette, size.width, IsZoomed(hwnd),
                  GetActiveWindow() == hwnd);
  g_renderer.EndFrame();
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
  case WM_CREATE:
    if (!g_renderer.Initialize(hwnd) || !g_text.Initialize())
      return -1;
    g_view = CreateView(hwnd);
    ApplyAppearance(hwnd);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                 SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER);
    return 0;
  case WM_NCCALCSIZE: {
    if (!wp)
      break;
    auto *params = reinterpret_cast<NCCALCSIZE_PARAMS *>(lp);
    LONG top = params->rgrc[0].top;
    DefWindowProc(hwnd, msg, wp, lp);
    params->rgrc[0].top = top + (IsZoomed(hwnd) ? ResizeBorder(hwnd) : 0);
    return 0;
  }
  case WM_NCHITTEST: {
    LRESULT hit = DefWindowProc(hwnd, msg, wp, lp);
    if (hit != HTCLIENT)
      return hit;
    return HitTest(hwnd, lp);
  }
  case WM_NCMOUSEMOVE: {
    if (g_titleBar.SetHovered(CaptionAt(hwnd, lp))) {
      TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE | TME_NONCLIENT, hwnd};
      TrackMouseEvent(&track);
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    break;
  }
  case WM_NCMOUSELEAVE:
    if (g_titleBar.SetHovered(apo::CaptionButton::None) |
        g_titleBar.SetPressed(apo::CaptionButton::None))
      InvalidateRect(hwnd, nullptr, FALSE);
    return 0;
  case WM_NCLBUTTONDOWN:
  case WM_NCLBUTTONDBLCLK: {
    apo::CaptionButton button = CaptionAt(hwnd, lp);
    if (button == apo::CaptionButton::None)
      break;
    g_titleBar.SetPressed(button);
    InvalidateRect(hwnd, nullptr, FALSE);
    return 0;
  }
  case WM_NCLBUTTONUP: {
    apo::CaptionButton button = CaptionAt(hwnd, lp);
    apo::CaptionButton pressed = g_titleBar.Pressed();
    g_titleBar.SetPressed(apo::CaptionButton::None);
    if (pressed == apo::CaptionButton::None)
      break;
    InvalidateRect(hwnd, nullptr, FALSE);
    if (button == pressed)
      PressCaption(hwnd, button);
    return 0;
  }
  case WM_ACTIVATE:
    InvalidateRect(hwnd, nullptr, FALSE);
    break;
  case WM_SETTINGCHANGE:
    if (lp && wcscmp(reinterpret_cast<LPCWSTR>(lp), L"ImmersiveColorSet") == 0) {
      ApplyAppearance(hwnd);
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    return 0;
  case WM_DWMCOLORIZATIONCOLORCHANGED:
    ApplyAppearance(hwnd);
    InvalidateRect(hwnd, nullptr, FALSE);
    return 0;
  case WM_GETMINMAXINFO: {
    UINT dpi = GetDpiForWindow(hwnd);
    auto *info = reinterpret_cast<MINMAXINFO *>(lp);
    info->ptMinTrackSize.x = MulDiv(480, dpi, 96);
    info->ptMinTrackSize.y = MulDiv(440, dpi, 96);
    return 0;
  }
  case WM_SIZE:
    g_renderer.Resize(LOWORD(lp), HIWORD(lp));
    return 0;
  case WM_MOUSEMOVE: {
    bool cleared = g_titleBar.SetHovered(apo::CaptionButton::None);
    AfterInput(hwnd, g_view->OnMouseMove(ToDips(GET_X_LPARAM(lp)),
                                         ViewY(GET_Y_LPARAM(lp))) ||
                         cleared);
    return 0;
  }
  case WM_LBUTTONDOWN:
    SetFocus(hwnd);
    AfterInput(hwnd, g_view->OnMouseDown(ToDips(GET_X_LPARAM(lp)),
                                         ViewY(GET_Y_LPARAM(lp))));
    if (g_view->Dragging())
      SetCapture(hwnd);
    return 0;
  case WM_LBUTTONUP:
    if (GetCapture() == hwnd)
      ReleaseCapture();
    AfterInput(hwnd, g_view->OnMouseUp());
    return 0;
  case WM_CAPTURECHANGED:
    AfterInput(hwnd, g_view->OnMouseUp());
    return 0;
  case WM_MOUSEWHEEL: {
    POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    ScreenToClient(hwnd, &p);
    float notches = GET_WHEEL_DELTA_WPARAM(wp) / static_cast<float>(WHEEL_DELTA);
    AfterInput(hwnd, g_view->OnWheel(ToDips(p.x), ViewY(p.y), notches));
    return 0;
  }
  case WM_KEYDOWN:
    AfterInput(hwnd, g_view->OnKey(wp, GetKeyState(VK_SHIFT) < 0,
                                   GetKeyState(VK_CONTROL) < 0));
    return 0;
  case WM_CHAR:
    AfterInput(hwnd, g_view->OnChar(static_cast<wchar_t>(wp)));
    return 0;
  case WM_LBUTTONDBLCLK:
    AfterInput(hwnd, g_view->OnDoubleClick(ToDips(GET_X_LPARAM(lp)),
                                           ViewY(GET_Y_LPARAM(lp))));
    return 0;
  case WM_TIMER:
    if (wp == kSaveTimer) {
      KillTimer(hwnd, kSaveTimer);
      SaveNow();
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    return 0;
  case WM_CLOSE:
    if (KillTimer(hwnd, kSaveTimer))
      SaveNow();
    DestroyWindow(hwnd);
    return 0;
  case WM_DPICHANGED: {
    g_renderer.SetDpi(static_cast<float>(LOWORD(wp)));
    const RECT *r = reinterpret_cast<const RECT *>(lp);
    SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left,
                 r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
    return 0;
  }
  case WM_PAINT:
    ValidateRect(hwnd, nullptr);
    Draw(hwnd);
    return 0;
  case WM_DESTROY:
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProc(hwnd, msg, wp, lp);
}

}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

  int argc = 0;
  LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  if (argv) {
    if (argc > 1)
      g_profileArg = argv[1];
    LocalFree(argv);
  }

  WNDCLASSW wc = {};
  wc.style = CS_DBLCLKS;
  wc.lpfnWndProc = WndProc;
  wc.hInstance = inst;
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  wc.lpszClassName = L"ApoGUI";
  RegisterClassW(&wc);

  UINT dpi = GetDpiForSystem();
  HWND hwnd = CreateWindowExW(
      0, L"ApoGUI", L"ApoGUI", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT,
      CW_USEDEFAULT, MulDiv(1100, dpi, 96), MulDiv(680, dpi, 96), nullptr,
      nullptr, inst, nullptr);
  if (!hwnd)
    return 1;
  ShowWindow(hwnd, show);

  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  return 0;
}
