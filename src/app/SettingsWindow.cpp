#include "app/App.h"

namespace
{

  struct SettingsItem {
    enum class Kind { Button, Primary, Toggle } kind = Kind::Button;
    RECT rect{};
    std::wstring label;
    bool on = false;
    bool enabled = true;
    std::function<void()> run;
  };

  struct SettingsWindow {
    HWND window = nullptr;
    HWND main = nullptr;
    float scale = 1.0f;
    HFONT body = nullptr;
    HFONT caption = nullptr;
    std::vector<SettingsItem> items;
    int hovered = -1;
    int pressed = -1;
    int focus = -1;
    bool keyboardFocus = false;
    bool done = false;
    std::function<void()> after;
  };

  SettingsWindow *g_settings = nullptr;

  constexpr int kWidth = 500;
  constexpr int kLabelWidth = 130;
  constexpr int kPad = 24;
  constexpr int kHeaderHeight = 36;
  constexpr int kRowHeight = 44;
  constexpr int kButtonWidth = 92;
  constexpr int kButtonHeight = 30;
  constexpr int kToggleWidth = 40;
  constexpr int kToggleHeight = 20;
  constexpr int kFooterHeight = 64;
  constexpr int kGap = 8;

  void DrawFrame(HDC dc, const RECT &r, COLORREF color)
  {
    HBRUSH brush = CreateSolidBrush(color);
    FrameRect(dc, &r, brush);
    DeleteObject(brush);
  }

  void Refresh(SettingsWindow &s)
  {
    apo::ApplyWindowAppearance(s.window, g_app.palette);
    InvalidateRect(s.window, nullptr, FALSE);
  }

  void CloseThen(SettingsWindow &s, std::function<void()> run)
  {
    s.after = std::move(run);
    s.done = true;
  }

  struct Builder {
    SettingsWindow &s;
    HDC dc;
    int y = 0;
    int right = 0;

    int Px(int dips) const { return static_cast<int>(dips * s.scale); }

    void Text(const std::wstring &text, RECT r, apo::Color color, HFONT font,
              UINT align)
    {
      if (!dc)
        return;
      SelectObject(dc, font);
      SetTextColor(dc, ToColorRef(color.rgb));
      DrawTextW(dc, text.c_str(), -1, &r,
                align | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }

    void Header(const wchar_t *title, bool first)
    {
      if (!first && dc) {
        RECT sep{Px(kPad), y, right, y + 1};
        apo::FillSolid(
            dc, sep, Blend(g_app.palette.separator, g_app.palette.background));
      }
      RECT r{Px(kPad), y + Px(12), right, y + Px(kHeaderHeight)};
      Text(title, r, g_app.palette.secondaryLabel, s.caption, DT_LEFT);
      y += Px(kHeaderHeight);
    }

    RECT Row(const std::wstring &label)
    {
      RECT r{Px(kPad), y, right, y + Px(kRowHeight)};
      Text(label, r, g_app.palette.label, s.body, DT_LEFT);
      y += Px(kRowHeight);
      return r;
    }

    int Button(const RECT &row, int x, const std::wstring &label,
               std::function<void()> run, bool enabled = true,
               SettingsItem::Kind kind = SettingsItem::Kind::Button)
    {
      int top = (row.top + row.bottom - Px(kButtonHeight)) / 2;
      SettingsItem item;
      item.kind = kind;
      item.rect = {x - Px(kButtonWidth), top, x, top + Px(kButtonHeight)};
      item.label = label;
      item.enabled = enabled;
      item.run = std::move(run);
      s.items.push_back(std::move(item));
      return x - Px(kButtonWidth) - Px(kGap);
    }

    void Toggle(const RECT &row, bool on, std::function<void()> run)
    {
      int top = (row.top + row.bottom - Px(kToggleHeight)) / 2;
      SettingsItem item;
      item.kind = SettingsItem::Kind::Toggle;
      item.rect = {row.right - Px(kToggleWidth), top, row.right,
                   top + Px(kToggleHeight)};
      item.on = on;
      item.run = std::move(run);
      s.items.push_back(std::move(item));
    }

    void Value(const RECT &row, int x, const std::wstring &text,
               std::optional<uint32_t> swatch)
    {
      RECT r{row.left + Px(kLabelWidth), row.top, x, row.bottom};
      Text(text, r, g_app.palette.secondaryLabel, s.body, DT_RIGHT);
      if (!swatch || !dc)
        return;
      SIZE size{};
      SelectObject(dc, s.body);
      GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()),
                            &size);
      int side = Px(16);
      int sx = x - size.cx - Px(kGap) - side;
      int sy = (row.top + row.bottom - side) / 2;
      RECT box{sx, sy, sx + side, sy + side};
      apo::FillRoundRect(dc, box, 3.0f * s.scale, ToColorRef(*swatch));
      apo::Color edge = g_app.palette.label;
      edge.alpha = 0.3f;
      DrawFrame(dc, box, Blend(edge, g_app.palette.background));
    }

    void ColorRow(const wchar_t *label, ThemeColor which)
    {
      RECT row = Row(label);
      std::optional<uint32_t> value = ThemeColorValue(which);
      SettingsWindow *settings = &s;
      int x = Button(row, row.right, L"Choose", [settings, which] {
        PickThemeColor(settings->main, settings->window, which,
                       [settings] { Refresh(*settings); });
        Refresh(*settings);
      });
      if (value)
        x = Button(row, x, L"Use system", [settings, which] {
          SetThemeColor(settings->main, which, std::nullopt);
          Refresh(*settings);
        });
      Value(row, x, value ? FromUtf8(apo::FormatHexColor(*value)) : L"System",
            value);
    }
  };

  int Layout(SettingsWindow &s, HDC dc, const RECT &client)
  {
    s.items.clear();
    Builder b{s, dc};
    b.right = client.right - b.Px(kPad);
    b.y = b.Px(kGap);
    SettingsWindow *settings = &s;
    HWND main = s.main;

    b.Header(L"Appearance", true);
    b.ColorRow(L"Accent color", ThemeColor::Accent);
    b.ColorRow(L"Background color", ThemeColor::Background);

    b.Header(L"Chart", false);
    b.Toggle(b.Row(L"Live spectrum"), g_app.settings.showSpectrum,
             [main] { ToggleSpectrum(main); });
    b.Toggle(b.Row(L"Phase response"), g_app.settings.showPhase,
             [main] { TogglePhase(main); });

    b.Header(L"General", false);
    bool startup = StartsWithWindows();
    b.Toggle(b.Row(L"Start with Windows"), startup,
             [startup] { SetStartWithWindows(!startup); });
    RECT shortcut = b.Row(L"On/off shortcut");
    int x = b.Button(shortcut, shortcut.right, L"Change", [settings] {
      CloseThen(*settings, [] { BeginPowerHotkeyCapture(); });
    });
    b.Value(shortcut, x,
            g_app.settings.power ? HotkeyText(*g_app.settings.power) : L"None",
            std::nullopt);
    RECT peace = b.Row(L"Peace presets");
    b.Button(
        peace, peace.right, L"Import",
        [settings, main] {
          CloseThen(*settings, [main] { ImportPeacePresets(main); });
        },
        !g_app.profilePath.empty());

    int footer = b.y + b.Px(kGap);
    if (dc) {
      RECT sep{0, footer, client.right, footer + 1};
      apo::FillSolid(dc, sep,
                     Blend(g_app.palette.separator, g_app.palette.background));
    }
    RECT bar{0, footer, client.right - b.Px(kPad),
             footer + b.Px(kFooterHeight)};
    b.Button(
        bar, bar.right, L"Done", [settings] { settings->done = true; }, true,
        SettingsItem::Kind::Primary);
    return footer + b.Px(kFooterHeight);
  }

  void DrawItem(const SettingsWindow &s, HDC dc, int index)
  {
    const SettingsItem &item = s.items[index];
    const apo::Palette &palette = g_app.palette;
    bool hot = index == s.hovered && item.enabled;
    bool down = index == s.pressed && hot;
    float radius = 4.0f * s.scale;

    if (item.kind == SettingsItem::Kind::Toggle) {
      float pill = (item.rect.bottom - item.rect.top) / 2.0f;
      if (item.on) {
        apo::Color fill = palette.accent;
        fill.alpha = down ? 0.85f : 1.0f;
        apo::FillRoundRect(dc, item.rect, pill,
                           Blend(fill, palette.background));
      } else {
        apo::Color edge = palette.label;
        edge.alpha = hot ? 0.7f : 0.5f;
        apo::FillRoundRect(dc, item.rect, pill,
                           Blend(edge, palette.background));
        RECT inner = item.rect;
        InflateRect(&inner, -1, -1);
        apo::Color fill = palette.label;
        fill.alpha = hot ? 0.1f : 0.0f;
        apo::FillRoundRect(dc, inner, pill - 1,
                           Blend(fill, palette.background));
      }
      int knob = static_cast<int>(12 * s.scale);
      int cy = (item.rect.top + item.rect.bottom) / 2;
      int inset = static_cast<int>(4 * s.scale);
      int kx =
          item.on ? item.rect.right - inset - knob : item.rect.left + inset;
      RECT k{kx, cy - knob / 2, kx + knob, cy - knob / 2 + knob};
      apo::Color knobColor = item.on ? palette.onAccent : palette.label;
      if (!item.on)
        knobColor.alpha = 0.8f;
      apo::FillRoundRect(dc, k, knob / 2.0f,
                         Blend(knobColor, palette.background));
    } else {
      bool primary = item.kind == SettingsItem::Kind::Primary;
      apo::Color fill = primary ? palette.accent : palette.label;
      if (!primary)
        fill.alpha = down ? 0.14f : hot ? 0.10f : 0.07f;
      else if (down)
        fill.alpha = 0.85f;
      apo::FillRoundRect(dc, item.rect, radius,
                         Blend(fill, palette.background));
      apo::Color text = primary ? palette.onAccent : palette.label;
      if (!item.enabled)
        text.alpha = 0.4f;
      SelectObject(dc, s.body);
      SetTextColor(dc,
                   Blend(text, primary ? palette.accent : palette.background));
      RECT r = item.rect;
      DrawTextW(dc, item.label.c_str(), -1, &r,
                DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    if (index == s.focus && s.keyboardFocus) {
      RECT ring = item.rect;
      InflateRect(&ring, static_cast<int>(2 * s.scale),
                  static_cast<int>(2 * s.scale));
      DrawFrame(dc, ring, ToColorRef(palette.accent.rgb));
    }
  }

  void Paint(SettingsWindow &s, HDC target)
  {
    RECT client{};
    GetClientRect(s.window, &client);
    apo::OffscreenDc offscreen(target, client);
    HDC dc = offscreen.Get();
    apo::FillSolid(dc, client, ToColorRef(g_app.palette.background.rgb));
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ oldFont = SelectObject(dc, s.body);
    Layout(s, dc, client);
    for (int i = 0; i < static_cast<int>(s.items.size()); ++i)
      DrawItem(s, dc, i);
    SelectObject(dc, oldFont);
  }

  int HitTest(const SettingsWindow &s, POINT pt)
  {
    for (int i = 0; i < static_cast<int>(s.items.size()); ++i) {
      if (s.items[i].enabled && PtInRect(&s.items[i].rect, pt))
        return i;
    }
    return -1;
  }

  void Activate(SettingsWindow &s, int index)
  {
    if (index < 0 || index >= static_cast<int>(s.items.size()) ||
        !s.items[index].enabled)
      return;
    std::function<void()> run = s.items[index].run;
    run();
    if (IsWindow(s.window))
      InvalidateRect(s.window, nullptr, FALSE);
  }

  void MoveFocus(SettingsWindow &s, int step)
  {
    int count = static_cast<int>(s.items.size());
    if (count == 0)
      return;
    int next = s.focus;
    for (int i = 0; i < count; ++i) {
      next =
          next < 0 ? (step > 0 ? 0 : count - 1) : (next + step + count) % count;
      if (s.items[next].enabled)
        break;
    }
    s.focus = next;
    s.keyboardFocus = true;
    InvalidateRect(s.window, nullptr, FALSE);
  }

  LRESULT CALLBACK SettingsProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
  {
    SettingsWindow *s = g_settings;
    switch (msg) {
    case WM_ERASEBKGND:
      return 1;
    case WM_PAINT: {
      PAINTSTRUCT ps;
      HDC dc = BeginPaint(hwnd, &ps);
      if (s)
        Paint(*s, dc);
      EndPaint(hwnd, &ps);
      return 0;
    }
    case WM_MOUSEMOVE:
      if (s) {
        int hovered = HitTest(*s, {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
        if (hovered != s->hovered) {
          s->hovered = hovered;
          InvalidateRect(hwnd, nullptr, FALSE);
        }
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&track);
      }
      return 0;
    case WM_MOUSELEAVE:
      if (s && s->hovered != -1) {
        s->hovered = -1;
        InvalidateRect(hwnd, nullptr, FALSE);
      }
      return 0;
    case WM_LBUTTONDOWN:
      if (s) {
        s->pressed = HitTest(*s, {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
        s->keyboardFocus = false;
        if (s->pressed != -1) {
          s->focus = s->pressed;
          SetCapture(hwnd);
        }
        InvalidateRect(hwnd, nullptr, FALSE);
      }
      return 0;
    case WM_LBUTTONUP:
      if (s) {
        int pressed = s->pressed;
        s->pressed = -1;
        if (GetCapture() == hwnd)
          ReleaseCapture();
        if (pressed != -1 &&
            pressed == HitTest(*s, {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}))
          Activate(*s, pressed);
        InvalidateRect(hwnd, nullptr, FALSE);
      }
      return 0;
    case WM_KEYDOWN:
      if (!s)
        break;
      if (wp == VK_ESCAPE)
        s->done = true;
      else if (wp == VK_TAB)
        MoveFocus(*s, GetKeyState(VK_SHIFT) < 0 ? -1 : 1);
      else if (wp == VK_DOWN || wp == VK_RIGHT)
        MoveFocus(*s, 1);
      else if (wp == VK_UP || wp == VK_LEFT)
        MoveFocus(*s, -1);
      else if (wp == VK_SPACE || wp == VK_RETURN) {
        if (s->focus >= 0)
          Activate(*s, s->focus);
        else if (wp == VK_RETURN)
          s->done = true;
      }
      return 0;
    case WM_CLOSE:
      if (s)
        s->done = true;
      return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
  }

}

void ShowSettings(HWND owner)
{
  if (g_settings)
    return;
  HINSTANCE instance = GetModuleHandleW(nullptr);
  WNDCLASSW wc{};
  wc.lpfnWndProc = SettingsProc;
  wc.hInstance = instance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpszClassName = L"ApoGUI.Settings";
  RegisterClassW(&wc);

  SettingsWindow s;
  s.main = owner;
  UINT dpi = GetDpiForWindow(owner);
  s.scale = dpi / 96.0f;
  auto px = [&](int dips) { return static_cast<int>(dips * s.scale); };
  RECT probe{0, 0, px(kWidth), 0};
  int height = Layout(s, nullptr, probe);

  RECT ownerRect{};
  GetWindowRect(owner, &ownerRect);
  RECT frame{0, 0, px(kWidth), height};
  AdjustWindowRectExForDpi(&frame, WS_CAPTION | WS_SYSMENU, FALSE,
                           WS_EX_DLGMODALFRAME, dpi);
  int width = frame.right - frame.left;
  int outer = frame.bottom - frame.top;
  s.window = CreateWindowExW(WS_EX_DLGMODALFRAME, wc.lpszClassName, L"Settings",
                             WS_CAPTION | WS_SYSMENU,
                             (ownerRect.left + ownerRect.right - width) / 2,
                             (ownerRect.top + ownerRect.bottom - outer) / 2,
                             width, outer, owner, nullptr, instance, nullptr);
  if (!s.window)
    return;
  apo::ApplyWindowAppearance(s.window, g_app.palette);
  s.body = apo::CreateUiFont(px(14));
  s.caption = apo::CreateUiFont(px(12));
  g_settings = &s;
  EnableWindow(owner, FALSE);
  ShowWindow(s.window, SW_SHOW);

  MSG msg{};
  while (!s.done && GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  if (msg.message == WM_QUIT)
    PostQuitMessage(static_cast<int>(msg.wParam));
  g_settings = nullptr;
  EnableWindow(owner, TRUE);
  DestroyWindow(s.window);
  SetForegroundWindow(owner);
  DeleteObject(s.body);
  DeleteObject(s.caption);
  if (s.after)
    s.after();
}
