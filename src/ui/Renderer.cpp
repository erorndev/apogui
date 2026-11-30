#include "ui/Renderer.h"

using Microsoft::WRL::ComPtr;

namespace apo
{

  bool Renderer::Initialize(HWND hwnd)
  {
    hwnd_ = hwnd;
    dpi_ = static_cast<float>(GetDpiForWindow(hwnd));
    if (!d2dFactory_ &&
        FAILED(D2D1CreateFactory(
            D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), nullptr,
            reinterpret_cast<void **>(d2dFactory_.GetAddressOf()))))
      return false;
    return CreateDeviceResources();
  }

  bool Renderer::CreateDeviceResources()
  {

    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
                                 flags, nullptr, 0, D3D11_SDK_VERSION, &device_,
                                 nullptr, &context_)))
      return false;

    ComPtr<IDXGIDevice> dxgiDevice;
    if (FAILED(device_.As(&dxgiDevice)))
      return false;

    ComPtr<IDXGIAdapter> adapter;
    if (FAILED(dxgiDevice->GetAdapter(&adapter)))
      return false;

    ComPtr<IDXGIFactory2> dxgiFactory;
    if (FAILED(adapter->GetParent(IID_PPV_ARGS(&dxgiFactory))))
      return false;

    DXGI_SWAP_CHAIN_DESC1 desc = {};
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    desc.Scaling = DXGI_SCALING_NONE;
    if (FAILED(dxgiFactory->CreateSwapChainForHwnd(
            device_.Get(), hwnd_, &desc, nullptr, nullptr, &swapChain_)))
      return false;

    if (background_)
      SetBackground(*background_);

    if (FAILED(d2dFactory_->CreateDevice(dxgiDevice.Get(), &d2dDevice_)))
      return false;

    if (FAILED(d2dDevice_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,
                                               &d2dContext_)))
      return false;

    return CreateTargetBitmap();
  }

  void Renderer::Resize(UINT width, UINT height)
  {
    if (!swapChain_ || width == 0 || height == 0)
      return;
    DXGI_SWAP_CHAIN_DESC1 desc{};
    if (SUCCEEDED(swapChain_->GetDesc1(&desc)) && desc.Width == width &&
        desc.Height == height)
      return;
    d2dContext_->SetTarget(nullptr);
    HRESULT hr =
        swapChain_->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
    if (IsDeviceLost(hr)) {
      Recreate();
      return;
    }
    CreateTargetBitmap();
  }

  void Renderer::SetBackground(unsigned int rgb)
  {
    background_ = rgb;
    if (!swapChain_)
      return;
    DXGI_RGBA color{((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f,
                    (rgb & 0xFF) / 255.0f, 1.0f};
    swapChain_->SetBackgroundColor(&color);
  }

  void Renderer::SetDpi(float dpi)
  {
    dpi_ = dpi;
    if (!d2dContext_)
      return;
    d2dContext_->SetTarget(nullptr);
    CreateTargetBitmap();
  }

  bool Renderer::IsDeviceLost(HRESULT hr)
  {
    return hr == D2DERR_RECREATE_TARGET || hr == DXGI_ERROR_DEVICE_REMOVED ||
           hr == DXGI_ERROR_DEVICE_RESET || hr == DXGI_ERROR_DEVICE_HUNG ||
           hr == DXGI_ERROR_DRIVER_INTERNAL_ERROR;
  }

  bool Renderer::Ready() const { return d2dContext_ && swapChain_; }

  bool Renderer::Recreate()
  {
    ++generation_;
    if (d2dContext_)
      d2dContext_->SetTarget(nullptr);
    d2dContext_.Reset();
    d2dDevice_.Reset();
    swapChain_.Reset();
    if (context_) {
      context_->ClearState();
      context_->Flush();
    }
    context_.Reset();
    device_.Reset();
    if (CreateDeviceResources())
      return true;
    d2dContext_.Reset();
    swapChain_.Reset();
    return false;
  }

  void Renderer::BeginFrame() { d2dContext_->BeginDraw(); }

  bool Renderer::EndFrame()
  {
    HRESULT hr = d2dContext_->EndDraw();
    if (SUCCEEDED(hr))
      hr = swapChain_->Present(1, 0);
    if (!IsDeviceLost(hr))
      return true;
    Recreate();
    return false;
  }

  bool Renderer::CreateTargetBitmap()
  {
    ComPtr<IDXGISurface> surface;
    if (FAILED(swapChain_->GetBuffer(0, IID_PPV_ARGS(&surface))))
      return false;

    D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,
                          D2D1_ALPHA_MODE_PREMULTIPLIED),
        dpi_, dpi_);

    ComPtr<ID2D1Bitmap1> bitmap;
    if (FAILED(d2dContext_->CreateBitmapFromDxgiSurface(surface.Get(), &props,
                                                        &bitmap)))
      return false;

    d2dContext_->SetTarget(bitmap.Get());
    return true;
  }

}
