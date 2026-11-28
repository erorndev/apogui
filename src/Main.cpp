#include "core/ApoInstall.h"
#include "core/AudioDevices.h"
#include "core/ConfigFile.h"
#include "core/PeaceImport.h"
#include "core/Presets.h"
#include "ui/Channels.h"
#include "core/FirstRun.h"
#include "core/Profile.h"
#include "ui/Appearance.h"
#include "ui/MainView.h"
#include "ui/Renderer.h"
#include "ui/Text.h"
#include "ui/TitleBar.h"
#include "ui/TrayIcon.h"

#include <windows.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <windowsx.h>
#include <wrl/client.h>

#include <cwchar>

#include <algorithm>
#include <filesystem>
#include <format>
#include <memory>
#include <string>

namespace {

std::filesystem::path g_profileArg;

std::wstring Widen(const std::string &s) {
  int size = MultiByteToWideChar(CP_ACP, 0, s.data(),
                                 static_cast<int>(s.size()), nullptr, 0);
  std::wstring out(size, L'\0');
  MultiByteToWideChar(CP_ACP, 0, s.data(), static_cast<int>(s.size()),
                      out.data(), size);
  return out;
}

void OfferFirstTimeSetup(HWND hwnd, const std::filesystem::path &dir) {
  std::wstring prompt =
      L"ApoGUI will import your current Equalizer APO settings into "
      L"apogui.yaml and point config.txt to apogui.txt.\n\n"
      L"Your current config.txt is saved as config.txt.apogui-backup, and "
      L"files like peace.txt are left untouched.\n\nContinue?";
  if (MessageBoxW(hwnd, prompt.c_str(), L"ApoGUI",
                  MB_YESNO | MB_ICONQUESTION) != IDYES)
    return;

  if (auto error = apo::RunFirstTimeSetup(dir))
    MessageBoxW(hwnd, Widen(*error).c_str(), L"ApoGUI",
                MB_OK | MB_ICONWARNING);
}

constexpr UINT_PTR kSaveTimer = 1;
constexpr UINT kSaveDelayMs = 300;

std::filesystem::path g_profilePath;

std::unique_ptr<apo::MainView> CreateView(HWND hwnd) {
  std::filesystem::path path = g_profileArg;
  if (path.empty()) {
    auto dir = apo::FindConfigDirectory();
    if (!dir)
      return std::make_unique<apo::MainView>(apo::Profile{},
                                             L"Equalizer APO not found");
    path = *dir / apo::kProfileFile;
    if (!std::filesystem::exists(path))
      OfferFirstTimeSetup(hwnd, *dir);
  }

  if (!std::filesystem::exists(path))
    return std::make_unique<apo::MainView>(
        apo::Profile{}, L"No profile yet. Your Equalizer APO settings "
                        L"weren't imported.");

  auto profile = apo::LoadProfile(path);
  if (!profile)
    return std::make_unique<apo::MainView>(
        apo::Profile{},
        L"apogui.yaml couldn't be read. Check the file for errors.");

  g_profilePath = path;
  return std::make_unique<apo::MainView>(std::move(*profile), L"");
}

apo::Renderer g_renderer;
apo::Text g_text;
std::unique_ptr<apo::MainView> g_view;
apo::TitleBar g_titleBar;
apo::Palette g_palette;

void SaveNow() {
  if (g_profilePath.empty())
    return;
  const apo::Profile &profile = g_view->GetProfile();
  std::filesystem::path apoFile = g_profilePath.parent_path() / apo::kApoFile;
  bool saved = apo::SaveProfile(g_profilePath, profile) &&
               apo::SaveConfig(apoFile, apo::ToApoConfig(profile));
  g_view->SetMessage(saved ? L""
                           : L"Couldn't save. Check that the Equalizer APO "
                             L"config folder is writable.");
}

void HandleAction(HWND hwnd, const apo::ViewAction &action);

apo::TrayIcon g_tray;
bool g_quitting = false;
UINT g_taskbarCreated = 0;

std::wstring TrayTip() {
  std::wstring preset = g_view->PresetName();
  std::wstring tip = L"ApoGUI";
  if (!preset.empty())
    tip += L": " + preset;
  if (!g_view->GetProfile().enabled)
    tip += L" (off)";
  return tip;
}

void AddTray(HWND hwnd) {
  HICON icon = static_cast<HICON>(LoadImageW(
      GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON,
      GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
  if (!icon)
    icon = LoadIcon(nullptr, IDI_APPLICATION);
  g_tray.Add(hwnd, icon, TrayTip());
}

void AfterInput(HWND hwnd, bool redraw) {
  if (auto action = g_view->TakeAction()) {
    InvalidateRect(hwnd, nullptr, FALSE);
    UpdateWindow(hwnd);
    HandleAction(hwnd, *action);
    redraw = true;
  }
  if (g_view->TakeEdited())
    SetTimer(hwnd, kSaveTimer, kSaveDelayMs, nullptr);
  if (redraw)
    InvalidateRect(hwnd, nullptr, FALSE);
  g_tray.Update(TrayTip());
}

float ToDips(int pixels) {
  return pixels * 96.0f / g_renderer.Dpi();
}

float ViewY(int pixels) {
  return ToDips(pixels) - apo::theme::kTitleBarHeight;
}

void ApplyAppearance(HWND hwnd) {
  g_palette = apo::SystemPalette();
  g_view->SetPalette(g_palette);
  apo::ApplyWindowAppearance(hwnd, g_palette);
}

int ResizeBorder(HWND hwnd) {
  UINT dpi = GetDpiForWindow(hwnd);
  return GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) +
         GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
}

float ClientWidthDips(HWND hwnd) {
  RECT r;
  GetClientRect(hwnd, &r);
  return ToDips(r.right - r.left);
}

apo::CaptionButton CaptionAt(HWND hwnd, LPARAM lp) {
  POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
  ScreenToClient(hwnd, &p);
  return g_titleBar.ButtonAt(ToDips(p.x), ToDips(p.y), ClientWidthDips(hwnd));
}

LRESULT HitTest(HWND hwnd, LPARAM lp) {
  POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
  ScreenToClient(hwnd, &p);
  if (!IsZoomed(hwnd) && p.y >= 0 && p.y < ResizeBorder(hwnd))
    return HTTOP;
  if (ToDips(p.y) >= apo::theme::kTitleBarHeight)
    return HTCLIENT;
  switch (g_titleBar.ButtonAt(ToDips(p.x), ToDips(p.y),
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

void PressCaption(HWND hwnd, apo::CaptionButton button) {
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

std::filesystem::path PresetFolder() {
  return g_profilePath.parent_path() / apo::kPresetFolder;
}

void RefreshPresets() {
  if (!g_profilePath.empty())
    g_view->SetPresetNames(apo::ListPresets(PresetFolder()));
}

void ShowError(HWND hwnd, const std::wstring &message) {
  MessageBoxW(hwnd, message.c_str(), L"ApoGUI", MB_OK | MB_ICONWARNING);
}

void CheckConfig(HWND hwnd) {
  if (g_profilePath.empty())
    return;
  if (g_view->SetConfigWarning(!apo::UsesApoGui(g_profilePath.parent_path())))
    InvalidateRect(hwnd, nullptr, FALSE);
}

UINT ShowMenu(HWND hwnd, HMENU menu, const D2D1_RECT_F &anchor) {
  float scale = g_renderer.Dpi() / 96.0f;
  POINT p{static_cast<LONG>(anchor.left * scale),
          static_cast<LONG>((anchor.bottom + apo::theme::kTitleBarHeight) *
                            scale)};
  ClientToScreen(hwnd, &p);
  UINT id = static_cast<UINT>(TrackPopupMenuEx(
      menu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, p.x, p.y, hwnd,
      nullptr));
  DestroyMenu(menu);
  return id;
}

std::optional<std::filesystem::path> PickFile(HWND hwnd, bool save,
                                              const std::wstring &name) {
  using Microsoft::WRL::ComPtr;
  ComPtr<IFileDialog> dialog;
  if (FAILED(CoCreateInstance(save ? CLSID_FileSaveDialog
                                   : CLSID_FileOpenDialog,
                              nullptr, CLSCTX_INPROC_SERVER,
                              IID_PPV_ARGS(&dialog))))
    return std::nullopt;
  COMDLG_FILTERSPEC openFilters[] = {
      {L"Equalizer APO or Peace files", L"*.txt;*.peace"},
      {L"All files", L"*.*"}};
  COMDLG_FILTERSPEC saveFilters[] = {{L"Equalizer APO config", L"*.txt"},
                                     {L"All files", L"*.*"}};
  dialog->SetFileTypes(2, save ? saveFilters : openFilters);
  dialog->SetDefaultExtension(L"txt");
  if (save)
    dialog->SetFileName(name.c_str());
  ComPtr<IShellItem> item;
  PWSTR path = nullptr;
  if (FAILED(dialog->Show(hwnd)) || FAILED(dialog->GetResult(&item)) ||
      FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)))
    return std::nullopt;
  std::filesystem::path result = path;
  CoTaskMemFree(path);
  return result;
}

enum PresetCommand : UINT {
  kSave = 1,
  kSaveAs,
  kRename,
  kDelete,
  kImport,
  kExport,
  kImportPeace,
  kFirstPreset = 1000,
};

void ImportPeacePresets(HWND hwnd) {
  std::filesystem::path dir = g_profilePath.parent_path();
  std::vector<std::wstring> existing = apo::ListPresets(PresetFolder());
  int added = 0;
  int skipped = 0;
  int partial = 0;
  std::error_code ec;
  for (const auto &entry : std::filesystem::directory_iterator(dir, ec)) {
    if (entry.path().extension() != L".peace")
      continue;
    std::wstring name = entry.path().stem().wstring();
    bool taken = std::ranges::any_of(existing, [&](const std::wstring &e) {
      return _wcsicmp(e.c_str(), name.c_str()) == 0;
    });
    apo::ImportResult imported = apo::ImportFile(entry.path());
    if (taken || !apo::IsValidPresetName(name) ||
        !apo::SavePreset(PresetFolder(), name, imported.profile)) {
      ++skipped;
      continue;
    }
    ++added;
    if (!imported.unsupported.empty())
      ++partial;
  }
  RefreshPresets();
  std::wstring message = std::format(L"Imported {} Peace presets.", added);
  if (skipped)
    message += std::format(L" {} were skipped because a preset with that "
                           L"name already exists.",
                           skipped);
  if (partial)
    message += std::format(L" {} use per-speaker settings or filter types "
                           L"that weren't imported.",
                           partial);
  MessageBoxW(hwnd, message.c_str(), L"ApoGUI", MB_OK | MB_ICONINFORMATION);
}

void ImportFile(HWND hwnd) {
  auto path = PickFile(hwnd, false, L"");
  if (!path)
    return;
  apo::ImportResult imported = apo::ImportFile(*path);
  if (imported.profile.bands.empty() && imported.profile.preampDb == 0.0) {
    ShowError(hwnd, L"No filters were found in this file.");
    return;
  }
  g_view->ImportProfile(imported.profile);
  if (!imported.unsupported.empty()) {
    std::wstring message = L"Imported. These lines were skipped:\n";
    for (size_t i = 0; i < imported.unsupported.size() && i < 10; ++i)
      message += L"\n" + Widen(imported.unsupported[i]);
    if (imported.unsupported.size() > 10)
      message += L"\n...";
    MessageBoxW(hwnd, message.c_str(), L"ApoGUI", MB_OK | MB_ICONINFORMATION);
  }
}

void ExportFile(HWND hwnd) {
  std::wstring name = g_view->PresetName();
  auto path = PickFile(hwnd, true, (name.empty() ? L"ApoGUI" : name) + L".txt");
  if (!path)
    return;
  apo::Profile profile = apo::EqualizerOnly(g_view->GetProfile());
  if (!apo::SaveConfig(*path, apo::ToApoConfig(profile)))
    ShowError(hwnd, L"Couldn't write " + path->wstring());
}

void ApplyPreset(HWND hwnd, const std::wstring &name) {
  if (auto preset = apo::LoadPreset(PresetFolder(), name))
    g_view->LoadPreset(*preset, name);
  else
    ShowError(hwnd, L"Couldn't read the preset " + name + L".");
}

void ShowWindowFromTray(HWND hwnd) {
  ShowWindow(hwnd, IsIconic(hwnd) ? SW_RESTORE : SW_SHOW);
  SetForegroundWindow(hwnd);
}

enum TrayCommand : UINT {
  kTrayOpen = 1,
  kTrayPower,
  kTrayExit,
  kTrayFirstPreset = 1000,
};

void ShowTrayMenu(HWND hwnd) {
  std::vector<std::wstring> names = g_profilePath.empty()
                                        ? std::vector<std::wstring>{}
                                        : apo::ListPresets(PresetFolder());
  std::wstring current = g_view->PresetName();

  HMENU presets = CreatePopupMenu();
  for (size_t i = 0; i < names.size(); ++i)
    AppendMenuW(presets, MF_STRING | (names[i] == current ? MF_CHECKED : 0),
                kTrayFirstPreset + i, names[i].c_str());
  if (names.empty())
    AppendMenuW(presets, MF_STRING | MF_GRAYED, 0, L"No saved presets");

  HMENU menu = CreatePopupMenu();
  AppendMenuW(menu, MF_STRING, kTrayOpen, L"Open ApoGUI");
  SetMenuDefaultItem(menu, kTrayOpen, FALSE);
  AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(menu,
              MF_STRING | (g_view->GetProfile().enabled ? MF_CHECKED : 0),
              kTrayPower, L"Equalizer on");
  AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(presets), L"Presets");
  AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(menu, MF_STRING, kTrayExit, L"Exit");

  POINT p;
  GetCursorPos(&p);
  SetForegroundWindow(hwnd);
  UINT id = static_cast<UINT>(TrackPopupMenuEx(
      menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, p.x, p.y, hwnd,
      nullptr));
  DestroyMenu(menu);

  if (id == kTrayOpen) {
    ShowWindowFromTray(hwnd);
  } else if (id == kTrayPower) {
    g_view->SetEnabled(!g_view->GetProfile().enabled);
  } else if (id == kTrayExit) {
    g_quitting = true;
    PostMessageW(hwnd, WM_CLOSE, 0, 0);
  } else if (id >= kTrayFirstPreset && id - kTrayFirstPreset < names.size()) {
    ApplyPreset(hwnd, names[id - kTrayFirstPreset]);
  }
  AfterInput(hwnd, true);
}

void ShowPresetMenu(HWND hwnd, const D2D1_RECT_F &anchor) {
  bool storage = !g_profilePath.empty();
  std::vector<std::wstring> names =
      storage ? apo::ListPresets(PresetFolder()) : std::vector<std::wstring>{};
  g_view->SetPresetNames(names);
  std::wstring current = g_view->PresetName();
  bool hasCurrent = storage && !current.empty();

  HMENU menu = CreatePopupMenu();
  for (size_t i = 0; i < names.size(); ++i)
    AppendMenuW(menu, MF_STRING | (names[i] == current ? MF_CHECKED : 0),
                kFirstPreset + i, names[i].c_str());
  if (names.empty())
    AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, L"No saved presets");
  AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(menu, MF_STRING | (hasCurrent ? 0 : MF_GRAYED), kSave, L"Save");
  AppendMenuW(menu, MF_STRING | (storage ? 0 : MF_GRAYED), kSaveAs,
              L"Save as new preset...");
  AppendMenuW(menu, MF_STRING | (hasCurrent ? 0 : MF_GRAYED), kRename,
              L"Rename...");
  AppendMenuW(menu, MF_STRING | (hasCurrent ? 0 : MF_GRAYED), kDelete,
              L"Delete");
  AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(menu, MF_STRING, kImport, L"Import from file...");
  AppendMenuW(menu, MF_STRING, kExport, L"Export to file...");
  AppendMenuW(menu, MF_STRING | (storage ? 0 : MF_GRAYED), kImportPeace,
              L"Import Peace presets");

  UINT id = ShowMenu(hwnd, menu, anchor);
  if (id >= kFirstPreset && id - kFirstPreset < names.size()) {
    ApplyPreset(hwnd, names[id - kFirstPreset]);
    return;
  }
  switch (id) {
  case kSave:
    if (!apo::SavePreset(PresetFolder(), current, g_view->GetProfile()))
      ShowError(hwnd, L"Couldn't save the preset.");
    break;
  case kSaveAs:
    g_view->BeginNameEdit(false);
    break;
  case kRename:
    g_view->BeginNameEdit(true);
    break;
  case kDelete: {
    std::wstring prompt =
        L"Delete the preset \"" + current + L"\"? This can't be undone.";
    if (MessageBoxW(hwnd, prompt.c_str(), L"ApoGUI",
                    MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
      break;
    if (apo::DeletePreset(PresetFolder(), current))
      g_view->SetPresetName(L"");
    else
      ShowError(hwnd, L"Couldn't delete the preset.");
    RefreshPresets();
    break;
  }
  case kImport:
    ImportFile(hwnd);
    break;
  case kExport:
    ExportFile(hwnd);
    break;
  case kImportPeace:
    ImportPeacePresets(hwnd);
    break;
  default:
    break;
  }
}

void ShowDeviceMenu(HWND hwnd, const D2D1_RECT_F &anchor) {
  std::vector<apo::AudioDevice> devices = apo::ListOutputDevices();
  const std::string &current = g_view->GetProfile().device;
  bool found = current.empty();

  HMENU menu = CreatePopupMenu();
  AppendMenuW(menu, MF_STRING | (current.empty() ? MF_CHECKED : 0), 1,
              L"All devices");
  AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  for (size_t i = 0; i < devices.size(); ++i) {
    bool same = !current.empty() && apo::SameDevice(current, devices[i].apoName);
    found = found || same;
    AppendMenuW(menu, MF_STRING | (same ? MF_CHECKED : 0), 100 + i,
                devices[i].name.c_str());
  }
  if (!found)
    AppendMenuW(menu, MF_STRING | MF_CHECKED | MF_GRAYED, 0,
                L"Saved device (not connected)");

  UINT id = ShowMenu(hwnd, menu, anchor);
  if (id == 1)
    g_view->SetDevice("");
  else if (id >= 100 && id - 100 < devices.size() &&
           !apo::SameDevice(current, devices[id - 100].apoName))
    g_view->SetDevice(devices[id - 100].apoName);
}

void ShowChannelMenu(HWND hwnd, const D2D1_RECT_F &anchor) {
  const std::string &current = g_view->GetProfile().channel;
  HMENU menu = CreatePopupMenu();
  bool found = false;
  for (size_t i = 0; i < std::size(apo::kChannels); ++i) {
    bool same = current == apo::kChannels[i].code;
    found = found || same;
    AppendMenuW(menu, MF_STRING | (same ? MF_CHECKED : 0), 1 + i,
                apo::kChannels[i].label);
    if (i == 0)
      AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  }
  if (!found)
    AppendMenuW(menu, MF_STRING | MF_CHECKED | MF_GRAYED, 0,
                apo::ChannelText(current).c_str());
  UINT id = ShowMenu(hwnd, menu, anchor);
  if (id >= 1 && id - 1 < std::size(apo::kChannels))
    g_view->SetChannel(apo::kChannels[id - 1].code);
}

void HandleAction(HWND hwnd, const apo::ViewAction &action) {
  using Kind = apo::ViewAction::Kind;
  switch (action.kind) {
  case Kind::PresetMenu:
    ShowPresetMenu(hwnd, action.anchor);
    break;
  case Kind::DeviceMenu:
    ShowDeviceMenu(hwnd, action.anchor);
    break;
  case Kind::ChannelMenu:
    ShowChannelMenu(hwnd, action.anchor);
    break;
  case Kind::FixConfig:
    if (auto error = apo::PointConfigToApoGui(g_profilePath.parent_path()))
      ShowError(hwnd, Widen(*error));
    CheckConfig(hwnd);
    break;
  case Kind::SaveAs:
    if (apo::SavePreset(PresetFolder(), action.name, g_view->GetProfile()))
      g_view->SetPresetName(action.name);
    else
      ShowError(hwnd, L"Couldn't save the preset.");
    RefreshPresets();
    break;
  case Kind::Rename:
    if (apo::RenamePreset(PresetFolder(), g_view->PresetName(), action.name))
      g_view->SetPresetName(action.name);
    else
      ShowError(hwnd, L"Couldn't rename the preset.");
    RefreshPresets();
    break;
  }
}

void Draw(HWND hwnd) {
  ID2D1DeviceContext *ctx = g_renderer.Context();
  D2D1_SIZE_F size = ctx->GetSize();
  float top = apo::theme::kTitleBarHeight;
  g_view->Arrange(size.width, size.height - top);

  g_renderer.BeginFrame();
  ctx->SetTransform(D2D1::Matrix3x2F::Translation(0.0f, top));
  g_view->Draw(ctx, g_text);
  ctx->SetTransform(D2D1::Matrix3x2F::Identity());
  g_titleBar.Draw(ctx, g_text, g_palette, size.width, IsZoomed(hwnd),
                  GetActiveWindow() == hwnd);
  g_renderer.EndFrame();
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
  case WM_CREATE:
    if (!g_renderer.Initialize(hwnd) || !g_text.Initialize())
      return -1;
    g_view = CreateView(hwnd);
    RefreshPresets();
    CheckConfig(hwnd);
    ApplyAppearance(hwnd);
    g_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    AddTray(hwnd);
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
    if (g_titleBar.SetHovered(CaptionAt(hwnd, lp))) {
      TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE | TME_NONCLIENT, hwnd};
      TrackMouseEvent(&track);
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    break;
  }
  case WM_NCMOUSELEAVE:
    if (g_titleBar.SetHovered(apo::CaptionButton::None) |
        g_titleBar.SetPressed(apo::CaptionButton::None))
      InvalidateRect(hwnd, nullptr, FALSE);
    return 0;
  case WM_NCLBUTTONDOWN:
  case WM_NCLBUTTONDBLCLK: {
    apo::CaptionButton button = CaptionAt(hwnd, lp);
    if (button == apo::CaptionButton::None)
      break;
    g_titleBar.SetPressed(button);
    InvalidateRect(hwnd, nullptr, FALSE);
    return 0;
  }
  case WM_NCLBUTTONUP: {
    apo::CaptionButton button = CaptionAt(hwnd, lp);
    apo::CaptionButton pressed = g_titleBar.Pressed();
    g_titleBar.SetPressed(apo::CaptionButton::None);
    if (pressed == apo::CaptionButton::None)
      break;
    InvalidateRect(hwnd, nullptr, FALSE);
    if (button == pressed)
      PressCaption(hwnd, button);
    return 0;
  }
  case WM_ACTIVATE:
    if (LOWORD(wp) != WA_INACTIVE && g_view)
      CheckConfig(hwnd);
    InvalidateRect(hwnd, nullptr, FALSE);
    break;
  case WM_SETTINGCHANGE:
    if (lp && wcscmp(reinterpret_cast<LPCWSTR>(lp), L"ImmersiveColorSet") == 0) {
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
    g_renderer.Resize(LOWORD(lp), HIWORD(lp));
    return 0;
  case WM_MOUSEMOVE: {
    bool cleared = g_titleBar.SetHovered(apo::CaptionButton::None);
    AfterInput(hwnd, g_view->OnMouseMove(ToDips(GET_X_LPARAM(lp)),
                                         ViewY(GET_Y_LPARAM(lp))) ||
                         cleared);
    return 0;
  }
  case WM_LBUTTONDOWN:
    SetFocus(hwnd);
    AfterInput(hwnd, g_view->OnMouseDown(ToDips(GET_X_LPARAM(lp)),
                                         ViewY(GET_Y_LPARAM(lp))));
    if (g_view->Dragging())
      SetCapture(hwnd);
    return 0;
  case WM_LBUTTONUP:
    if (GetCapture() == hwnd)
      ReleaseCapture();
    AfterInput(hwnd, g_view->OnMouseUp());
    return 0;
  case WM_CAPTURECHANGED:
    AfterInput(hwnd, g_view->OnMouseUp());
    return 0;
  case WM_MOUSEWHEEL: {
    POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    ScreenToClient(hwnd, &p);
    float notches = GET_WHEEL_DELTA_WPARAM(wp) / static_cast<float>(WHEEL_DELTA);
    AfterInput(hwnd, g_view->OnWheel(ToDips(p.x), ViewY(p.y), notches));
    return 0;
  }
  case WM_KEYDOWN:
    AfterInput(hwnd, g_view->OnKey(wp, GetKeyState(VK_SHIFT) < 0,
                                   GetKeyState(VK_CONTROL) < 0));
    return 0;
  case WM_CHAR:
    AfterInput(hwnd, g_view->OnChar(static_cast<wchar_t>(wp)));
    return 0;
  case WM_LBUTTONDBLCLK:
    AfterInput(hwnd, g_view->OnDoubleClick(ToDips(GET_X_LPARAM(lp)),
                                           ViewY(GET_Y_LPARAM(lp))));
    return 0;
  case WM_TIMER:
    if (wp == kSaveTimer) {
      KillTimer(hwnd, kSaveTimer);
      SaveNow();
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    return 0;
  case WM_CLOSE:
    if (KillTimer(hwnd, kSaveTimer))
      SaveNow();
    if (!g_quitting) {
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
    g_renderer.SetDpi(static_cast<float>(LOWORD(wp)));
    const RECT *r = reinterpret_cast<const RECT *>(lp);
    SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left,
                 r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
    return 0;
  }
  case WM_PAINT:
    ValidateRect(hwnd, nullptr);
    Draw(hwnd);
    return 0;
  case WM_DESTROY:
    g_tray.Remove();
    PostQuitMessage(0);
    return 0;
  }
  if (msg == g_taskbarCreated && g_taskbarCreated != 0) {
    AddTray(hwnd);
    return 0;
  }
  return DefWindowProc(hwnd, msg, wp, lp);
}

}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  apo::AllowDarkMenus();

  int argc = 0;
  LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  if (argv) {
    if (argc > 1)
      g_profileArg = argv[1];
    LocalFree(argv);
  }

  if (g_profileArg.empty()) {
    CreateMutexW(nullptr, TRUE, L"ApoGUI.SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
      if (HWND existing = FindWindowW(L"ApoGUI", nullptr)) {
        ShowWindow(existing, IsIconic(existing) ? SW_RESTORE : SW_SHOW);
        SetForegroundWindow(existing);
      }
      return 0;
    }
  }

  WNDCLASSW wc = {};
  wc.style = CS_DBLCLKS;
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
