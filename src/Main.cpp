#include "app/App.h"

#pragma comment(linker, "\"/manifestdependency:type='win32' \
name='Microsoft.Windows.Common-Controls' version='6.0.0.0' \
processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

float ToDips(int pixels) { return pixels * 96.0f / g_app.renderer.Dpi(); }

float ViewY(int pixels) { return ToDips(pixels) - apo::theme::kTitleBarHeight; }

int ResizeBorder(HWND hwnd)
{
  UINT dpi = GetDpiForWindow(hwnd);
  return GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) +
         GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
}

float ClientWidthDips(HWND hwnd)
{
  RECT r;
  GetClientRect(hwnd, &r);
  return ToDips(r.right - r.left);
}

apo::CaptionButton CaptionAt(HWND hwnd, LPARAM lp)
{
  POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
  ScreenToClient(hwnd, &p);
  return g_app.titleBar.ButtonAt(ToDips(p.x), ToDips(p.y),
                                 ClientWidthDips(hwnd));
}

LRESULT HitTest(HWND hwnd, LPARAM lp)
{
  POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
  ScreenToClient(hwnd, &p);
  if (!IsZoomed(hwnd) && p.y >= 0 && p.y < ResizeBorder(hwnd))
    return HTTOP;
  if (ToDips(p.y) >= apo::theme::kTitleBarHeight)
    return HTCLIENT;
  switch (g_app.titleBar.ButtonAt(ToDips(p.x), ToDips(p.y),
                                  ClientWidthDips(hwnd))) {
  case apo::CaptionButton::Minimize:
    return HTMINBUTTON;
  case apo::CaptionButton::Maximize:
    return HTMAXBUTTON;
  case apo::CaptionButton::Close:
    return HTCLOSE;
  default:
    return HTCAPTION;
  }
}

void PressCaption(HWND hwnd, apo::CaptionButton button)
{
  switch (button) {
  case apo::CaptionButton::Minimize:
    ShowWindow(hwnd, SW_MINIMIZE);
    break;
  case apo::CaptionButton::Maximize:
    ShowWindow(hwnd, IsZoomed(hwnd) ? SW_RESTORE : SW_MAXIMIZE);
    break;
  case apo::CaptionButton::Close:
    PostMessageW(hwnd, WM_CLOSE, 0, 0);
    break;
  default:
    break;
  }
}

void Draw(HWND hwnd)
{
  if (!g_app.renderer.Ready() && !g_app.renderer.Recreate())
    return;
  float dpi = static_cast<float>(GetDpiForWindow(hwnd));
  if (dpi != g_app.renderer.Dpi())
    g_app.renderer.SetDpi(dpi);
  RECT client{};
  GetClientRect(hwnd, &client);
  g_app.renderer.Resize(client.right, client.bottom);
  if (!g_app.renderer.Ready())
    return;
  ID2D1DeviceContext *ctx = g_app.renderer.Context();
  D2D1_SIZE_F size = ctx->GetSize();
  float top = apo::theme::kTitleBarHeight;
  g_app.view->Arrange(size.width, size.height - top);

  g_app.renderer.BeginFrame();
  ctx->SetTransform(D2D1::Matrix3x2F::Translation(0.0f, top));
  g_app.view->Draw(ctx, g_app.text);
  ctx->SetTransform(D2D1::Matrix3x2F::Identity());
  g_app.titleBar.Draw(ctx, g_app.text, g_app.palette, size.width,
                      IsZoomed(hwnd), GetActiveWindow() == hwnd);
  if (!g_app.renderer.EndFrame())
    InvalidateRect(hwnd, nullptr, FALSE);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
  switch (msg) {
  case WM_CREATE:
    if (!g_app.renderer.Initialize(hwnd) || !g_app.text.Initialize())
      return -1;
    g_app.view = CreateView(hwnd);
    WatchDevices(hwnd);
    RemoveOldExe();
    CheckForUpdate(hwnd, false);
    FollowDefaultDevice();
    RefreshPresets();
    CheckConfig(hwnd);
    g_app.settings = apo::LoadSettings(SettingsPath());
    ApplyAppearance(hwnd);
    g_app.taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    AddTray(hwnd);
    g_app.view->SetShowPhase(g_app.settings.showPhase);
    RegisterHotkeys(hwnd);
    if (!g_app.presetArg.empty() && !g_app.profilePath.empty()) {
      ApplyPreset(hwnd, g_app.presetArg);
      AfterInput(hwnd, false);
    }
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                 SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER);
    return 0;
  case WM_NCCALCSIZE: {
    if (!wp)
      break;
    auto *params = reinterpret_cast<NCCALCSIZE_PARAMS *>(lp);
    LONG top = params->rgrc[0].top;
    DefWindowProc(hwnd, msg, wp, lp);
    params->rgrc[0].top = top + (IsZoomed(hwnd) ? ResizeBorder(hwnd) : 0);
    return 0;
  }
  case WM_NCHITTEST: {
    LRESULT hit = DefWindowProc(hwnd, msg, wp, lp);
    if (hit != HTCLIENT)
      return hit;
    return HitTest(hwnd, lp);
  }
  case WM_NCMOUSEMOVE: {
    if (g_app.titleBar.SetHovered(CaptionAt(hwnd, lp))) {
      TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE | TME_NONCLIENT, hwnd};
      TrackMouseEvent(&track);
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    break;
  }
  case WM_NCMOUSELEAVE:
    if (g_app.titleBar.SetHovered(apo::CaptionButton::None) |
        g_app.titleBar.SetPressed(apo::CaptionButton::None))
      InvalidateRect(hwnd, nullptr, FALSE);
    return 0;
  case WM_NCLBUTTONDOWN:
  case WM_NCLBUTTONDBLCLK: {
    apo::CaptionButton button = CaptionAt(hwnd, lp);
    if (button == apo::CaptionButton::None)
      break;
    g_app.titleBar.SetPressed(button);
    InvalidateRect(hwnd, nullptr, FALSE);
    return 0;
  }
  case WM_NCLBUTTONUP: {
    apo::CaptionButton button = CaptionAt(hwnd, lp);
    apo::CaptionButton pressed = g_app.titleBar.Pressed();
    g_app.titleBar.SetPressed(apo::CaptionButton::None);
    if (pressed == apo::CaptionButton::None)
      break;
    InvalidateRect(hwnd, nullptr, FALSE);
    if (button == pressed)
      PressCaption(hwnd, button);
    return 0;
  }
  case WM_ACTIVATE:
    if (LOWORD(wp) != WA_INACTIVE && g_app.view)
      CheckConfig(hwnd);
    InvalidateRect(hwnd, nullptr, FALSE);
    break;
  case WM_SETTINGCHANGE:
    if (lp &&
        wcscmp(reinterpret_cast<LPCWSTR>(lp), L"ImmersiveColorSet") == 0) {
      ApplyAppearance(hwnd);
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    return 0;
  case WM_DWMCOLORIZATIONCOLORCHANGED:
    ApplyAppearance(hwnd);
    InvalidateRect(hwnd, nullptr, FALSE);
    return 0;
  case WM_GETMINMAXINFO: {
    UINT dpi = GetDpiForWindow(hwnd);
    auto *info = reinterpret_cast<MINMAXINFO *>(lp);
    info->ptMinTrackSize.x = MulDiv(480, dpi, 96);
    info->ptMinTrackSize.y = MulDiv(440, dpi, 96);
    return 0;
  }
  case WM_SIZE:
    g_app.renderer.Resize(LOWORD(lp), HIWORD(lp));
    if (g_app.view) {
      UpdateSpectrum(hwnd);
      if (wp != SIZE_MINIMIZED && IsWindowVisible(hwnd)) {
        Draw(hwnd);
        ValidateRect(hwnd, nullptr);
      }
    }
    return 0;
  case WM_MOUSEMOVE: {
    bool cleared = g_app.titleBar.SetHovered(apo::CaptionButton::None);
    AfterInput(hwnd, g_app.view->OnMouseMove(ToDips(GET_X_LPARAM(lp)),
                                             ViewY(GET_Y_LPARAM(lp))) ||
                         cleared);
    return 0;
  }
  case WM_LBUTTONDOWN:
    SetFocus(hwnd);
    AfterInput(hwnd, g_app.view->OnMouseDown(ToDips(GET_X_LPARAM(lp)),
                                             ViewY(GET_Y_LPARAM(lp))));
    if (g_app.view->Dragging())
      SetCapture(hwnd);
    return 0;
  case WM_LBUTTONUP:
    if (GetCapture() == hwnd)
      ReleaseCapture();
    AfterInput(hwnd, g_app.view->OnMouseUp());
    return 0;
  case WM_CAPTURECHANGED:
    AfterInput(hwnd, g_app.view->OnMouseUp());
    return 0;
  case WM_MOUSEWHEEL: {
    POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    ScreenToClient(hwnd, &p);
    float notches =
        GET_WHEEL_DELTA_WPARAM(wp) / static_cast<float>(WHEEL_DELTA);
    AfterInput(hwnd, g_app.view->OnWheel(ToDips(p.x), ViewY(p.y), notches));
    return 0;
  }
  case WM_KEYDOWN:
  case WM_SYSKEYDOWN:
    if (g_app.view->CapturingHotkey()) {
      uint32_t mods = 0;
      if (GetKeyState(VK_CONTROL) < 0)
        mods |= MOD_CONTROL;
      if (GetKeyState(VK_MENU) < 0)
        mods |= MOD_ALT;
      if (GetKeyState(VK_SHIFT) < 0)
        mods |= MOD_SHIFT;
      if (GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0)
        mods |= MOD_WIN;
      AfterInput(hwnd, g_app.view->OnHotkeyKey(static_cast<UINT>(wp), mods));
      if (!g_app.view->CapturingHotkey() && !g_app.captureTarget)
        InvalidateRect(hwnd, nullptr, FALSE);
      return 0;
    }
    if (msg == WM_SYSKEYDOWN)
      break;
    if (wp == VK_OEM_COMMA && !g_app.view->Editing() &&
        GetKeyState(VK_CONTROL) < 0) {
      ShowSettings(hwnd);
      return 0;
    }
    if (wp == 'B' && !g_app.view->Editing() && GetKeyState(VK_CONTROL) >= 0) {
      if (!(lp & (1 << 30)))
        SetComparing(hwnd, true);
      return 0;
    }
    AfterInput(hwnd, g_app.view->OnKey(wp, GetKeyState(VK_SHIFT) < 0,
                                       GetKeyState(VK_CONTROL) < 0));
    return 0;
  case WM_COPYDATA: {
    const auto *data = reinterpret_cast<const COPYDATASTRUCT *>(lp);
    if (!data || data->dwData != kApplyPresetData || !data->lpData ||
        data->cbData < 2 || data->cbData > 1024 || g_app.profilePath.empty())
      return FALSE;
    std::wstring name(static_cast<const wchar_t *>(data->lpData),
                      data->cbData / sizeof(wchar_t) - 1);
    if (name.find(L'\0') != std::wstring::npos || !apo::IsValidPresetName(name))
      return FALSE;
    ApplyPreset(hwnd, name);
    AfterInput(hwnd, true);
    return TRUE;
  }
  case WM_HOTKEY:
    if (wp == kPowerHotkeyId) {
      g_app.view->SetEnabled(!g_app.view->GetProfile().enabled);
    } else if (wp >= kFirstPresetHotkeyId &&
               wp - kFirstPresetHotkeyId < g_app.settings.presets.size() &&
               !g_app.profilePath.empty()) {
      ApplyPreset(
          hwnd,
          FromUtf8(g_app.settings.presets[wp - kFirstPresetHotkeyId].preset));
    }
    AfterInput(hwnd, true);
    return 0;
  case WM_KEYUP:
    if (wp == 'B')
      SetComparing(hwnd, false);
    return 0;
  case WM_KILLFOCUS:
    SetComparing(hwnd, false);
    break;
  case WM_CHAR:
    if ((wp == 'b' || wp == 'B') && g_app.comparing)
      return 0;
    AfterInput(hwnd, g_app.view->OnChar(static_cast<wchar_t>(wp)));
    return 0;
  case WM_LBUTTONDBLCLK:
    SetFocus(hwnd);
    AfterInput(hwnd, g_app.view->OnDoubleClick(ToDips(GET_X_LPARAM(lp)),
                                               ViewY(GET_Y_LPARAM(lp))));
    if (g_app.view->Dragging())
      SetCapture(hwnd);
    return 0;
  case WM_SHOWWINDOW:
    PostMessageW(hwnd, WM_APP + 2, 0, 0);
    break;
  case WM_APP + 2:
    UpdateSpectrum(hwnd);
    return 0;
  case kUpdateChecked: {
    std::unique_ptr<UpdateResult> result(reinterpret_cast<UpdateResult *>(lp));
    if (result->release)
      g_app.update = result->release;
    if (!result->manual)
      return 0;
    if (!result->release)
      ShowError(hwnd, L"Couldn't check for updates. Check your internet "
                      L"connection.");
    else if (HasUpdate())
      InstallUpdate(hwnd);
    else
      MessageBoxW(hwnd, L"You have the latest version of ApoGUI.", L"ApoGUI",
                  MB_OK | MB_ICONINFORMATION);
    return 0;
  }
  case kUpdateDownloaded: {
    std::unique_ptr<std::wstring> error(reinterpret_cast<std::wstring *>(lp));
    FinishUpdate(hwnd, *error);
    return 0;
  }
  case kPluginEdited: {
    std::unique_ptr<PluginEdit> edit(reinterpret_cast<PluginEdit *>(lp));
    FinishPluginEdit(hwnd, *edit);
    AfterInput(hwnd, true);
    return 0;
  }
  case kDevicesChanged:
    SetTimer(hwnd, kDevicesTimer, kDevicesDelayMs, nullptr);
    return 0;
  case WM_TIMER:
    if (wp == kSpectrumTimer && g_app.capture) {
      bool idle = g_app.capture->Silent() && !g_app.view->SpectrumVisible();
      if (idle != g_app.spectrumIdle) {
        g_app.spectrumIdle = idle;
        SetTimer(hwnd, kSpectrumTimer,
                 idle ? kSpectrumIdleIntervalMs : kSpectrumIntervalMs, nullptr);
      }
      if (idle)
        return 0;
      if (g_app.view->SetSpectrum(g_app.capture->Bands(
              kSpectrumBands, apo::kCurveMinHz, apo::kCurveMaxHz)))
        InvalidateRect(hwnd, nullptr, FALSE);
      return 0;
    }
    if (wp == kDevicesTimer) {
      KillTimer(hwnd, kDevicesTimer);
      if (KillTimer(hwnd, kSaveTimer))
        SaveNow();
      FollowDefaultDevice();
      CheckConfig(hwnd);
      if (g_app.capture)
        g_app.capture->Restart();
      InvalidateRect(hwnd, nullptr, FALSE);
      return 0;
    }
    if (wp == kSaveTimer) {
      KillTimer(hwnd, kSaveTimer);
      SaveNow();
      CheckConfig(hwnd);
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    return 0;
  case WM_CLOSE:
    if (KillTimer(hwnd, kSaveTimer))
      SaveNow();
    if (!g_app.quitting) {
      ShowWindow(hwnd, SW_HIDE);
      return 0;
    }
    DestroyWindow(hwnd);
    return 0;
  case WM_ENDSESSION:
    if (wp && KillTimer(hwnd, kSaveTimer))
      SaveNow();
    return 0;
  case apo::TrayIcon::kMessage:
    switch (LOWORD(lp)) {
    case WM_LBUTTONUP:
      if (IsWindowVisible(hwnd) && !IsIconic(hwnd))
        ShowWindow(hwnd, SW_HIDE);
      else
        ShowWindowFromTray(hwnd);
      break;
    case WM_CONTEXTMENU:
      ShowTrayMenu(hwnd);
      break;
    }
    return 0;
  case WM_DPICHANGED: {
    g_app.renderer.SetDpi(static_cast<float>(LOWORD(wp)));
    const RECT *r = reinterpret_cast<const RECT *>(lp);
    SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left,
                 r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
    return 0;
  }
  case WM_ERASEBKGND:
    return 1;
  case WM_PAINT:
    ValidateRect(hwnd, nullptr);
    Draw(hwnd);
    return 0;
  case WM_DESTROY:
    KillTimer(hwnd, kSpectrumTimer);
    KillTimer(hwnd, kDevicesTimer);
    ClosePluginEditor();
    StopWatchingDevices();
    g_app.capture.reset();
    g_app.tray.Remove();
    PostQuitMessage(0);
    return 0;
  }
  if (msg == g_app.taskbarCreated && g_app.taskbarCreated != 0) {
    AddTray(hwnd);
    return 0;
  }
  return DefWindowProc(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show)
{
  int argc = 0;
  LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  if (argv && argc == 3 && wcscmp(argv[1], L"--vst-editor") == 0) {
    std::filesystem::path state = argv[2];
    LocalFree(argv);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_UNAWARE_GDISCALED);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    return apo::RunVstEditor(state);
  }

  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  apo::AllowDarkMenus();
  if (argv) {
    for (int i = 1; i < argc; ++i) {
      if (wcscmp(argv[i], L"--tray") == 0) {
        g_app.startHidden = true;
      } else if (wcscmp(argv[i], L"--preset") == 0 && i + 1 < argc) {
        g_app.presetArg = argv[++i];
        g_app.startHidden = true;
      } else {
        g_app.profileArg = argv[i];
      }
    }
    LocalFree(argv);
  }

  if (g_app.profileArg.empty()) {
    g_app.instanceMutex = CreateMutexW(nullptr, TRUE, L"ApoGUI.SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
      if (HWND existing = FindWindowW(L"ApoGUI", nullptr)) {
        if (!g_app.presetArg.empty()) {
          COPYDATASTRUCT data{kApplyPresetData,
                              static_cast<DWORD>((g_app.presetArg.size() + 1) *
                                                 sizeof(wchar_t)),
                              g_app.presetArg.data()};
          SendMessageW(existing, WM_COPYDATA, 0,
                       reinterpret_cast<LPARAM>(&data));
        } else {
          ShowWindow(existing, IsIconic(existing) ? SW_RESTORE : SW_SHOW);
          SetForegroundWindow(existing);
        }
      }
      return 0;
    }
  }

  WNDCLASSW wc = {};
  wc.style = CS_DBLCLKS;
  wc.lpfnWndProc = WndProc;
  wc.hInstance = inst;
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
  wc.lpszClassName = L"ApoGUI";
  RegisterClassW(&wc);

  UINT dpi = GetDpiForSystem();
  HWND hwnd = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP, L"ApoGUI", L"ApoGUI",
                              WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                              MulDiv(1100, dpi, 96), MulDiv(680, dpi, 96),
                              nullptr, nullptr, inst, nullptr);
  if (!hwnd)
    return 1;
  if (!g_app.startHidden)
    ShowWindow(hwnd, show);

  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  return 0;
}