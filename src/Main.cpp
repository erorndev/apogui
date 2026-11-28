#include "core/ApoInstall.h"
#include "core/FirstRun.h"
#include "core/Profile.h"
#include "ui/MainView.h"
#include "ui/Renderer.h"
#include "ui/Text.h"

#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>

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

std::unique_ptr<apo::MainView> CreateView(HWND hwnd) {
  std::filesystem::path path = g_profileArg;
  if (path.empty()) {
    auto dir = apo::FindConfigDirectory();
    if (!dir)
      return std::make_unique<apo::MainView>(apo::ToApoConfig({}),
                                             L"Equalizer APO not found");
    path = *dir / apo::kProfileFile;
    if (!std::filesystem::exists(path))
      OfferFirstTimeSetup(hwnd, *dir);
  }

  if (!std::filesystem::exists(path))
    return std::make_unique<apo::MainView>(apo::ToApoConfig({}),
                                           path.wstring() + L" not created yet");

  auto profile = apo::LoadProfile(path);
  if (!profile)
    return std::make_unique<apo::MainView>(apo::ToApoConfig({}),
                                           path.wstring() + L" is invalid");

  return std::make_unique<apo::MainView>(apo::ToApoConfig(*profile),
                                         path.wstring());
}

apo::Renderer g_renderer;
apo::Text g_text;
std::unique_ptr<apo::MainView> g_view;

void Draw() {
  ID2D1DeviceContext *ctx = g_renderer.Context();
  D2D1_SIZE_F size = ctx->GetSize();
  g_view->Arrange(size.width, size.height);

  g_renderer.BeginFrame();
  g_view->Draw(ctx, g_text);
  g_renderer.EndFrame();
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
  case WM_CREATE:
    if (!g_renderer.Initialize(hwnd) || !g_text.Initialize())
      return -1;
    g_view = CreateView(hwnd);
    return 0;
  case WM_SIZE:
    g_renderer.Resize(LOWORD(lp), HIWORD(lp));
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
    Draw();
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

  BOOL dark = TRUE;
  DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark,
                        sizeof(dark));
  COLORREF caption = RGB(0x0F, 0x17, 0x2A);
  DwmSetWindowAttribute(hwnd, DWMWA_CAPTION_COLOR, &caption, sizeof(caption));
  ShowWindow(hwnd, show);

  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  return 0;
}
