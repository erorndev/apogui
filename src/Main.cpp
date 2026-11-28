#include "core/ApoInstall.h"
#include "core/AudioDevices.h"
#include "core/AutoEq.h"
#include "core/Http.h"
#include "core/TextFile.h"
#include "core/Update.h"
#include "core/VstPlugin.h"
#include "ui/VstHost.h"
#include "core/ConfigFile.h"
#include "core/DeviceProfiles.h"
#include "core/PeaceImport.h"
#include "core/Presets.h"
#include "core/Settings.h"
#include "ui/Channels.h"
#include "ui/LoopbackCapture.h"
#include "ui/ResponseCurve.h"
#include "core/FirstRun.h"
#include "core/Profile.h"
#include "ui/Appearance.h"
#include "ui/MainView.h"
#include "ui/PopupMenu.h"
#include "ui/Renderer.h"
#include "ui/Text.h"
#include "ui/TitleBar.h"
#include "ui/TrayIcon.h"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <windowsx.h>
#include <wrl/client.h>

#include <mmdeviceapi.h>

#include <atomic>
#include <cwchar>
#include <fstream>
#include <thread>

#include <algorithm>
#include <filesystem>
#include <format>
#include <memory>
#include <string>

#pragma comment(linker, "\"/manifestdependency:type='win32' \
name='Microsoft.Windows.Common-Controls' version='6.0.0.0' \
processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace {

std::filesystem::path g_profileArg;
bool g_startHidden = false;
bool g_comparing = false;
std::wstring g_presetArg;
constexpr ULONG_PTR kApplyPresetData = 0x41504F47;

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
apo::Profile g_generic;
HANDLE g_instanceMutex = nullptr;
std::optional<apo::Release> g_update;
struct UpdateResult {
  std::optional<apo::Release> release;
  bool manual = false;
};
constexpr UINT kUpdateChecked = WM_APP + 4;
constexpr UINT kUpdateDownloaded = WM_APP + 5;
bool g_downloading = false;
constexpr UINT kDevicesChanged = WM_APP + 3;
constexpr UINT_PTR kSpectrumTimer = 2;
constexpr UINT kSpectrumIntervalMs = 33;
constexpr size_t kSpectrumBands = 160;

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
  if (apo::MigrateLegacyDevice(path.parent_path(), *profile))
    apo::SaveProfile(path, *profile);
  g_generic = *profile;
  return std::make_unique<apo::MainView>(std::move(*profile), L"");
}

apo::Renderer g_renderer;
apo::Text g_text;
std::unique_ptr<apo::MainView> g_view;
apo::TitleBar g_titleBar;
apo::Palette g_palette;

std::filesystem::path ConfigDir() { return g_profilePath.parent_path(); }

bool WriteApoFile() {
  std::vector<std::string> active;
  for (const apo::AudioDevice &device : apo::ListOutputDevices())
    active.push_back(device.apoName);
  return apo::SaveConfig(
      ConfigDir() / apo::kApoFile,
      apo::BuildApoConfig(g_generic, apo::LoadDeviceProfiles(ConfigDir()),
                          active, g_generic.enabled && !g_comparing));
}

void SaveNow() {
  if (g_profilePath.empty())
    return;
  apo::Profile profile = g_view->GetProfile();
  bool saved = true;
  if (profile.device.empty()) {
    g_generic = profile;
  } else {
    g_generic.enabled = profile.enabled;
    saved = apo::SaveProfile(apo::DeviceProfilePath(ConfigDir(), profile.device),
                             profile);
  }
  saved = saved && apo::SaveProfile(g_profilePath, g_generic) && WriteApoFile();
  g_view->SetMessage(saved ? L""
                           : L"Couldn't save. Check that the Equalizer APO "
                             L"config folder is writable.");
}

void EditDevice(const std::string &device) {
  if (g_profilePath.empty() || device == g_view->GetProfile().device)
    return;
  SaveNow();
  apo::Profile next = g_generic;
  if (!device.empty()) {
    auto saved =
        apo::LoadProfile(apo::DeviceProfilePath(ConfigDir(), device));
    next = saved ? *saved : g_view->GetProfile();
    next.device = device;
  }
  next.enabled = g_generic.enabled;
  g_view->SwitchProfile(std::move(next));
  SaveNow();
}

void RemoveDeviceEq(const std::string &device) {
  std::error_code ec;
  std::filesystem::remove(apo::DeviceProfilePath(ConfigDir(), device), ec);
  apo::Profile next = g_generic;
  g_view->SwitchProfile(std::move(next));
  SaveNow();
}

bool HasDeviceEq(const std::string &device) {
  std::error_code ec;
  return std::filesystem::exists(apo::DeviceProfilePath(ConfigDir(), device),
                                 ec);
}

void FollowDefaultDevice() {
  if (g_profilePath.empty())
    return;
  auto device = apo::DefaultOutputDevice();
  std::string target =
      device && HasDeviceEq(device->apoName) ? device->apoName : std::string();
  const std::string &current = g_view->GetProfile().device;
  if (target.empty() ? !current.empty() : !apo::SameDevice(current, target))
    EditDevice(target);
  else
    WriteApoFile();
}

class DeviceWatcher : public IMMNotificationClient {
public:
  explicit DeviceWatcher(HWND hwnd) : hwnd_(hwnd) {}
  ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
  ULONG STDMETHODCALLTYPE Release() override { return --refs_; }
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **out) override {
    if (iid == __uuidof(IUnknown) || iid == __uuidof(IMMNotificationClient)) {
      *out = static_cast<IMMNotificationClient *>(this);
      AddRef();
      return S_OK;
    }
    *out = nullptr;
    return E_NOINTERFACE;
  }
  HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole role,
                                                   LPCWSTR) override {
    if (flow == eRender && role == eConsole)
      Post();
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override {
    Post();
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return S_OK; }
  HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return S_OK; }
  HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR,
                                                   const PROPERTYKEY) override {
    return S_OK;
  }

private:
  void Post() { PostMessageW(hwnd_, kDevicesChanged, 0, 0); }
  HWND hwnd_;
  std::atomic<ULONG> refs_{1};
};

Microsoft::WRL::ComPtr<IMMDeviceEnumerator> g_deviceEnumerator;
std::unique_ptr<DeviceWatcher> g_deviceWatcher;

void WatchDevices(HWND hwnd) {
  if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr,
                              CLSCTX_ALL,
                              IID_PPV_ARGS(&g_deviceEnumerator))))
    return;
  g_deviceWatcher = std::make_unique<DeviceWatcher>(hwnd);
  g_deviceEnumerator->RegisterEndpointNotificationCallback(
      g_deviceWatcher.get());
}

void StopWatchingDevices() {
  if (g_deviceEnumerator && g_deviceWatcher)
    g_deviceEnumerator->UnregisterEndpointNotificationCallback(
        g_deviceWatcher.get());
  g_deviceEnumerator.Reset();
  g_deviceWatcher.reset();
}

void HandleAction(HWND hwnd, const apo::ViewAction &action);

void SetComparing(HWND hwnd, bool comparing) {
  if (g_comparing == comparing || g_profilePath.empty())
    return;
  g_comparing = comparing;
  WriteApoFile();
  g_view->SetComparing(comparing);
  InvalidateRect(hwnd, nullptr, FALSE);
}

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

void ShowError(HWND hwnd, const std::wstring &message) {
  MessageBoxW(hwnd, message.c_str(), L"ApoGUI", MB_OK | MB_ICONWARNING);
}

bool ApplyImported(HWND hwnd, const apo::ImportResult &imported,
                   const wchar_t *empty);
std::filesystem::path SettingsPath();

std::wstring FromUtf8(const std::string &s) {
  int size = MultiByteToWideChar(CP_UTF8, 0, s.data(),
                                 static_cast<int>(s.size()), nullptr, 0);
  std::wstring out(size, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()),
                      out.data(), size);
  return out;
}

std::vector<apo::OnlineHeadphone> LoadOnlineIndex() {
  std::filesystem::path cache = SettingsPath().parent_path() / "autoeq-index.md";
  std::error_code ec;
  auto age = std::filesystem::file_time_type::clock::now() -
             std::filesystem::last_write_time(cache, ec);
  if (ec || age > std::chrono::days(7)) {
    if (auto text = apo::HttpGet(std::string(apo::kAutoEqResultsUrl) +
                                 "INDEX.md")) {
      std::filesystem::create_directories(cache.parent_path(), ec);
      apo::WriteTextFileAtomic(cache, *text);
      return apo::ParseAutoEqIndex(*text);
    }
  }
  if (auto text = apo::ReadTextFile(cache))
    return apo::ParseAutoEqIndex(*text);
  return {};
}

struct HeadphonePicker {
  HWND window = nullptr, target = nullptr, search = nullptr, list = nullptr;
  std::vector<std::filesystem::path> files;
  std::vector<apo::HeadphoneEq> eqs;
  std::vector<apo::OnlineHeadphone> online;
  bool isOnline = false;
  std::vector<std::wstring> labels;
  HWND owner = nullptr;
  HBRUSH background = nullptr, field = nullptr;
  HFONT font = nullptr, smallFont = nullptr, iconFont = nullptr;
  size_t targetIndex = 0;
  float scale = 1.0f;
  bool done = false;
};

HeadphonePicker *g_picker = nullptr;
constexpr int kPickerTarget = 10, kPickerSearch = 11, kPickerList = 12;

std::wstring Lower(std::wstring s) {
  CharLowerBuffW(s.data(), static_cast<DWORD>(s.size()));
  return s;
}

void FillPickerList(HeadphonePicker &p) {
  wchar_t buffer[256]{};
  GetWindowTextW(p.search, buffer, 256);
  std::wstring query = Lower(buffer);
  SendMessageW(p.list, WM_SETREDRAW, FALSE, 0);
  SendMessageW(p.list, LB_RESETCONTENT, 0, 0);
  for (size_t i = 0; i < p.labels.size(); ++i) {
    if (!query.empty() && Lower(p.labels[i]).find(query) == std::wstring::npos)
      continue;
    LRESULT row = SendMessageW(p.list, LB_ADDSTRING, 0,
                               reinterpret_cast<LPARAM>(p.labels[i].c_str()));
    SendMessageW(p.list, LB_SETITEMDATA, row, static_cast<LPARAM>(i));
  }
  SendMessageW(p.list, LB_SETCURSEL, 0, 0);
  SendMessageW(p.list, WM_SETREDRAW, TRUE, 0);
  InvalidateRect(p.list, nullptr, TRUE);
}

void LoadPickerTarget(HeadphonePicker &p) {
  size_t index = p.targetIndex;
  if (index > p.files.size())
    return;
  HCURSOR old = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
  p.labels.clear();
  p.isOnline = index == 0;
  if (p.isOnline) {
    if (p.online.empty())
      p.online = LoadOnlineIndex();
    for (const apo::OnlineHeadphone &h : p.online)
      p.labels.push_back(FromUtf8(h.name) + L"\t" + FromUtf8(h.source) +
                         (h.rig.empty() ? L"" : L" on " + FromUtf8(h.rig)));
  } else {
    p.eqs = apo::LoadAutoEq(p.files[index - 1]);
    std::ranges::sort(p.eqs, {}, &apo::HeadphoneEq::name);
    for (const apo::HeadphoneEq &eq : p.eqs)
      p.labels.push_back(Widen(eq.name) + L"\t" + Widen(eq.source) + L", " +
                         Widen(eq.category));
  }
  SetCursor(old);
  if (p.isOnline && p.online.empty())
    ShowError(p.window, L"Couldn't download the AutoEQ list. Check your "
                        L"internet connection, or pick a saved list.");
  FillPickerList(p);
}

void ApplyPickerSelection(HeadphonePicker &p) {
  LRESULT row = SendMessageW(p.list, LB_GETCURSEL, 0, 0);
  if (row == LB_ERR)
    return;
  size_t index =
      static_cast<size_t>(SendMessageW(p.list, LB_GETITEMDATA, row, 0));
  if (p.isOnline) {
    if (index >= p.online.size())
      return;
    HCURSOR old = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    auto text = apo::HttpGet(apo::ParametricEqUrl(p.online[index]));
    SetCursor(old);
    if (!text) {
      ShowError(p.window, L"Couldn't download this headphone's EQ.");
      return;
    }
    if (ApplyImported(p.owner, apo::ImportProfile(apo::ParseConfig(*text)),
                      L"The downloaded EQ had no filters.")) {
      g_view->SetMessage(L"Applied the AutoEQ correction for " +
                         FromUtf8(p.online[index].name) + L".");
      AfterInput(p.owner, true);
      p.done = true;
    }
    return;
  }
  if (index >= p.eqs.size())
    return;
  const apo::HeadphoneEq &eq = p.eqs[index];
  apo::Profile profile;
  profile.preampDb = eq.preampDb;
  profile.bands = eq.bands;
  g_view->ImportProfile(std::move(profile));
  g_view->SetMessage(L"Applied the " + Widen(eq.name) + L" correction.");
  AfterInput(p.owner, true);
  p.done = true;
}

COLORREF ToColorRef(uint32_t rgb) {
  return RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
}

COLORREF Blend(apo::Color over, apo::Color under) {
  auto mix = [&](int shift) {
    float a = ((over.rgb >> shift) & 0xFF), b = ((under.rgb >> shift) & 0xFF);
    return static_cast<BYTE>(a * over.alpha + b * (1.0f - over.alpha));
  };
  return RGB(mix(16), mix(8), mix(0));
}

void DrawPickerRow(const HeadphonePicker &p, const DRAWITEMSTRUCT &item) {
  HDC dc = item.hDC;
  RECT r = item.rcItem;
  bool selected = item.itemState & ODS_SELECTED;
  apo::Color selection = g_palette.accent;
  selection.alpha = 0.22f;
  HBRUSH fill = selected ? CreateSolidBrush(Blend(selection, g_palette.background))
                         : nullptr;
  FillRect(dc, &r, fill ? fill : p.background);
  if (fill)
    DeleteObject(fill);
  if (item.itemID == static_cast<UINT>(-1) || item.itemData >= p.labels.size())
    return;
  const std::wstring &label = p.labels[item.itemData];
  size_t tab = label.find(L'\t');
  std::wstring name = label.substr(0, tab);
  std::wstring detail =
      tab == std::wstring::npos ? std::wstring() : label.substr(tab + 1);
  SetBkMode(dc, TRANSPARENT);
  int pad = static_cast<int>(12 * p.scale);
  RECT text{r.left + pad, r.top, r.right - pad, r.bottom};
  SelectObject(dc, p.smallFont);
  SetTextColor(dc, ToColorRef(g_palette.secondaryLabel.rgb));
  SIZE detailSize{};
  GetTextExtentPoint32W(dc, detail.c_str(), static_cast<int>(detail.size()),
                        &detailSize);
  DrawTextW(dc, detail.c_str(), -1, &text,
            DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
  text.right -= detailSize.cx + pad;
  SelectObject(dc, p.font);
  SetTextColor(dc, ToColorRef(g_palette.label.rgb));
  DrawTextW(dc, name.c_str(), -1, &text,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

std::wstring PickerTargetText(const HeadphonePicker &p) {
  if (p.targetIndex == 0)
    return L"Latest from AutoEQ (online)";
  return Widen(apo::AutoEqTargetName(p.files[p.targetIndex - 1])) +
         L" (saved)";
}

void DrawPickerButton(const HeadphonePicker &p, const DRAWITEMSTRUCT &item) {
  HDC dc = item.hDC;
  RECT r = item.rcItem;
  FillRect(dc, &r, p.background);
  bool primary = item.CtlID == IDOK;
  bool pressed = item.itemState & ODS_SELECTED;
  apo::Color fill = primary ? g_palette.accent : g_palette.label;
  if (!primary)
    fill.alpha = pressed ? 0.12f : 0.07f;
  else if (pressed)
    fill.alpha = 0.85f;
  apo::FillRoundRect(dc, r, 4.0f * p.scale, Blend(fill, g_palette.background));

  SetBkMode(dc, TRANSPARENT);
  SelectObject(dc, p.font);
  SetTextColor(dc, ToColorRef(primary ? g_palette.onAccent.rgb
                                      : g_palette.label.rgb));
  int pad = static_cast<int>(10 * p.scale);
  if (item.CtlID == static_cast<UINT>(kPickerTarget)) {
    RECT text{r.left + pad, r.top, r.right - pad * 3, r.bottom};
    std::wstring label = PickerTargetText(p);
    DrawTextW(dc, label.c_str(), -1, &text,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    SelectObject(dc, p.iconFont);
    SetTextColor(dc, ToColorRef(g_palette.secondaryLabel.rgb));
    RECT chevron{r.right - pad * 3, r.top, r.right - pad, r.bottom};
    DrawTextW(dc, L"\xE70D", -1, &chevron,
              DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
  } else {
    wchar_t label[32]{};
    GetWindowTextW(item.hwndItem, label, 32);
    DrawTextW(dc, label, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  }
  if (item.itemState & ODS_FOCUS) {
    HBRUSH ring = CreateSolidBrush(ToColorRef(g_palette.accent.rgb));
    FrameRect(dc, &r, ring);
    DeleteObject(ring);
  }
}

void ShowPickerTargetMenu(HeadphonePicker &p) {
  HMENU menu = CreatePopupMenu();
  for (size_t i = 0; i <= p.files.size(); ++i) {
    size_t saved = p.targetIndex;
    p.targetIndex = i;
    std::wstring label = PickerTargetText(p);
    p.targetIndex = saved;
    AppendMenuW(menu, MF_STRING | (i == p.targetIndex ? MF_CHECKED : 0),
                static_cast<UINT_PTR>(i + 1), label.c_str());
  }
  RECT r;
  GetWindowRect(p.target, &r);
  UINT id = apo::ShowPopupMenu(p.window, menu,
                               POINT{r.left, r.bottom + static_cast<LONG>(
                                                     4 * p.scale)},
                               apo::MenuAnchor::TopLeft, g_palette);
  DestroyMenu(menu);
  if (id == 0 || id - 1 == p.targetIndex)
    return;
  p.targetIndex = id - 1;
  InvalidateRect(p.target, nullptr, FALSE);
  LoadPickerTarget(p);
}

LRESULT CALLBACK PickerProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  HeadphonePicker *p = g_picker;
  switch (msg) {
  case WM_ERASEBKGND:
    if (!p)
      break;
    {
      RECT r;
      GetClientRect(hwnd, &r);
      FillRect(reinterpret_cast<HDC>(wp), &r, p->background);
    }
    return 1;
  case WM_CTLCOLORSTATIC:
  case WM_CTLCOLOREDIT:
  case WM_CTLCOLORLISTBOX:
  case WM_CTLCOLORBTN: {
    if (!p)
      break;
    HDC dc = reinterpret_cast<HDC>(wp);
    bool isField = msg == WM_CTLCOLOREDIT ||
                   (msg == WM_CTLCOLORLISTBOX &&
                    reinterpret_cast<HWND>(lp) != p->list);
    SetTextColor(dc, ToColorRef(msg == WM_CTLCOLORSTATIC
                                    ? g_palette.secondaryLabel.rgb
                                    : g_palette.label.rgb));
    apo::Color fieldColor = g_palette.label;
    fieldColor.alpha = 0.07f;
    SetBkColor(dc, isField ? Blend(fieldColor, g_palette.background)
                           : ToColorRef(g_palette.background.rgb));
    return reinterpret_cast<LRESULT>(isField ? p->field : p->background);
  }
  case WM_MEASUREITEM: {
    auto *item = reinterpret_cast<MEASUREITEMSTRUCT *>(lp);
    item->itemHeight = static_cast<UINT>(32 * (p ? p->scale : 1.0f));
    return TRUE;
  }
  case WM_DRAWITEM:
    if (p && wp == kPickerList) {
      DrawPickerRow(*p, *reinterpret_cast<DRAWITEMSTRUCT *>(lp));
      return TRUE;
    }
    if (p) {
      DrawPickerButton(*p, *reinterpret_cast<DRAWITEMSTRUCT *>(lp));
      return TRUE;
    }
    break;
  case WM_PAINT: {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    if (p) {
      RECT client;
      GetClientRect(hwnd, &client);
      apo::Color line = g_palette.separator;
      HBRUSH brush = CreateSolidBrush(Blend(line, g_palette.background));
      int y = client.bottom - static_cast<int>(60 * p->scale);
      RECT sep{0, y, client.right, y + 1};
      FillRect(dc, &sep, brush);
      DeleteObject(brush);
      RECT box{static_cast<int>(16 * p->scale), static_cast<int>(16 * p->scale),
               static_cast<int>(444 * p->scale),
               static_cast<int>(48 * p->scale)};
      apo::Color fieldColor = g_palette.label;
      fieldColor.alpha = 0.07f;
      apo::FillRoundRect(dc, box, 4.0f * p->scale,
                         Blend(fieldColor, g_palette.background));
    }
    EndPaint(hwnd, &ps);
    return 0;
  }
  case WM_COMMAND:
    if (!p)
      break;
    if (LOWORD(wp) == kPickerSearch && HIWORD(wp) == EN_CHANGE)
      FillPickerList(*p);
    else if (LOWORD(wp) == kPickerTarget)
      ShowPickerTargetMenu(*p);
    else if ((LOWORD(wp) == kPickerList && HIWORD(wp) == LBN_DBLCLK) ||
             LOWORD(wp) == IDOK)
      ApplyPickerSelection(*p);
    else if (LOWORD(wp) == IDCANCEL)
      p->done = true;
    return 0;
  case WM_CLOSE:
    if (p)
      p->done = true;
    return 0;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

void ShowHeadphonePicker(HWND owner) {
  HeadphonePicker p;
  p.owner = owner;
  p.files = apo::FindAutoEqFiles(ConfigDir());

  HINSTANCE instance = GetModuleHandleW(nullptr);
  WNDCLASSW wc{};
  wc.lpfnWndProc = PickerProc;
  wc.hInstance = instance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpszClassName = L"ApoGUI.Headphones";
  RegisterClassW(&wc);

  float scale = GetDpiForWindow(owner) / 96.0f;
  auto px = [&](int dips) { return static_cast<int>(dips * scale); };
  RECT ownerRect{};
  GetWindowRect(owner, &ownerRect);
  RECT frame{0, 0, px(460), px(480)};
  AdjustWindowRectExForDpi(&frame, WS_CAPTION | WS_SYSMENU, FALSE,
                           WS_EX_DLGMODALFRAME, GetDpiForWindow(owner));
  int width = frame.right - frame.left, height = frame.bottom - frame.top;
  p.window = CreateWindowExW(
      WS_EX_DLGMODALFRAME, wc.lpszClassName, L"Find my headphones",
      WS_CAPTION | WS_SYSMENU,
      (ownerRect.left + ownerRect.right - width) / 2,
      (ownerRect.top + ownerRect.bottom - height) / 2, width, height, owner,
      nullptr, instance, nullptr);
  if (!p.window)
    return;
  apo::ApplyWindowAppearance(p.window, g_palette);
  p.scale = scale;
  g_picker = &p;
  apo::Color fieldColor = g_palette.label;
  fieldColor.alpha = 0.07f;
  p.background = CreateSolidBrush(ToColorRef(g_palette.background.rgb));
  p.field = CreateSolidBrush(Blend(fieldColor, g_palette.background));

  LOGFONTW logFont{};
  logFont.lfHeight = -px(14);
  logFont.lfQuality = CLEARTYPE_QUALITY;
  wcscpy_s(logFont.lfFaceName, L"Segoe UI Variable Text");
  p.font = apo::CreateUiFont(px(14));
  if (!p.font)
    p.font = CreateFontIndirectW(&logFont);
  logFont.lfHeight = -px(12);
  p.smallFont = apo::CreateUiFont(px(12));
  if (!p.smallFont)
    p.smallFont = CreateFontIndirectW(&logFont);
  wcscpy_s(logFont.lfFaceName, L"Segoe Fluent Icons");
  p.iconFont = CreateFontIndirectW(&logFont);
  HFONT font = p.font;
  const wchar_t *theme =
      g_palette.dark ? L"DarkMode_Explorer" : L"Explorer";
  auto control = [&](const wchar_t *cls, const wchar_t *text, DWORD style,
                     int id, int x, int y, int w, int h) {
    HWND child = CreateWindowExW(
        0, cls, text, WS_CHILD | WS_VISIBLE | style, px(x), px(y), px(w),
        px(h), p.window,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
    SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    SetWindowTheme(child, theme, nullptr);
    return child;
  };
  p.search = control(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, kPickerSearch,
                     26, 22, 408, 20);
  SetWindowTheme(p.search, nullptr, nullptr);
  SendMessageW(p.search, EM_SETCUEBANNER, TRUE,
               reinterpret_cast<LPARAM>(L"Search headphones"));
  p.target = control(L"BUTTON", L"", BS_OWNERDRAW | WS_TABSTOP, kPickerTarget,
                     16, 56, 428, 32);
  p.list = control(L"LISTBOX", L"",
                   LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | LBS_OWNERDRAWFIXED |
                       WS_VSCROLL | WS_TABSTOP,
                   kPickerList, 16, 96, 428, 316);
  control(L"BUTTON", L"Cancel", BS_OWNERDRAW | WS_TABSTOP, IDCANCEL, 248, 436,
          96, 32);
  control(L"BUTTON", L"Apply", BS_OWNERDRAW | WS_TABSTOP, IDOK, 352, 436, 92,
          32);

  g_picker = &p;
  EnableWindow(owner, FALSE);
  ShowWindow(p.window, SW_SHOW);
  LoadPickerTarget(p);
  SetFocus(p.search);

  MSG msg;
  while (!p.done && GetMessageW(&msg, nullptr, 0, 0)) {
    if (msg.message == WM_KEYDOWN && msg.hwnd == p.search &&
        (msg.wParam == VK_DOWN || msg.wParam == VK_UP)) {
      SendMessageW(p.list, msg.message, msg.wParam, msg.lParam);
      continue;
    }
    if (IsDialogMessageW(p.window, &msg))
      continue;
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  if (msg.message == WM_QUIT)
    PostQuitMessage(static_cast<int>(msg.wParam));
  g_picker = nullptr;
  EnableWindow(owner, TRUE);
  DestroyWindow(p.window);
  DeleteObject(p.font);
  DeleteObject(p.smallFont);
  DeleteObject(p.iconFont);
  DeleteObject(p.background);
  DeleteObject(p.field);
  SetForegroundWindow(owner);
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
  g_renderer.SetBackground(g_palette.background.rgb);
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

void CheckConfig(HWND hwnd) {
  if (g_profilePath.empty())
    return;
  bool uses = apo::UsesApoGui(g_profilePath.parent_path());
  bool changed = g_view->SetConfigWarning(!uses);

  using Status = apo::MainView::Status;
  std::string target = g_view->GetProfile().device;
  if (target.empty()) {
    if (auto device = apo::DefaultOutputDevice())
      target = device->apoName;
  }
  std::wstring name = target.empty() ? L"this device"
                                     : apo::DeviceDisplayName(target);
  if (!target.empty() && !apo::ApoInstalledOn(target))
    changed |= g_view->SetStatus(
        Status::Problem, L"Equalizer APO isn't installed on " + name +
                             L". Add it with the Equalizer APO Configurator.");
  else if (!uses)
    changed |= g_view->SetStatus(
        Status::Problem, L"Equalizer APO isn't reading ApoGUI's settings");
  else if (!g_view->GetProfile().enabled)
    changed |= g_view->SetStatus(Status::Off, L"Equalizer is off");
  else
    changed |= g_view->SetStatus(Status::Running,
                                 L"Equalizer APO is running on " + name);
  if (changed)
    InvalidateRect(hwnd, nullptr, FALSE);
}

UINT ShowMenu(HWND hwnd, HMENU menu, const D2D1_RECT_F &anchor) {
  float scale = g_renderer.Dpi() / 96.0f;
  POINT p{static_cast<LONG>(anchor.left * scale),
          static_cast<LONG>((anchor.bottom + apo::theme::kTitleBarHeight) *
                            scale)};
  ClientToScreen(hwnd, &p);
  p.y += static_cast<LONG>(4 * scale);
  UINT id = apo::ShowPopupMenu(hwnd, menu, p, apo::MenuAnchor::TopLeft,
                               g_palette);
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
  kHeadphones,
  kPaste,
  kPresetHotkey,
  kPresetShortcut,
  kFirstPreset = 1000,
};

void CreatePresetShortcut(HWND hwnd, const std::wstring &name) {
  using Microsoft::WRL::ComPtr;
  PWSTR desktop = nullptr;
  std::filesystem::path folder;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &desktop)))
    folder = desktop;
  CoTaskMemFree(desktop);

  wchar_t exe[MAX_PATH];
  GetModuleFileNameW(nullptr, exe, MAX_PATH);
  std::wstring args = L"--preset \"" + name + L"\"";
  std::filesystem::path link = folder / (L"ApoGUI - " + name + L".lnk");

  ComPtr<IShellLinkW> shell;
  ComPtr<IPersistFile> file;
  bool ok = !folder.empty() &&
            SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr,
                                       CLSCTX_INPROC_SERVER,
                                       IID_PPV_ARGS(&shell))) &&
            SUCCEEDED(shell->SetPath(exe)) &&
            SUCCEEDED(shell->SetArguments(args.c_str())) &&
            SUCCEEDED(shell->SetIconLocation(exe, 0)) &&
            SUCCEEDED(shell->SetDescription(
                (L"Switch ApoGUI to " + name).c_str())) &&
            SUCCEEDED(shell.As(&file)) &&
            SUCCEEDED(file->Save(link.c_str(), TRUE));
  if (ok)
    MessageBoxW(hwnd, (L"Created \"" + link.filename().wstring() +
                       L"\" on your desktop.")
                          .c_str(),
                L"ApoGUI", MB_OK | MB_ICONINFORMATION);
  else
    ShowError(hwnd, L"Couldn't create the shortcut.");
}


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

bool ApplyImported(HWND hwnd, const apo::ImportResult &imported,
                   const wchar_t *empty) {
  if (imported.profile.bands.empty() && imported.profile.preampDb == 0.0) {
    ShowError(hwnd, empty);
    return false;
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
  return true;
}

void ImportFile(HWND hwnd) {
  auto path = PickFile(hwnd, false, L"");
  if (path)
    ApplyImported(hwnd, apo::ImportFile(*path),
                  L"No filters were found in this file.");
}

std::string ToUtf8(const std::wstring &s);

void PasteEq(HWND hwnd) {
  std::wstring text;
  if (OpenClipboard(hwnd)) {
    if (HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
      if (auto *chars = static_cast<const wchar_t *>(GlobalLock(data))) {
        text = chars;
        GlobalUnlock(data);
      }
    }
    CloseClipboard();
  }
  ApplyImported(hwnd, apo::ImportProfile(apo::ParseConfig(ToUtf8(text))),
                L"The clipboard has no Equalizer APO filters. On autoeq.app, "
                L"choose Equalizer APO and copy the ParametricEQ text.");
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

apo::Settings g_settings;
std::optional<std::string> g_captureTarget;
constexpr int kPowerHotkeyId = 1;
constexpr int kFirstPresetHotkeyId = 100;
int g_registeredPresetHotkeys = 0;
constexpr wchar_t kRunKey[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValue[] = L"ApoGUI";

std::filesystem::path SettingsPath() {
  PWSTR folder = nullptr;
  std::filesystem::path path;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr,
                                     &folder)))
    path = std::filesystem::path(folder) / L"ApoGUI" / L"settings.yaml";
  CoTaskMemFree(folder);
  return path;
}

std::string ToUtf8(const std::wstring &s) {
  int size = WideCharToMultiByte(CP_UTF8, 0, s.data(),
                                 static_cast<int>(s.size()), nullptr, 0,
                                 nullptr, nullptr);
  std::string out(size, '\0');
  WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()),
                      out.data(), size, nullptr, nullptr);
  return out;
}

std::wstring KeyName(UINT vk) {
  UINT scan = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
  switch (vk) {
  case VK_LEFT:
  case VK_UP:
  case VK_RIGHT:
  case VK_DOWN:
  case VK_PRIOR:
  case VK_NEXT:
  case VK_END:
  case VK_HOME:
  case VK_INSERT:
  case VK_DELETE:
  case VK_DIVIDE:
  case VK_NUMLOCK:
    scan |= 0x100;
    break;
  default:
    break;
  }
  wchar_t name[64] = {};
  if (GetKeyNameTextW(static_cast<LONG>(scan << 16), name, 64) > 0)
    return name;
  return std::format(L"Key {}", vk);
}

std::wstring HotkeyText(const apo::Hotkey &hotkey) {
  std::wstring text;
  if (hotkey.modifiers & MOD_CONTROL)
    text += L"Ctrl+";
  if (hotkey.modifiers & MOD_ALT)
    text += L"Alt+";
  if (hotkey.modifiers & MOD_SHIFT)
    text += L"Shift+";
  if (hotkey.modifiers & MOD_WIN)
    text += L"Win+";
  return text + KeyName(hotkey.key);
}

std::vector<std::wstring> RegisterHotkeys(HWND hwnd) {
  UnregisterHotKey(hwnd, kPowerHotkeyId);
  for (int i = 0; i < g_registeredPresetHotkeys; ++i)
    UnregisterHotKey(hwnd, kFirstPresetHotkeyId + i);
  g_registeredPresetHotkeys = 0;

  std::vector<std::wstring> failed;
  auto add = [&](int id, const apo::Hotkey &hotkey) {
    if (!RegisterHotKey(hwnd, id, hotkey.modifiers | MOD_NOREPEAT, hotkey.key))
      failed.push_back(HotkeyText(hotkey));
  };
  if (g_settings.power)
    add(kPowerHotkeyId, *g_settings.power);
  for (const apo::Hotkey &hotkey : g_settings.presets)
    add(kFirstPresetHotkeyId + g_registeredPresetHotkeys++, hotkey);
  return failed;
}

void SaveSettingsAndHotkeys(HWND hwnd) {
  apo::SaveSettings(SettingsPath(), g_settings);
  std::vector<std::wstring> failed = RegisterHotkeys(hwnd);
  if (failed.empty())
    return;
  std::wstring message = L"These shortcuts are already used by another app:\n";
  for (const std::wstring &f : failed)
    message += L"\n" + f;
  ShowError(hwnd, message);
}

std::unique_ptr<apo::LoopbackCapture> g_capture;
bool g_spectrumIdle = false;
constexpr UINT kSpectrumIdleIntervalMs = 250;

void UpdateSpectrum(HWND hwnd) {
  bool want = g_settings.showSpectrum && IsWindowVisible(hwnd) &&
              !IsIconic(hwnd);
  if (want) {
    if (!g_capture)
      g_capture = std::make_unique<apo::LoopbackCapture>();
    g_capture->SetActive(true);
    g_spectrumIdle = false;
    SetTimer(hwnd, kSpectrumTimer, kSpectrumIntervalMs, nullptr);
  } else {
    if (g_capture)
      g_capture->SetActive(false);
    KillTimer(hwnd, kSpectrumTimer);
    if (g_view->SetSpectrum({}))
      InvalidateRect(hwnd, nullptr, FALSE);
  }
}

bool StartsWithWindows() {
  return RegGetValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, RRF_RT_REG_SZ,
                      nullptr, nullptr, nullptr) == ERROR_SUCCESS;
}

void SetStartWithWindows(bool start) {
  HKEY key;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &key) !=
      ERROR_SUCCESS)
    return;
  if (start) {
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring command = L"\"" + std::wstring(exe) + L"\" --tray";
    RegSetValueExW(key, kRunValue, 0, REG_SZ,
                   reinterpret_cast<const BYTE *>(command.c_str()),
                   static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
  } else {
    RegDeleteValueW(key, kRunValue);
  }
  RegCloseKey(key);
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
  UINT id = apo::ShowPopupMenu(hwnd, menu, p, apo::MenuAnchor::BottomLeft,
                               g_palette);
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

std::filesystem::path ExePath() {
  wchar_t buffer[MAX_PATH]{};
  GetModuleFileNameW(nullptr, buffer, MAX_PATH);
  return buffer;
}

void RemoveOldExe() {
  std::error_code ec;
  std::filesystem::path old = ExePath();
  old += L".old";
  std::filesystem::remove(old, ec);
}

void CheckForUpdate(HWND hwnd, bool manual) {
  std::thread([hwnd, manual] {
    std::optional<apo::Release> release;
    if (auto json = apo::HttpGet(apo::kLatestReleaseUrl))
      release = apo::ParseLatestRelease(*json);
    auto *result = new UpdateResult{release, manual};
    if (!PostMessageW(hwnd, kUpdateChecked, 0,
                      reinterpret_cast<LPARAM>(result)))
      delete result;
  }).detach();
}

bool HasUpdate() {
  return g_update &&
         apo::IsNewerVersion(g_update->version, ToUtf8(APOGUI_VERSION_W));
}

void InstallUpdate(HWND hwnd) {
  if (!HasUpdate())
    return;
  std::wstring prompt = L"Download and install ApoGUI " +
                        FromUtf8(g_update->version) +
                        L"? ApoGUI restarts when it's done.";
  if (MessageBoxW(hwnd, prompt.c_str(), L"ApoGUI",
                  MB_YESNO | MB_ICONQUESTION) != IDYES)
    return;
  if (g_downloading)
    return;
  g_downloading = true;
  std::thread([hwnd, url = g_update->downloadUrl] {
    auto *body = new std::optional<std::string>(apo::HttpGet(url, apo::kMaxUpdateBytes));
    if (!PostMessageW(hwnd, kUpdateDownloaded, 0,
                      reinterpret_cast<LPARAM>(body)))
      delete body;
  }).detach();
}

void FinishUpdate(HWND hwnd, const std::optional<std::string> &body) {
  g_downloading = false;
  if (!body || body->size() < 100000 || !body->starts_with("MZ")) {
    ShowError(hwnd, L"Couldn't download the update. Try again later.");
    return;
  }
  std::filesystem::path exe = ExePath();
  std::filesystem::path fresh = exe, retired = exe;
  fresh += L".new";
  retired += L".old";
  {
    std::ofstream out(fresh, std::ios::binary | std::ios::trunc);
    out.write(body->data(), static_cast<std::streamsize>(body->size()));
    if (!out) {
      ShowError(hwnd, L"Couldn't save the update next to ApoGUI.exe. Check "
                      L"that the folder is writable.");
      return;
    }
  }
  DeleteFileW(retired.c_str());
  if (!MoveFileW(exe.c_str(), retired.c_str()) ||
      !MoveFileW(fresh.c_str(), exe.c_str())) {
    MoveFileW(retired.c_str(), exe.c_str());
    DeleteFileW(fresh.c_str());
    ShowError(hwnd, L"Couldn't replace ApoGUI.exe. Check that the folder is "
                    L"writable.");
    return;
  }
  if (KillTimer(hwnd, kSaveTimer))
    SaveNow();
  if (g_instanceMutex) {
    CloseHandle(g_instanceMutex);
    g_instanceMutex = nullptr;
  }
  std::wstring command = L"\"" + exe.wstring() + L"\"";
  if (!IsWindowVisible(hwnd))
    command += L" --tray";
  STARTUPINFOW startup{sizeof(startup)};
  PROCESS_INFORMATION process{};
  if (CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, 0,
                     nullptr, nullptr, &startup, &process)) {
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
  }
  g_quitting = true;
  PostMessageW(hwnd, WM_CLOSE, 0, 0);
}

enum MoreCommand : UINT {
  kMoreStartup = 1,
  kMorePowerHotkey,
  kMoreSpectrum,
  kMorePhase,
  kMoreExit,
  kMoreAbout,
  kMoreUpdate,
  kMorePeace,
  kMoreAddPlugin,
  kMoreCrossfeedFirst = 50,
  kMorePluginFirst = 100,
};

enum PluginAction : UINT {
  kPluginSettings,
  kPluginToggle,
  kPluginUp,
  kPluginDown,
  kPluginRemove,
  kPluginActionCount,
};

struct PluginEdit {
  int index;
  int exitCode;
  std::filesystem::path state;
};

constexpr UINT kPluginEdited = WM_APP + 6;
bool g_editingPlugin = false;

void EditPlugin(HWND hwnd, int index, const apo::VstPlugin &plugin) {
  if (g_editingPlugin)
    return;
  wchar_t temp[MAX_PATH]{};
  GetTempPathW(MAX_PATH, temp);
  std::filesystem::path state =
      std::filesystem::path(temp) /
      std::format(L"apogui-plugin-{}.txt", GetCurrentProcessId());
  if (!apo::WriteTextFileAtomic(state, apo::SerializeEditorState(plugin))) {
    ShowError(hwnd, L"Couldn't prepare the plugin window.");
    return;
  }
  std::wstring command = L"\"" + ExePath().wstring() + L"\" --vst-editor \"" +
                         state.wstring() + L"\"";
  STARTUPINFOW startup{sizeof(startup)};
  PROCESS_INFORMATION process{};
  if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, 0,
                      nullptr, nullptr, &startup, &process)) {
    ShowError(hwnd, L"Couldn't open the plugin window.");
    return;
  }
  CloseHandle(process.hThread);
  g_editingPlugin = true;
  std::thread([hwnd, index, state, handle = process.hProcess] {
    WaitForSingleObject(handle, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(handle, &code);
    CloseHandle(handle);
    auto *edit = new PluginEdit{index, static_cast<int>(code), state};
    if (!PostMessageW(hwnd, kPluginEdited, 0, reinterpret_cast<LPARAM>(edit)))
      delete edit;
  }).detach();
}

void FinishPluginEdit(HWND hwnd, const PluginEdit &edit) {
  g_editingPlugin = false;
  auto text = apo::ReadTextFile(edit.state);
  std::error_code ec;
  std::filesystem::remove(edit.state, ec);
  switch (edit.exitCode) {
  case apo::kVstEditorOk:
  case apo::kVstEditorNoWindow:
    break;
  case apo::kVstEditorWrongArchitecture:
    ShowError(hwnd, L"This plugin is 32-bit. Equalizer APO needs the 64-bit "
                    L"version of the plugin.");
    return;
  case apo::kVstEditorNotVst:
    ShowError(hwnd, L"This file isn't a VST2 plugin.");
    return;
  case apo::kVstEditorLoadFailed:
    ShowError(hwnd, L"Couldn't load this plugin.");
    return;
  default:
    ShowError(hwnd, L"The plugin closed unexpectedly. Your settings for it "
                    L"weren't changed.");
    return;
  }
  auto plugin = text ? apo::ParseEditorState(*text) : std::nullopt;
  if (!plugin) {
    ShowError(hwnd, L"Couldn't read the plugin settings.");
    return;
  }
  std::vector<apo::VstPlugin> plugins = g_view->GetProfile().plugins;
  if (edit.index < 0) {
    plugins.push_back(*plugin);
  } else if (edit.index < static_cast<int>(plugins.size())) {
    plugin->enabled = plugins[edit.index].enabled;
    plugins[edit.index] = *plugin;
  }
  g_view->SetPlugins(std::move(plugins));
  if (edit.exitCode == apo::kVstEditorNoWindow)
    MessageBoxW(hwnd,
                L"This plugin has no settings window, so it runs with its "
                L"default settings.",
                L"ApoGUI", MB_OK | MB_ICONINFORMATION);
}

void AddPlugin(HWND hwnd) {
  using Microsoft::WRL::ComPtr;
  ComPtr<IFileDialog> dialog;
  if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr,
                              CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
    return;
  COMDLG_FILTERSPEC filters[] = {{L"VST2 plugins", L"*.dll"}};
  dialog->SetFileTypes(1, filters);
  dialog->SetTitle(L"Add a VST plugin");
  ComPtr<IShellItem> item;
  PWSTR path = nullptr;
  if (FAILED(dialog->Show(hwnd)) || FAILED(dialog->GetResult(&item)) ||
      FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)))
    return;
  apo::VstPlugin plugin;
  plugin.library = ToUtf8(path);
  CoTaskMemFree(path);
  EditPlugin(hwnd, -1, plugin);
}

void ApplyPluginAction(HWND hwnd, size_t index, UINT action) {
  std::vector<apo::VstPlugin> plugins = g_view->GetProfile().plugins;
  if (index >= plugins.size())
    return;
  switch (action) {
  case kPluginSettings:
    EditPlugin(hwnd, static_cast<int>(index), plugins[index]);
    return;
  case kPluginToggle:
    plugins[index].enabled = !plugins[index].enabled;
    break;
  case kPluginUp:
    if (index > 0)
      std::swap(plugins[index], plugins[index - 1]);
    break;
  case kPluginDown:
    if (index + 1 < plugins.size())
      std::swap(plugins[index], plugins[index + 1]);
    break;
  case kPluginRemove:
    plugins.erase(plugins.begin() + static_cast<std::ptrdiff_t>(index));
    break;
  }
  g_view->SetPlugins(std::move(plugins));
}

struct AboutLink {
  const wchar_t *prefix;
  const wchar_t *text;
  const wchar_t *url;
  RECT hit;
};

struct AboutWindow {
  HWND window = nullptr;
  float scale = 1.0f;
  HFONT title = nullptr;
  HFONT body = nullptr;
  HICON icon = nullptr;
  bool done = false;
  int hovered = -1;
  AboutLink links[3] = {
      {L"", L"github.com/erorndev/apogui", L"https://github.com/erorndev/apogui",
       {}},
      {L"Audio processing by ", L"Equalizer APO",
       L"https://sourceforge.net/projects/equalizerapo/", {}},
      {L"Headphone data from ", L"AutoEQ",
       L"https://github.com/jaakkopasanen/AutoEq", {}},
  };
};

AboutWindow *g_about = nullptr;

void PaintAbout(AboutWindow &a, HDC target) {
  RECT client;
  GetClientRect(a.window, &client);
  HDC dc = CreateCompatibleDC(target);
  HBITMAP bitmap = CreateCompatibleBitmap(target, client.right, client.bottom);
  HGDIOBJ oldBitmap = SelectObject(dc, bitmap);
  HBRUSH background = CreateSolidBrush(ToColorRef(g_palette.background.rgb));
  FillRect(dc, &client, background);
  DeleteObject(background);
  auto px = [&](int dips) { return static_cast<int>(dips * a.scale); };
  SetBkMode(dc, TRANSPARENT);

  int x = px(24), y = px(24);
  DrawIconEx(dc, x, y, a.icon, px(48), px(48), 0, nullptr, DI_NORMAL);
  int textX = x + px(64);
  SelectObject(dc, a.title);
  SetTextColor(dc, ToColorRef(g_palette.label.rgb));
  RECT line{textX, y + px(2), client.right - px(24), y + px(28)};
  DrawTextW(dc, L"ApoGUI", -1, &line, DT_LEFT | DT_SINGLELINE);
  SelectObject(dc, a.body);
  SetTextColor(dc, ToColorRef(g_palette.secondaryLabel.rgb));
  line = {textX, y + px(30), client.right - px(24), y + px(50)};
  DrawTextW(dc, L"Version " APOGUI_VERSION_W, -1, &line,
            DT_LEFT | DT_SINGLELINE);

  y += px(76);
  SetTextColor(dc, ToColorRef(g_palette.label.rgb));
  line = {x, y, client.right - px(24), y + px(20)};
  DrawTextW(dc, L"A modern interface for Equalizer APO.", -1, &line,
            DT_LEFT | DT_SINGLELINE);
  y += px(32);
  for (int i = 0; i < 3; ++i) {
    AboutLink &link = a.links[i];
    SIZE prefix{}, text{};
    GetTextExtentPoint32W(dc, link.prefix, static_cast<int>(wcslen(link.prefix)),
                          &prefix);
    GetTextExtentPoint32W(dc, link.text, static_cast<int>(wcslen(link.text)),
                          &text);
    SetTextColor(dc, ToColorRef(g_palette.secondaryLabel.rgb));
    TextOutW(dc, x, y, link.prefix, static_cast<int>(wcslen(link.prefix)));
    link.hit = {x + prefix.cx, y, x + prefix.cx + text.cx, y + text.cy};
    SetTextColor(dc, ToColorRef(g_palette.accent.rgb));
    TextOutW(dc, link.hit.left, y, link.text,
             static_cast<int>(wcslen(link.text)));
    if (a.hovered == i) {
      RECT underline{link.hit.left, link.hit.bottom - px(1), link.hit.right,
                     link.hit.bottom};
      HBRUSH brush = CreateSolidBrush(ToColorRef(g_palette.accent.rgb));
      FillRect(dc, &underline, brush);
      DeleteObject(brush);
    }
    y += px(26);
  }

  BitBlt(target, 0, 0, client.right, client.bottom, dc, 0, 0, SRCCOPY);
  SelectObject(dc, oldBitmap);
  DeleteObject(bitmap);
  DeleteDC(dc);
}

LRESULT CALLBACK AboutProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  AboutWindow *a = g_about;
  switch (msg) {
  case WM_ERASEBKGND:
    return 1;
  case WM_PAINT: {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    if (a)
      PaintAbout(*a, dc);
    EndPaint(hwnd, &ps);
    return 0;
  }
  case WM_MOUSEMOVE:
    if (a) {
      POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      int hovered = -1;
      for (int i = 0; i < 3; ++i) {
        if (PtInRect(&a->links[i].hit, p))
          hovered = i;
      }
      if (hovered != a->hovered) {
        a->hovered = hovered;
        InvalidateRect(hwnd, nullptr, FALSE);
      }
      TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, hwnd, 0};
      TrackMouseEvent(&track);
    }
    return 0;
  case WM_MOUSELEAVE:
    if (a && a->hovered != -1) {
      a->hovered = -1;
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    return 0;
  case WM_SETCURSOR:
    if (a && a->hovered != -1 && LOWORD(lp) == HTCLIENT) {
      SetCursor(LoadCursorW(nullptr, IDC_HAND));
      return TRUE;
    }
    break;
  case WM_LBUTTONUP:
    if (a && a->hovered != -1)
      ShellExecuteW(nullptr, L"open", a->links[a->hovered].url, nullptr,
                    nullptr, SW_SHOWNORMAL);
    return 0;
  case WM_KEYDOWN:
    if (a && (wp == VK_ESCAPE || wp == VK_RETURN))
      a->done = true;
    return 0;
  case WM_CLOSE:
    if (a)
      a->done = true;
    return 0;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

void ShowAbout(HWND owner) {
  HINSTANCE instance = GetModuleHandleW(nullptr);
  WNDCLASSW wc{};
  wc.lpfnWndProc = AboutProc;
  wc.hInstance = instance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpszClassName = L"ApoGUI.About";
  RegisterClassW(&wc);

  AboutWindow a;
  UINT dpi = GetDpiForWindow(owner);
  a.scale = dpi / 96.0f;
  auto px = [&](int dips) { return static_cast<int>(dips * a.scale); };
  RECT ownerRect{};
  GetWindowRect(owner, &ownerRect);
  RECT frame{0, 0, px(380), px(232)};
  AdjustWindowRectExForDpi(&frame, WS_CAPTION | WS_SYSMENU, FALSE,
                           WS_EX_DLGMODALFRAME, dpi);
  int width = frame.right - frame.left, height = frame.bottom - frame.top;
  a.window = CreateWindowExW(
      WS_EX_DLGMODALFRAME, wc.lpszClassName, L"About ApoGUI",
      WS_CAPTION | WS_SYSMENU, (ownerRect.left + ownerRect.right - width) / 2,
      (ownerRect.top + ownerRect.bottom - height) / 2, width, height, owner,
      nullptr, instance, nullptr);
  if (!a.window)
    return;
  apo::ApplyWindowAppearance(a.window, g_palette);
  a.title = apo::CreateUiFont(px(20));
  a.body = apo::CreateUiFont(px(14));
  a.icon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(1),
                                         IMAGE_ICON, px(48), px(48), 0));
  g_about = &a;
  EnableWindow(owner, FALSE);
  ShowWindow(a.window, SW_SHOW);

  MSG msg;
  while (!a.done && GetMessageW(&msg, nullptr, 0, 0)) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  if (msg.message == WM_QUIT)
    PostQuitMessage(static_cast<int>(msg.wParam));
  g_about = nullptr;
  EnableWindow(owner, TRUE);
  DestroyWindow(a.window);
  SetForegroundWindow(owner);
  DeleteObject(a.title);
  DeleteObject(a.body);
  if (a.icon)
    DestroyIcon(a.icon);
}
void ShowMoreMenu(HWND hwnd, const D2D1_RECT_F &anchor) {
  HMENU menu = CreatePopupMenu();
  HMENU crossfeed = CreatePopupMenu();
  int level = g_view->GetProfile().crossfeed;
  AppendMenuW(crossfeed, MF_STRING | (level == 0 ? MF_CHECKED : 0),
              kMoreCrossfeedFirst, L"Off");
  for (int i = 0; i < static_cast<int>(std::size(apo::kCrossfeedLevels)); ++i)
    AppendMenuW(crossfeed, MF_STRING | (level == i + 1 ? MF_CHECKED : 0),
                kMoreCrossfeedFirst + i + 1, apo::kCrossfeedLevels[i].name);
  std::wstring crossfeedLabel = L"Crossfeed\t";
  crossfeedLabel += level == 0 ? L"Off" : apo::kCrossfeedLevels[level - 1].name;
  AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(crossfeed),
              crossfeedLabel.c_str());
  const auto &plugins = g_view->GetProfile().plugins;
  HMENU pluginMenu = CreatePopupMenu();
  for (size_t i = 0; i < plugins.size(); ++i) {
    HMENU item = CreatePopupMenu();
    UINT base = kMorePluginFirst + static_cast<UINT>(i) * kPluginActionCount;
    AppendMenuW(item, g_editingPlugin ? MF_STRING | MF_GRAYED : MF_STRING,
                base + kPluginSettings, L"Settings...");
    AppendMenuW(item, MF_STRING | (plugins[i].enabled ? MF_CHECKED : 0),
                base + kPluginToggle, L"On");
    if (i > 0)
      AppendMenuW(item, MF_STRING, base + kPluginUp, L"Move up");
    if (i + 1 < plugins.size())
      AppendMenuW(item, MF_STRING, base + kPluginDown, L"Move down");
    AppendMenuW(item, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(item, MF_STRING, base + kPluginRemove, L"Remove");
    std::wstring label = FromUtf8(apo::DisplayName(plugins[i]));
    if (!plugins[i].enabled)
      label += L"\tOff";
    AppendMenuW(pluginMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(item),
                label.c_str());
  }
  if (!plugins.empty())
    AppendMenuW(pluginMenu, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(pluginMenu, g_editingPlugin ? MF_STRING | MF_GRAYED : MF_STRING,
              kMoreAddPlugin, L"Add plugin...");
  std::wstring pluginLabel = L"Plugins";
  if (!plugins.empty())
    pluginLabel += std::format(L"\t{}", plugins.size());
  AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(pluginMenu),
              pluginLabel.c_str());
  AppendMenuW(menu, MF_STRING | (g_settings.showSpectrum ? MF_CHECKED : 0),
              kMoreSpectrum, L"Live spectrum");
  AppendMenuW(menu, MF_STRING | (g_settings.showPhase ? MF_CHECKED : 0),
              kMorePhase, L"Phase response");
  AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(menu, MF_STRING | (StartsWithWindows() ? MF_CHECKED : 0),
              kMoreStartup, L"Start with Windows");
  std::wstring power = L"On/off shortcut...";
  if (g_settings.power)
    power += L"\t" + HotkeyText(*g_settings.power);
  AppendMenuW(menu, MF_STRING, kMorePowerHotkey, power.c_str());
  if (!g_profilePath.empty())
    AppendMenuW(menu, MF_STRING, kMorePeace, L"Import Peace presets");
  AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  if (g_downloading)
    AppendMenuW(menu, MF_STRING | MF_GRAYED, kMoreUpdate,
                L"Downloading update...");
  else if (HasUpdate())
    AppendMenuW(menu, MF_STRING, kMoreUpdate,
                (L"Update to " + FromUtf8(g_update->version)).c_str());
  else
    AppendMenuW(menu, MF_STRING, kMoreUpdate, L"Check for updates");
  AppendMenuW(menu, MF_STRING, kMoreAbout, L"About ApoGUI");
  AppendMenuW(menu, MF_STRING, kMoreExit, L"Exit ApoGUI");

  D2D1_RECT_F left = anchor;
  UINT id = ShowMenu(hwnd, menu, left);
  switch (id) {
  case kMoreStartup:
    SetStartWithWindows(!StartsWithWindows());
    break;
  case kMorePowerHotkey:
    g_captureTarget = std::string();
    g_view->BeginHotkeyCapture(L"turning the equalizer on or off");
    break;
  case kMoreSpectrum:
    g_settings.showSpectrum = !g_settings.showSpectrum;
    apo::SaveSettings(SettingsPath(), g_settings);
    UpdateSpectrum(hwnd);
    break;
  case kMorePhase:
    g_settings.showPhase = !g_settings.showPhase;
    apo::SaveSettings(SettingsPath(), g_settings);
    g_view->SetShowPhase(g_settings.showPhase);
    InvalidateRect(hwnd, nullptr, FALSE);
    break;
  case kMoreExit:
    g_quitting = true;
    PostMessageW(hwnd, WM_CLOSE, 0, 0);
    break;
  case kMoreAbout:
    ShowAbout(hwnd);
    break;
  case kMorePeace:
    ImportPeacePresets(hwnd);
    break;
  case kMoreUpdate:
    if (HasUpdate())
      InstallUpdate(hwnd);
    else
      CheckForUpdate(hwnd, true);
    break;
  case kMoreAddPlugin:
    AddPlugin(hwnd);
    break;
  default:
    if (id >= kMorePluginFirst)
      ApplyPluginAction(hwnd, (id - kMorePluginFirst) / kPluginActionCount,
                        (id - kMorePluginFirst) % kPluginActionCount);
    else if (id >= kMoreCrossfeedFirst &&
        id <= kMoreCrossfeedFirst + std::size(apo::kCrossfeedLevels))
      g_view->SetCrossfeed(static_cast<int>(id - kMoreCrossfeedFirst));
    break;
  }
}

void ShowPresetMenu(HWND hwnd, const D2D1_RECT_F &anchor) {
  bool storage = !g_profilePath.empty();
  std::vector<std::wstring> names =
      storage ? apo::ListPresets(PresetFolder()) : std::vector<std::wstring>{};
  g_view->SetPresetNames(names);
  std::wstring current = g_view->PresetName();
  bool hasCurrent = storage && !current.empty();

  HMENU menu = CreatePopupMenu();
  for (size_t i = 0; i < names.size(); ++i) {
    std::wstring label = names[i];
    if (const apo::Hotkey *hotkey =
            apo::FindPresetHotkey(g_settings, ToUtf8(names[i])))
      label += L"\t" + HotkeyText(*hotkey);
    AppendMenuW(menu, MF_STRING | (names[i] == current ? MF_CHECKED : 0),
                kFirstPreset + i, label.c_str());
  }
  auto separate = [&] {
    if (GetMenuItemCount(menu) > 0)
      AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  };
  if (storage) {
    separate();
    if (hasCurrent)
      AppendMenuW(menu, MF_STRING, kSave,
                  (L"Save “" + current + L"”").c_str());
    AppendMenuW(menu, MF_STRING, kSaveAs, L"Save as new preset...");
  }
  separate();
  if (storage)
    AppendMenuW(menu, MF_STRING, kHeadphones, L"Find my headphones...");
  AppendMenuW(menu, MF_STRING, kPaste, L"Paste from autoeq.app");
  AppendMenuW(menu, MF_STRING, kImport, L"Import from file...");
  AppendMenuW(menu, MF_STRING, kExport, L"Export to file...");
  if (hasCurrent) {
    separate();
    AppendMenuW(menu, MF_STRING, kRename, L"Rename...");
    AppendMenuW(menu, MF_STRING, kPresetHotkey, L"Set keyboard shortcut...");
    AppendMenuW(menu, MF_STRING, kPresetShortcut, L"Create desktop shortcut");
    AppendMenuW(menu, MF_STRING, kDelete, L"Delete");
  }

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
    if (apo::DeletePreset(PresetFolder(), current)) {
      g_view->SetPresetName(L"");
      apo::SetPresetHotkey(g_settings, ToUtf8(current), std::nullopt);
      SaveSettingsAndHotkeys(hwnd);
    } else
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
  case kHeadphones:
    ShowHeadphonePicker(hwnd);
    break;
  case kPaste:
    PasteEq(hwnd);
    break;
  case kPresetHotkey:
    g_captureTarget = ToUtf8(current);
    g_view->BeginHotkeyCapture(current);
    break;
  case kPresetShortcut:
    CreatePresetShortcut(hwnd, current);
    break;
  default:
    break;
  }
}

void ShowDeviceMenu(HWND hwnd, const D2D1_RECT_F &anchor) {
  std::vector<apo::AudioDevice> devices = apo::ListOutputDevices();
  std::string current = g_view->GetProfile().device;
  bool found = current.empty();

  HMENU menu = CreatePopupMenu();
  AppendMenuW(menu, MF_STRING | (current.empty() ? MF_CHECKED : 0), 1,
              L"Other devices (shared EQ)");
  AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  for (size_t i = 0; i < devices.size(); ++i) {
    bool same = !current.empty() && apo::SameDevice(current, devices[i].apoName);
    found = found || same;
    std::wstring label = devices[i].name;
    if (HasDeviceEq(devices[i].apoName))
      label += L"\tOwn EQ";
    AppendMenuW(menu, MF_STRING | (same ? MF_CHECKED : 0), 100 + i,
                label.c_str());
  }
  if (!found)
    AppendMenuW(menu, MF_STRING | MF_CHECKED | MF_GRAYED, 0,
                L"Saved device (not connected)");
  if (!current.empty()) {
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 2, L"Use the shared EQ on this device");
  }

  UINT id = ShowMenu(hwnd, menu, anchor);
  if (id == 1)
    EditDevice("");
  else if (id == 2)
    RemoveDeviceEq(current);
  else if (id >= 100 && id - 100 < devices.size() &&
           !apo::SameDevice(current, devices[id - 100].apoName))
    EditDevice(devices[id - 100].apoName);
  InvalidateRect(hwnd, nullptr, FALSE);
}

void ShowChannelMenu(HWND hwnd, const D2D1_RECT_F &anchor) {
  const apo::Profile &profile = g_view->GetProfile();
  std::string current = g_view->Channel();
  auto countText = [](size_t count) {
    return count == 0 ? std::wstring()
                      : std::format(L"\t{} band{}", count,
                                    count == 1 ? L"" : L"s");
  };

  std::vector<std::string> codes;
  for (const apo::ChannelChoice &choice : apo::kChannels)
    codes.push_back(choice.code);
  for (const apo::ChannelEq &eq : profile.channels) {
    if (std::ranges::find(codes, eq.channel) == codes.end())
      codes.push_back(eq.channel);
  }
  if (std::ranges::find(codes, current) == codes.end())
    codes.push_back(current);

  HMENU menu = CreatePopupMenu();
  for (size_t i = 0; i < codes.size(); ++i) {
    size_t count = 0;
    if (codes[i].empty())
      count = profile.bands.size();
    else if (const apo::ChannelEq *eq = apo::FindChannel(profile, codes[i]))
      count = eq->bands.size();
    std::wstring label = apo::ChannelText(codes[i]) + countText(count);
    AppendMenuW(menu, MF_STRING | (codes[i] == current ? MF_CHECKED : 0),
                1 + i, label.c_str());
    if (i == 0)
      AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  }
  UINT id = ShowMenu(hwnd, menu, anchor);
  if (id >= 1 && id - 1 < codes.size())
    g_view->SetChannel(codes[id - 1]);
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
  case Kind::MoreMenu:
    ShowMoreMenu(hwnd, action.anchor);
    break;
  case Kind::BandMenu: {
    using Op = apo::MainView::BulkOp;
    bool any = !g_view->CurrentBands().empty();
    UINT state = any ? MF_STRING : MF_STRING | MF_GRAYED;
    HMENU menu = CreatePopupMenu();
    const auto &bands = g_view->CurrentBands();
    struct ToneItem {
      apo::Tone tone;
      const wchar_t *more;
      const wchar_t *less;
    };
    constexpr ToneItem kTones[] = {
        {apo::Tone::Bass, L"More bass", L"Less bass"},
        {apo::Tone::Vocals, L"Clearer vocals", L"Softer vocals"},
        {apo::Tone::Treble, L"More treble", L"Less treble"},
    };
    for (UINT i = 0; i < std::size(kTones); ++i) {
      double gain = apo::ToneGain(bands, kTones[i].tone);
      std::wstring suffix =
          gain == 0.0 ? L"" : std::format(L"\t{:+.1f} dB", gain);
      AppendMenuW(menu, MF_STRING, 200 + i * 2,
                  (kTones[i].more + suffix).c_str());
      AppendMenuW(menu, MF_STRING, 201 + i * 2, kTones[i].less);
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 1 + static_cast<UINT>(Op::GraphicEq),
                L"Start a 10-band graphic EQ");
    if (any) {
      AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
      AppendMenuW(menu, state, 1 + static_cast<UINT>(Op::Expand),
                  L"Stronger (gains +25%)");
      AppendMenuW(menu, state, 1 + static_cast<UINT>(Op::Compress),
                  L"Gentler (gains -20%)");
      AppendMenuW(menu, state, 1 + static_cast<UINT>(Op::ShiftUp),
                  L"Shift up 1/3 octave");
      AppendMenuW(menu, state, 1 + static_cast<UINT>(Op::ShiftDown),
                  L"Shift down 1/3 octave");
      AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
      AppendMenuW(menu, state, 1 + static_cast<UINT>(Op::Flatten),
                  L"Flatten all gains");
      AppendMenuW(menu, state, 1 + static_cast<UINT>(Op::Clear),
                  L"Remove all bands");
    }
    UINT id = ShowMenu(hwnd, menu, action.anchor);
    if (id >= 1 && id <= 1 + static_cast<UINT>(Op::GraphicEq))
      g_view->ApplyBulk(static_cast<Op>(id - 1));
    else if (id >= 200 && id < 200 + std::size(kTones) * 2)
      g_view->AdjustTone(kTones[(id - 200) / 2].tone,
                         (id % 2 == 0 ? 1.0 : -1.0) * apo::kToneStepDb);
    break;
  }
  case Kind::HotkeySet:
  case Kind::HotkeyClear: {
    if (!g_captureTarget)
      break;
    std::optional<apo::Hotkey> hotkey;
    if (action.kind == Kind::HotkeySet)
      hotkey = apo::Hotkey{action.modifiers, action.key, {}};
    if (g_captureTarget->empty())
      g_settings.power = hotkey;
    else
      apo::SetPresetHotkey(g_settings, *g_captureTarget, hotkey);
    g_captureTarget.reset();
    SaveSettingsAndHotkeys(hwnd);
    break;
  }
  case Kind::Rename:
    if (apo::RenamePreset(PresetFolder(), g_view->PresetName(), action.name)) {
      apo::RenamePresetHotkey(g_settings, ToUtf8(g_view->PresetName()),
                              ToUtf8(action.name));
      SaveSettingsAndHotkeys(hwnd);
      g_view->SetPresetName(action.name);
    } else
      ShowError(hwnd, L"Couldn't rename the preset.");
    RefreshPresets();
    break;
  }
}

void Draw(HWND hwnd) {
  float dpi = static_cast<float>(GetDpiForWindow(hwnd));
  if (dpi != g_renderer.Dpi())
    g_renderer.SetDpi(dpi);
  RECT client{};
  GetClientRect(hwnd, &client);
  g_renderer.Resize(client.right, client.bottom);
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
    WatchDevices(hwnd);
    RemoveOldExe();
    CheckForUpdate(hwnd, false);
    FollowDefaultDevice();
    RefreshPresets();
    CheckConfig(hwnd);
    ApplyAppearance(hwnd);
    g_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    AddTray(hwnd);
    g_settings = apo::LoadSettings(SettingsPath());
    g_view->SetShowPhase(g_settings.showPhase);
    RegisterHotkeys(hwnd);
    if (!g_presetArg.empty() && !g_profilePath.empty()) {
      ApplyPreset(hwnd, g_presetArg);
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
    if (g_view) {
      UpdateSpectrum(hwnd);
      if (wp != SIZE_MINIMIZED && IsWindowVisible(hwnd)) {
        Draw(hwnd);
        ValidateRect(hwnd, nullptr);
      }
    }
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
  case WM_SYSKEYDOWN:
    if (g_view->CapturingHotkey()) {
      uint32_t mods = 0;
      if (GetKeyState(VK_CONTROL) < 0)
        mods |= MOD_CONTROL;
      if (GetKeyState(VK_MENU) < 0)
        mods |= MOD_ALT;
      if (GetKeyState(VK_SHIFT) < 0)
        mods |= MOD_SHIFT;
      if (GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0)
        mods |= MOD_WIN;
      AfterInput(hwnd, g_view->OnHotkeyKey(static_cast<UINT>(wp), mods));
      if (!g_view->CapturingHotkey() && !g_captureTarget)
        InvalidateRect(hwnd, nullptr, FALSE);
      return 0;
    }
    if (msg == WM_SYSKEYDOWN)
      break;
    if (wp == 'B' && !g_view->Editing() && GetKeyState(VK_CONTROL) >= 0) {
      if (!(lp & (1 << 30)))
        SetComparing(hwnd, true);
      return 0;
    }
    AfterInput(hwnd, g_view->OnKey(wp, GetKeyState(VK_SHIFT) < 0,
                                   GetKeyState(VK_CONTROL) < 0));
    return 0;
  case WM_COPYDATA: {
    const auto *data = reinterpret_cast<const COPYDATASTRUCT *>(lp);
    if (!data || data->dwData != kApplyPresetData || data->cbData < 2)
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
      g_view->SetEnabled(!g_view->GetProfile().enabled);
    } else if (wp >= kFirstPresetHotkeyId &&
               wp - kFirstPresetHotkeyId < g_settings.presets.size()) {
      ApplyPreset(hwnd, FromUtf8(g_settings.presets[wp - kFirstPresetHotkeyId]
                                     .preset));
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
    if ((wp == 'b' || wp == 'B') && g_comparing)
      return 0;
    AfterInput(hwnd, g_view->OnChar(static_cast<wchar_t>(wp)));
    return 0;
  case WM_LBUTTONDBLCLK:
    AfterInput(hwnd, g_view->OnDoubleClick(ToDips(GET_X_LPARAM(lp)),
                                           ViewY(GET_Y_LPARAM(lp))));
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
      g_update = result->release;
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
    std::unique_ptr<std::optional<std::string>> body(
        reinterpret_cast<std::optional<std::string> *>(lp));
    FinishUpdate(hwnd, *body);
    return 0;
  }
  case kPluginEdited: {
    std::unique_ptr<PluginEdit> edit(reinterpret_cast<PluginEdit *>(lp));
    FinishPluginEdit(hwnd, *edit);
    AfterInput(hwnd, true);
    return 0;
  }
  case kDevicesChanged:
    if (KillTimer(hwnd, kSaveTimer))
      SaveNow();
    FollowDefaultDevice();
    CheckConfig(hwnd);
    InvalidateRect(hwnd, nullptr, FALSE);
    return 0;
  case WM_TIMER:
    if (wp == kSpectrumTimer && g_capture) {
      bool idle = g_capture->Silent() && !g_view->SpectrumVisible();
      if (idle != g_spectrumIdle) {
        g_spectrumIdle = idle;
        SetTimer(hwnd, kSpectrumTimer,
                 idle ? kSpectrumIdleIntervalMs : kSpectrumIntervalMs, nullptr);
      }
      if (idle)
        return 0;
      if (g_view->SetSpectrum(g_capture->Bands(kSpectrumBands, apo::kCurveMinHz,
                                               apo::kCurveMaxHz)))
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
  case WM_ERASEBKGND:
    return 1;
  case WM_PAINT:
    ValidateRect(hwnd, nullptr);
    Draw(hwnd);
    return 0;
  case WM_DESTROY:
    KillTimer(hwnd, kSpectrumTimer);
    StopWatchingDevices();
    g_capture.reset();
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
        g_startHidden = true;
      } else if (wcscmp(argv[i], L"--preset") == 0 && i + 1 < argc) {
        g_presetArg = argv[++i];
        g_startHidden = true;
      } else {
        g_profileArg = argv[i];
      }
    }
    LocalFree(argv);
  }

  if (g_profileArg.empty()) {
    g_instanceMutex = CreateMutexW(nullptr, TRUE, L"ApoGUI.SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
      if (HWND existing = FindWindowW(L"ApoGUI", nullptr)) {
        if (!g_presetArg.empty()) {
          COPYDATASTRUCT data{kApplyPresetData,
                              static_cast<DWORD>((g_presetArg.size() + 1) *
                                                 sizeof(wchar_t)),
                              g_presetArg.data()};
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
  HWND hwnd = CreateWindowExW(
      WS_EX_NOREDIRECTIONBITMAP, L"ApoGUI", L"ApoGUI", WS_OVERLAPPEDWINDOW,
      CW_USEDEFAULT,
      CW_USEDEFAULT, MulDiv(1100, dpi, 96), MulDiv(680, dpi, 96), nullptr,
      nullptr, inst, nullptr);
  if (!hwnd)
    return 1;
  if (!g_startHidden)
    ShowWindow(hwnd, show);

  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  return 0;
}
