#include "app/App.h"

#include <cmath>

namespace
{

  constexpr int kHexEdit = 10;

  uint32_t HsvToRgb(float h, float s, float v)
  {
    h = std::fmod(h, 360.0f);
    if (h < 0.0f)
      h += 360.0f;
    s = std::clamp(s, 0.0f, 1.0f);
    v = std::clamp(v, 0.0f, 1.0f);
    float c = v * s;
    float x = c * (1.0f - std::abs(std::fmod(h / 60.0f, 2.0f) - 1.0f));
    float m = v - c;
    float r = 0.0f, g = 0.0f, b = 0.0f;
    if (h < 60.0f) {
      r = c;
      g = x;
    } else if (h < 120.0f) {
      r = x;
      g = c;
    } else if (h < 180.0f) {
      g = c;
      b = x;
    } else if (h < 240.0f) {
      g = x;
      b = c;
    } else if (h < 300.0f) {
      r = x;
      b = c;
    } else {
      r = c;
      b = x;
    }
    uint32_t ri = static_cast<uint32_t>(std::round((r + m) * 255.0f));
    uint32_t gi = static_cast<uint32_t>(std::round((g + m) * 255.0f));
    uint32_t bi = static_cast<uint32_t>(std::round((b + m) * 255.0f));
    return (std::min(ri, 255u) << 16) | (std::min(gi, 255u) << 8) |
           std::min(bi, 255u);
  }

  void RgbToHsv(uint32_t rgb, float &h, float &s, float &v)
  {
    float r = ((rgb >> 16) & 0xFF) / 255.0f;
    float g = ((rgb >> 8) & 0xFF) / 255.0f;
    float b = (rgb & 0xFF) / 255.0f;
    float hi = std::max({r, g, b});
    float lo = std::min({r, g, b});
    float delta = hi - lo;
    v = hi;
    s = hi > 0.0f ? delta / hi : 0.0f;
    if (delta <= 1e-5f)
      return;
    if (hi == r)
      h = 60.0f * std::fmod((g - b) / delta, 6.0f);
    else if (hi == g)
      h = 60.0f * ((b - r) / delta + 2.0f);
    else
      h = 60.0f * ((r - g) / delta + 4.0f);
    if (h < 0.0f)
      h += 360.0f;
  }

  uint32_t BgraPixel(uint32_t rgb) { return 0xFF000000u | (rgb & 0xFFFFFFu); }

  void BlitBitmap(HDC dc, const RECT &rect, const std::vector<uint32_t> &pixels,
                  int width, int height)
  {
    if (pixels.empty() || width <= 0 || height <= 0)
      return;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    StretchDIBits(dc, rect.left, rect.top, rect.right - rect.left,
                  rect.bottom - rect.top, 0, 0, width, height, pixels.data(),
                  &info, DIB_RGB_COLORS, SRCCOPY);
  }

  void DrawBorder(HDC dc, const RECT &rect, COLORREF color)
  {
    HBRUSH brush = CreateSolidBrush(color);
    FrameRect(dc, &rect, brush);
    DeleteObject(brush);
  }

  struct ColorPicker {
    HWND window = nullptr;
    HWND hexEdit = nullptr;
    apo::Palette palette;
    HBRUSH background = nullptr;
    HBRUSH field = nullptr;
    HFONT font = nullptr;
    HFONT smallFont = nullptr;
    float scale = 1.0f;
    float hue = 0.0f;
    float sat = 1.0f;
    float val = 1.0f;
    uint32_t rgb = 0;
    uint32_t previewed = UINT32_MAX;
    bool isBackground = false;
    bool accepted = false;
    bool done = false;
    bool syncingEdit = false;
    enum class Drag { None, Sv, Hue } drag = Drag::None;
    RECT svRect{};
    RECT hueRect{};
    RECT previewRect{};
    RECT hexBoxRect{};
    RECT rgbTextRect{};
    RECT swatches[8]{};
    std::vector<uint32_t> svPixels;
    std::vector<uint32_t> huePixels;
    int svW = 0;
    int svH = 0;
    int hueW = 0;
    int hueH = 0;
    float renderedHue = -1.0f;
    std::function<void(uint32_t)> onPreview;
  };

  ColorPicker *g_colorPicker = nullptr;

  void InitLayout(ColorPicker &p)
  {
    auto px = [&](int dips) { return static_cast<int>(dips * p.scale); };
    p.svRect = {px(16), px(16), px(324), px(188)};
    p.hueRect = {px(16), px(200), px(324), px(216)};
    for (int i = 0; i < 8; ++i) {
      int x = px(16 + i * 40);
      p.swatches[i] = {x, px(230), x + px(28), px(258)};
    }
    p.previewRect = {px(16), px(274), px(64), px(306)};
    p.hexBoxRect = {px(76), px(274), px(196), px(306)};
    p.rgbTextRect = {px(204), px(274), px(324), px(306)};

    p.svW = std::max(1, static_cast<int>(p.svRect.right - p.svRect.left));
    p.svH = std::max(1, static_cast<int>(p.svRect.bottom - p.svRect.top));
    p.hueW = std::max(1, static_cast<int>(p.hueRect.right - p.hueRect.left));
    p.hueH = std::max(1, static_cast<int>(p.hueRect.bottom - p.hueRect.top));

    p.huePixels.resize(static_cast<size_t>(p.hueW) * p.hueH);
    for (int x = 0; x < p.hueW; ++x) {
      float h = 360.0f * static_cast<float>(x) /
                static_cast<float>(std::max(1, p.hueW - 1));
      uint32_t pixel = BgraPixel(HsvToRgb(h, 1.0f, 1.0f));
      for (int y = 0; y < p.hueH; ++y)
        p.huePixels[static_cast<size_t>(y) * p.hueW + x] = pixel;
    }
  }

  void EnsureSvPixels(ColorPicker &p)
  {
    if (p.renderedHue == p.hue && !p.svPixels.empty())
      return;
    p.renderedHue = p.hue;
    p.svPixels.resize(static_cast<size_t>(p.svW) * p.svH);
    for (int y = 0; y < p.svH; ++y) {
      float v = 1.0f - static_cast<float>(y) /
                           static_cast<float>(std::max(1, p.svH - 1));
      for (int x = 0; x < p.svW; ++x) {
        float s =
            static_cast<float>(x) / static_cast<float>(std::max(1, p.svW - 1));
        p.svPixels[static_cast<size_t>(y) * p.svW + x] =
            BgraPixel(HsvToRgb(p.hue, s, v));
      }
    }
  }

  void SyncHexEdit(ColorPicker &p)
  {
    p.syncingEdit = true;
    std::wstring text = FromUtf8(apo::FormatHexColor(p.rgb));
    SetWindowTextW(p.hexEdit, text.c_str());
    p.syncingEdit = false;
  }

  void SetPickerPalette(ColorPicker &p, const apo::Palette &palette)
  {
    p.palette = palette;
    apo::Color fieldColor = palette.label;
    fieldColor.alpha = 0.07f;
    if (p.background)
      DeleteObject(p.background);
    if (p.field)
      DeleteObject(p.field);
    p.background = CreateSolidBrush(ToColorRef(palette.background.rgb));
    p.field = CreateSolidBrush(Blend(fieldColor, palette.background));
    apo::ApplyWindowAppearance(p.window, palette);
  }

  void ApplyColorChange(ColorPicker &p, bool updateEdit)
  {
    if (updateEdit)
      SyncHexEdit(p);
    if (p.onPreview && p.rgb != p.previewed) {
      p.previewed = p.rgb;
      p.onPreview(p.rgb);
      SetPickerPalette(p, g_app.palette);
      RedrawWindow(p.window, nullptr, nullptr,
                   RDW_INVALIDATE | RDW_ALLCHILDREN);
      return;
    }
    InvalidateRect(p.window, nullptr, FALSE);
  }

  void UpdateFromSv(ColorPicker &p, POINT pt)
  {
    int w = std::max(1, static_cast<int>(p.svRect.right - p.svRect.left - 1));
    int h = std::max(1, static_cast<int>(p.svRect.bottom - p.svRect.top - 1));
    p.sat =
        std::clamp(static_cast<float>(pt.x - p.svRect.left) / w, 0.0f, 1.0f);
    p.val = 1.0f -
            std::clamp(static_cast<float>(pt.y - p.svRect.top) / h, 0.0f, 1.0f);
    p.rgb = HsvToRgb(p.hue, p.sat, p.val);
    ApplyColorChange(p, true);
  }

  void UpdateFromHue(ColorPicker &p, POINT pt)
  {
    int w = std::max(1, static_cast<int>(p.hueRect.right - p.hueRect.left - 1));
    float t =
        std::clamp(static_cast<float>(pt.x - p.hueRect.left) / w, 0.0f, 1.0f);
    p.hue = std::min(t * 360.0f, 359.9f);
    p.rgb = HsvToRgb(p.hue, p.sat, p.val);
    ApplyColorChange(p, true);
  }

  void PaintPicker(ColorPicker &p, HDC target)
  {
    RECT client{};
    GetClientRect(p.window, &client);
    apo::OffscreenDc offscreen(target, client);
    HDC dc = offscreen.Get();
    apo::FillSolid(dc, client, ToColorRef(p.palette.background.rgb));

    COLORREF border = Blend(p.palette.label, p.palette.background, 0.14f);

    EnsureSvPixels(p);
    BlitBitmap(dc, p.svRect, p.svPixels, p.svW, p.svH);
    DrawBorder(dc, p.svRect, border);

    int rx = p.svRect.left +
             static_cast<int>(p.sat * (p.svRect.right - p.svRect.left - 1));
    int ry =
        p.svRect.top +
        static_cast<int>((1.0f - p.val) * (p.svRect.bottom - p.svRect.top - 1));
    int outer = std::max(4, static_cast<int>(6 * p.scale));
    int inner = std::max(3, static_cast<int>(5 * p.scale));
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    HPEN darkPen = CreatePen(PS_SOLID, 2, ToColorRef(apo::theme::kDarkInk.rgb));
    HPEN lightPen =
        CreatePen(PS_SOLID, 2, ToColorRef(apo::theme::kLightInk.rgb));
    HGDIOBJ oldPen = SelectObject(dc, darkPen);
    Ellipse(dc, rx - outer, ry - outer, rx + outer, ry + outer);
    SelectObject(dc, lightPen);
    Ellipse(dc, rx - inner, ry - inner, rx + inner, ry + inner);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
    DeleteObject(darkPen);
    DeleteObject(lightPen);

    BlitBitmap(dc, p.hueRect, p.huePixels, p.hueW, p.hueH);
    DrawBorder(dc, p.hueRect, border);

    int hx = p.hueRect.left +
             static_cast<int>((p.hue / 360.0f) *
                              (p.hueRect.right - p.hueRect.left - 1));
    int thumbHalf = std::max(2, static_cast<int>(2 * p.scale));
    RECT thumb{hx - thumbHalf, p.hueRect.top - 1, hx + thumbHalf,
               p.hueRect.bottom + 1};
    DrawBorder(dc, thumb, ToColorRef(apo::theme::kLightInk.rgb));

    const uint32_t *swatches = p.isBackground ? apo::theme::kBackgroundSwatches
                                              : apo::theme::kAccentSwatches;
    float radius = 4.0f * p.scale;
    for (int i = 0; i < 8; ++i) {
      apo::FillRoundRect(dc, p.swatches[i], radius, ToColorRef(swatches[i]));
      if (p.rgb == swatches[i]) {
        RECT ring = p.swatches[i];
        InflateRect(&ring, 2, 2);
        DrawBorder(dc, ring, ToColorRef(p.palette.label.rgb));
      } else {
        DrawBorder(dc, p.swatches[i], border);
      }
    }

    apo::FillRoundRect(dc, p.previewRect, radius, ToColorRef(p.rgb));
    DrawBorder(dc, p.previewRect, border);

    apo::Color fieldColor = p.palette.label;
    fieldColor.alpha = 0.07f;
    apo::FillRoundRect(dc, p.hexBoxRect, radius,
                       Blend(fieldColor, p.palette.background));

    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ oldFont = SelectObject(dc, p.smallFont);
    SetTextColor(dc, ToColorRef(p.palette.secondaryLabel.rgb));
    std::wstring rgbText = std::format(L"{}, {}, {}", (p.rgb >> 16) & 0xFF,
                                       (p.rgb >> 8) & 0xFF, p.rgb & 0xFF);
    DrawTextW(dc, rgbText.c_str(), -1, &p.rgbTextRect,
              DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, oldFont);

    int sepY = static_cast<int>(328 * p.scale);
    RECT sep{0, sepY, client.right, sepY + 1};
    apo::FillSolid(dc, sep, Blend(p.palette.separator, p.palette.background));
  }

  void DrawButton(const ColorPicker &p, const DRAWITEMSTRUCT &item)
  {
    HDC dc = item.hDC;
    RECT r = item.rcItem;
    FillRect(dc, &r, p.background);
    bool primary = item.CtlID == IDOK;
    bool pressed = item.itemState & ODS_SELECTED;
    apo::Color fill = primary ? p.palette.accent : p.palette.label;
    if (!primary)
      fill.alpha = pressed ? 0.12f : 0.07f;
    else if (pressed)
      fill.alpha = 0.85f;
    apo::FillRoundRect(dc, r, 4.0f * p.scale,
                       Blend(fill, p.palette.background));

    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ oldFont = SelectObject(dc, p.font);
    SetTextColor(
        dc, ToColorRef(primary ? p.palette.onAccent.rgb : p.palette.label.rgb));
    wchar_t label[32]{};
    GetWindowTextW(item.hwndItem, label, 32);
    DrawTextW(dc, label, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, oldFont);
    if (item.itemState & ODS_FOCUS)
      DrawBorder(dc, r, ToColorRef(p.palette.accent.rgb));
  }

  LRESULT CALLBACK ColorPickerProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
  {
    ColorPicker *p = g_colorPicker;
    switch (msg) {
    case WM_ERASEBKGND:
      return 1;
    case WM_CTLCOLOREDIT:
      if (p) {
        HDC dc = reinterpret_cast<HDC>(wp);
        SetTextColor(dc, ToColorRef(p->palette.label.rgb));
        apo::Color fieldColor = p->palette.label;
        fieldColor.alpha = 0.07f;
        SetBkColor(dc, Blend(fieldColor, p->palette.background));
        return reinterpret_cast<LRESULT>(p->field);
      }
      break;
    case WM_DRAWITEM:
      if (p) {
        DrawButton(*p, *reinterpret_cast<DRAWITEMSTRUCT *>(lp));
        return TRUE;
      }
      break;
    case WM_PAINT: {
      PAINTSTRUCT ps;
      HDC dc = BeginPaint(hwnd, &ps);
      if (p)
        PaintPicker(*p, dc);
      EndPaint(hwnd, &ps);
      return 0;
    }
    case WM_LBUTTONDOWN:
      if (p) {
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        if (PtInRect(&p->svRect, pt)) {
          p->drag = ColorPicker::Drag::Sv;
          SetCapture(hwnd);
          UpdateFromSv(*p, pt);
        } else if (PtInRect(&p->hueRect, pt)) {
          p->drag = ColorPicker::Drag::Hue;
          SetCapture(hwnd);
          UpdateFromHue(*p, pt);
        } else {
          const uint32_t *swatches = p->isBackground
                                         ? apo::theme::kBackgroundSwatches
                                         : apo::theme::kAccentSwatches;
          for (int i = 0; i < 8; ++i) {
            if (PtInRect(&p->swatches[i], pt)) {
              p->rgb = swatches[i];
              RgbToHsv(p->rgb, p->hue, p->sat, p->val);
              ApplyColorChange(*p, true);
              break;
            }
          }
        }
      }
      return 0;
    case WM_MOUSEMOVE:
      if (p && p->drag != ColorPicker::Drag::None) {
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        if (p->drag == ColorPicker::Drag::Sv)
          UpdateFromSv(*p, pt);
        else
          UpdateFromHue(*p, pt);
      }
      return 0;
    case WM_LBUTTONUP:
      if (p && p->drag != ColorPicker::Drag::None) {
        p->drag = ColorPicker::Drag::None;
        if (GetCapture() == hwnd)
          ReleaseCapture();
      }
      return 0;
    case WM_CAPTURECHANGED:
      if (p)
        p->drag = ColorPicker::Drag::None;
      return 0;
    case WM_COMMAND:
      if (!p)
        break;
      if (LOWORD(wp) == kHexEdit && HIWORD(wp) == EN_CHANGE &&
          !p->syncingEdit) {
        wchar_t buf[16]{};
        GetWindowTextW(p->hexEdit, buf, 16);
        if (auto parsed = apo::ParseHexColor(ToUtf8(buf))) {
          p->rgb = *parsed;
          RgbToHsv(p->rgb, p->hue, p->sat, p->val);
          ApplyColorChange(*p, false);
        }
      } else if (LOWORD(wp) == IDOK && HIWORD(wp) == BN_CLICKED) {
        p->accepted = true;
        p->done = true;
      } else if (LOWORD(wp) == IDCANCEL && HIWORD(wp) == BN_CLICKED) {
        p->done = true;
      }
      return 0;
    case WM_CLOSE:
      if (p)
        p->done = true;
      return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
  }

}

std::optional<uint32_t>
ShowColorPicker(HWND owner, const wchar_t *title, uint32_t initialRgb,
                bool background, const std::function<void(uint32_t)> &onPreview)
{
  ColorPicker p;
  p.palette = g_app.palette;
  p.rgb = initialRgb & 0xFFFFFFu;
  p.isBackground = background;
  p.onPreview = onPreview;
  RgbToHsv(p.rgb, p.hue, p.sat, p.val);

  HINSTANCE instance = GetModuleHandleW(nullptr);
  WNDCLASSW wc{};
  wc.lpfnWndProc = ColorPickerProc;
  wc.hInstance = instance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpszClassName = L"ApoGUI.ColorPicker";
  RegisterClassW(&wc);

  UINT dpi = GetDpiForWindow(owner);
  p.scale = dpi / 96.0f;
  auto px = [&](int dips) { return static_cast<int>(dips * p.scale); };
  RECT ownerRect{};
  GetWindowRect(owner, &ownerRect);
  RECT frame{0, 0, px(340), px(392)};
  AdjustWindowRectExForDpi(&frame, WS_CAPTION | WS_SYSMENU, FALSE,
                           WS_EX_DLGMODALFRAME, dpi);
  int width = frame.right - frame.left;
  int height = frame.bottom - frame.top;
  p.window = CreateWindowExW(WS_EX_DLGMODALFRAME, wc.lpszClassName, title,
                             WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN,
                             (ownerRect.left + ownerRect.right - width) / 2,
                             (ownerRect.top + ownerRect.bottom - height) / 2,
                             width, height, owner, nullptr, instance, nullptr);
  if (!p.window)
    return std::nullopt;

  SetPickerPalette(p, p.palette);
  InitLayout(p);

  p.font = apo::CreateUiFont(px(14));
  p.smallFont = apo::CreateUiFont(px(12));

  auto control = [&](const wchar_t *cls, const wchar_t *text, DWORD style,
                     int id, int x, int y, int w, int h) {
    HWND child = CreateWindowExW(
        0, cls, text, WS_CHILD | WS_VISIBLE | style, px(x), px(y), px(w), px(h),
        p.window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance,
        nullptr);
    SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(p.font), TRUE);
    return child;
  };
  p.hexEdit = control(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, kHexEdit, 86,
                      280, 100, 20);
  SetWindowTheme(p.hexEdit, nullptr, nullptr);
  SendMessageW(p.hexEdit, EM_SETLIMITTEXT, 7, 0);
  control(L"BUTTON", L"Cancel", BS_OWNERDRAW | WS_TABSTOP, IDCANCEL, 140, 344,
          88, 32);
  control(L"BUTTON", L"Apply", BS_OWNERDRAW | WS_TABSTOP, IDOK, 236, 344, 88,
          32);

  SyncHexEdit(p);
  g_colorPicker = &p;
  EnableWindow(owner, FALSE);
  ShowWindow(p.window, SW_SHOW);
  SetFocus(p.hexEdit);

  MSG msg{};
  while (!p.done && GetMessageW(&msg, nullptr, 0, 0) > 0) {
    if (apo::SelectAllInEdit(msg))
      continue;
    if (IsDialogMessageW(p.window, &msg))
      continue;
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  if (msg.message == WM_QUIT)
    PostQuitMessage(static_cast<int>(msg.wParam));

  g_colorPicker = nullptr;
  EnableWindow(owner, TRUE);
  DestroyWindow(p.window);
  DeleteObject(p.font);
  DeleteObject(p.smallFont);
  DeleteObject(p.background);
  DeleteObject(p.field);
  SetForegroundWindow(owner);
  return p.accepted ? std::optional(p.rgb) : std::nullopt;
}
