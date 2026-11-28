#include "core/ApoConfig.h"
#include "ui/MainView.h"
#include "ui/Renderer.h"
#include "ui/Text.h"

#include <windows.h>

#include <memory>

namespace {

constexpr const char *kSampleConfig =
    "Preamp: -6.2 dB\n"
    "Filter 1: ON LSC Fc 105 Hz Gain 5.0 dB Q 0.70\n"
    "Filter 2: ON PK Fc 180 Hz Gain -2.2 dB Q 1.20\n"
    "Filter 3: ON PK Fc 2400 Hz Gain 3.1 dB Q 2.00\n"
    "Filter 4: OFF PK Fc 6000 Hz Gain -4.0 dB Q 3.00\n"
    "Filter 5: ON HSC Fc 10000 Hz Gain -1.5 dB Q 0.70\n";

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
    g_view = std::make_unique<apo::MainView>(apo::ParseConfig(kSampleConfig));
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
  ShowWindow(hwnd, show);

  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  return 0;
}
