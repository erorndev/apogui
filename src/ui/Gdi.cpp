#include "ui/Gdi.h"

#include <d2d1.h>
#include <wrl/client.h>

namespace apo
{
  namespace
  {

    constexpr int kInterResource = 2;
    constexpr const wchar_t *kUiFaces[] = {
        L"Inter Variable Text", L"Inter Variable", L"Inter", L"Segoe UI"};

    void EnsureInterLoaded()
    {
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

    bool HasFace(HFONT font, const wchar_t *face)
    {
      HDC dc = GetDC(nullptr);
      HGDIOBJ old = SelectObject(dc, font);
      wchar_t actual[LF_FACESIZE]{};
      GetTextFaceW(dc, LF_FACESIZE, actual);
      SelectObject(dc, old);
      ReleaseDC(nullptr, dc);
      return _wcsicmp(actual, face) == 0;
    }

  }

  COLORREF ToColorRef(uint32_t rgb)
  {
    return RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
  }

  COLORREF Blend(Color over, Color under, float alpha)
  {
    auto channel = [&](int shift) {
      float a = static_cast<float>((over.rgb >> shift) & 0xFF);
      float b = static_cast<float>((under.rgb >> shift) & 0xFF);
      return static_cast<BYTE>(a * alpha + b * (1.0f - alpha));
    };
    return RGB(channel(16), channel(8), channel(0));
  }

  COLORREF Blend(Color over, Color under)
  {
    return Blend(over, under, over.alpha);
  }

  void FillSolid(HDC dc, const RECT &rect, COLORREF color)
  {
    HBRUSH brush = CreateSolidBrush(color);
    FillRect(dc, &rect, brush);
    DeleteObject(brush);
  }

  void FillRoundRect(HDC dc, const RECT &rect, float radius, COLORREF color)
  {
    using Microsoft::WRL::ComPtr;
    static ComPtr<ID2D1Factory> factory;
    static ComPtr<ID2D1DCRenderTarget> target;
    if (!target) {
      if (!factory &&
          FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,
                                   factory.GetAddressOf())))
        return;
      D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
          D2D1_RENDER_TARGET_TYPE_DEFAULT,
          D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE),
          96.0f, 96.0f);
      if (FAILED(factory->CreateDCRenderTarget(&props, &target)))
        return;
    }
    if (FAILED(target->BindDC(dc, &rect)))
      return;
    ComPtr<ID2D1SolidColorBrush> brush;
    target->BeginDraw();
    target->CreateSolidColorBrush(D2D1::ColorF(GetRValue(color) / 255.0f,
                                               GetGValue(color) / 255.0f,
                                               GetBValue(color) / 255.0f),
                                  &brush);
    float width = static_cast<float>(rect.right - rect.left);
    float height = static_cast<float>(rect.bottom - rect.top);
    if (brush)
      target->FillRoundedRectangle(
          D2D1::RoundedRect(D2D1::RectF(0, 0, width, height), radius, radius),
          brush.Get());
    if (target->EndDraw() == D2DERR_RECREATE_TARGET)
      target.Reset();
  }

  HFONT CreateFaceFont(const wchar_t *face, int pixelHeight)
  {
    LOGFONTW font{};
    font.lfHeight = -pixelHeight;
    font.lfQuality = CLEARTYPE_QUALITY;
    font.lfCharSet = DEFAULT_CHARSET;
    wcscpy_s(font.lfFaceName, face);
    return CreateFontIndirectW(&font);
  }

  HFONT CreateUiFont(int pixelHeight)
  {
    EnsureInterLoaded();
    for (const wchar_t *face : kUiFaces) {
      HFONT font = CreateFaceFont(face, pixelHeight);
      if (HasFace(font, face))
        return font;
      DeleteObject(font);
    }
    return CreateFaceFont(L"Segoe UI", pixelHeight);
  }

  OffscreenDc::OffscreenDc(HDC target, const RECT &client)
      : target_(target), client_(client), dc_(CreateCompatibleDC(target)),
        bitmap_(CreateCompatibleBitmap(target, client.right, client.bottom)),
        old_(SelectObject(dc_, bitmap_))
  {
  }

  OffscreenDc::~OffscreenDc()
  {
    BitBlt(target_, 0, 0, client_.right, client_.bottom, dc_, 0, 0, SRCCOPY);
    SelectObject(dc_, old_);
    DeleteObject(bitmap_);
    DeleteDC(dc_);
  }

  bool SelectAllInEdit(const MSG &msg)
  {
    if (msg.message != WM_KEYDOWN || msg.wParam != 'A' ||
        GetKeyState(VK_CONTROL) >= 0)
      return false;
    wchar_t name[16]{};
    if (!GetClassNameW(msg.hwnd, name, 16) || _wcsicmp(name, L"Edit") != 0)
      return false;
    SendMessageW(msg.hwnd, EM_SETSEL, 0, -1);
    return true;
  }

}
