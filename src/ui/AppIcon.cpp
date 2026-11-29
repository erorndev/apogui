#include "ui/AppIcon.h"

#include "ui/Theme.h"

#include <algorithm>

namespace apo
{
  namespace
  {

    constexpr uint32_t kLogoCurveRgb = theme::kLogoCurveRgb;

    int Channel(uint32_t rgb, int shift)
    {
      return static_cast<int>((rgb >> shift) & 0xFF);
    }

    uint32_t TintCurve(uint32_t pixel, uint32_t accent)
    {
      int r = Channel(pixel, 16), g = Channel(pixel, 8), b = Channel(pixel, 0);
      int span = Channel(kLogoCurveRgb, 0) - Channel(kLogoCurveRgb, 16);
      float t = std::clamp(static_cast<float>(b - r) / span, 0.0f, 1.0f);
      auto shift = [t, accent](int value, int offset) {
        float moved = value + t * (Channel(accent, offset) -
                                   Channel(kLogoCurveRgb, offset));
        return static_cast<uint32_t>(std::clamp(moved + 0.5f, 0.0f, 255.0f));
      };
      return (pixel & 0xFF000000) | (shift(r, 16) << 16) | (shift(g, 8) << 8) |
             shift(b, 0);
    }

    BITMAPINFO Format(int pixels)
    {
      BITMAPINFO format{};
      format.bmiHeader.biSize = sizeof(format.bmiHeader);
      format.bmiHeader.biWidth = pixels;
      format.bmiHeader.biHeight = -pixels;
      format.bmiHeader.biPlanes = 1;
      format.bmiHeader.biBitCount = 32;
      format.bmiHeader.biCompression = BI_RGB;
      return format;
    }

  }

  std::vector<uint32_t> AppIconPixels(int pixels, uint32_t accent)
  {
    HICON handle = static_cast<HICON>(
        LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON,
                   pixels, pixels, 0));
    if (!handle)
      return {};
    ICONINFO info{};
    if (!GetIconInfo(handle, &info)) {
      DestroyIcon(handle);
      return {};
    }
    BITMAPINFO format = Format(pixels);
    std::vector<uint32_t> data(static_cast<size_t>(pixels) * pixels);
    HDC screen = GetDC(nullptr);
    int lines = info.hbmColor ? GetDIBits(screen, info.hbmColor, 0, pixels,
                                          data.data(), &format, DIB_RGB_COLORS)
                              : 0;
    ReleaseDC(nullptr, screen);
    if (info.hbmColor)
      DeleteObject(info.hbmColor);
    if (info.hbmMask)
      DeleteObject(info.hbmMask);
    DestroyIcon(handle);
    if (lines != pixels)
      return {};
    for (uint32_t &pixel : data)
      pixel = TintCurve(pixel, accent);
    return data;
  }

  HICON CreateAppIcon(int pixels, uint32_t accent)
  {
    std::vector<uint32_t> data = AppIconPixels(pixels, accent);
    if (data.empty())
      return nullptr;
    BITMAPINFO format = Format(pixels);
    void *bits = nullptr;
    HDC screen = GetDC(nullptr);
    HBITMAP color =
        CreateDIBSection(screen, &format, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screen);
    if (!color)
      return nullptr;
    std::copy(data.begin(), data.end(), static_cast<uint32_t *>(bits));
    std::vector<BYTE> maskBits(static_cast<size_t>((pixels + 15) / 16) * 2 *
                               pixels);
    HBITMAP mask = CreateBitmap(pixels, pixels, 1, 1, maskBits.data());
    ICONINFO info{TRUE, 0, 0, mask, color};
    HICON icon = CreateIconIndirect(&info);
    DeleteObject(color);
    DeleteObject(mask);
    return icon;
  }

}
