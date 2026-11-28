#include <windows.h>
#include <d3d11.h>
#include <d2d1_1.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace {

HWND g_hwnd = nullptr;
ComPtr<ID3D11Device> g_device;
ComPtr<ID3D11DeviceContext> g_context;
ComPtr<IDXGISwapChain1> g_swapChain;
ComPtr<ID2D1Factory1> g_d2dFactory;
ComPtr<ID2D1Device> g_d2dDevice;
ComPtr<ID2D1DeviceContext> g_d2dContext;

// Wraps the swap chain back buffer as the Direct2D render target.
void CreateTargetBitmap() {
  ComPtr<IDXGISurface> surface;
  g_swapChain->GetBuffer(0, IID_PPV_ARGS(&surface));

  D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(
      D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
      D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));

  ComPtr<ID2D1Bitmap1> bitmap;
  g_d2dContext->CreateBitmapFromDxgiSurface(surface.Get(), &props, &bitmap);
  g_d2dContext->SetTarget(bitmap.Get());
}

void CreateDevices() {
  // BGRA support is required for Direct2D to share the D3D11 device.
  UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
  D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, nullptr, 0,
                    D3D11_SDK_VERSION, &g_device, nullptr, &g_context);

  ComPtr<IDXGIDevice> dxgiDevice;
  g_device.As(&dxgiDevice);

  ComPtr<IDXGIAdapter> adapter;
  dxgiDevice->GetAdapter(&adapter);
  ComPtr<IDXGIFactory2> dxgiFactory;
  adapter->GetParent(IID_PPV_ARGS(&dxgiFactory));

  DXGI_SWAP_CHAIN_DESC1 desc = {};
  desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  desc.BufferCount = 2;
  desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
  dxgiFactory->CreateSwapChainForHwnd(g_device.Get(), g_hwnd, &desc, nullptr,
                                      nullptr, &g_swapChain);

  D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1),
                    nullptr, reinterpret_cast<void**>(g_d2dFactory.GetAddressOf()));
  g_d2dFactory->CreateDevice(dxgiDevice.Get(), &g_d2dDevice);
  g_d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &g_d2dContext);

  CreateTargetBitmap();
}

void Resize(UINT width, UINT height) {
  if (!g_swapChain || width == 0 || height == 0) return;
  g_d2dContext->SetTarget(nullptr);
  g_swapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
  CreateTargetBitmap();
}

void Draw() {
  g_d2dContext->BeginDraw();
  g_d2dContext->Clear(D2D1::ColorF(D2D1::ColorF::Black));

  ComPtr<ID2D1SolidColorBrush> brush;
  g_d2dContext->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::Orange), &brush);
  g_d2dContext->DrawLine(D2D1::Point2F(50, 50), D2D1::Point2F(400, 300), brush.Get(), 3.0f);

  g_d2dContext->EndDraw();
  g_swapChain->Present(1, 0);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_CREATE:
      g_hwnd = hwnd;
      CreateDevices();
      return 0;
    case WM_SIZE:
      Resize(LOWORD(lp), HIWORD(lp));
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

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
  WNDCLASSW wc = {};
  wc.lpfnWndProc = WndProc;
  wc.hInstance = inst;
  wc.lpszClassName = L"ApoGUI";
  RegisterClassW(&wc);

  HWND hwnd = CreateWindowExW(0, L"ApoGUI", L"ApoGUI", WS_OVERLAPPEDWINDOW,
                              CW_USEDEFAULT, CW_USEDEFAULT, 800, 600, nullptr,
                              nullptr, inst, nullptr);
  ShowWindow(hwnd, show);

  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  return 0;
}
