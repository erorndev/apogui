#include "ui/Renderer.h"

#include <windows.h>
#include <wrl/client.h>

namespace {

apo::Renderer g_renderer;

void Draw() {
  ID2D1DeviceContext *ctx = g_renderer.Context();
  g_renderer.BeginFrame();
  ctx->Clear(D2D1::ColorF(D2D1::ColorF::Black));

  Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
  ctx->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::Orange), &brush);
  ctx->DrawLine(D2D1::Point2F(50, 50), D2D1::Point2F(400, 300), brush.Get(),
                3.0f);

  g_renderer.EndFrame();
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
  case WM_CREATE:
    return g_renderer.Initialize(hwnd) ? 0 : -1;
  case WM_SIZE:
    g_renderer.Resize(LOWORD(lp), HIWORD(lp));
    return 0;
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
  WNDCLASSW wc = {};
  wc.lpfnWndProc = WndProc;
  wc.hInstance = inst;
  wc.lpszClassName = L"ApoGUI";
  RegisterClassW(&wc);

  HWND hwnd = CreateWindowExW(0, L"ApoGUI", L"ApoGUI", WS_OVERLAPPEDWINDOW,
                              CW_USEDEFAULT, CW_USEDEFAULT, 800, 600, nullptr,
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
