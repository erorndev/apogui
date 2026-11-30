#pragma once

#include <d2d1_1.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <windows.h>
#include <wrl/client.h>

#include <optional>

namespace apo
{

  class Renderer
  {
  public:
    bool Initialize(HWND hwnd);
    void Resize(UINT width, UINT height);
    void SetDpi(float dpi);
    void SetBackground(unsigned int rgb);
    float Dpi() const { return dpi_; }

    bool Ready() const;
    bool Recreate();
    unsigned int Generation() const { return generation_; }

    void BeginFrame();
    bool EndFrame();

    ID2D1DeviceContext *Context() const { return d2dContext_.Get(); }

  private:
    bool CreateDeviceResources();
    bool CreateTargetBitmap();
    static bool IsDeviceLost(HRESULT hr);

    HWND hwnd_ = nullptr;
    float dpi_ = 96.0f;
    unsigned int generation_ = 0;
    std::optional<unsigned int> background_;

    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    Microsoft::WRL::ComPtr<IDXGISwapChain1> swapChain_;
    Microsoft::WRL::ComPtr<ID2D1Factory1> d2dFactory_;
    Microsoft::WRL::ComPtr<ID2D1Device> d2dDevice_;
    Microsoft::WRL::ComPtr<ID2D1DeviceContext> d2dContext_;
  };

}
