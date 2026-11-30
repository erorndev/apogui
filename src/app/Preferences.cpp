#include "app/App.h"

std::filesystem::path SettingsPath()
{
  PWSTR folder = nullptr;
  std::filesystem::path path;
  if (SUCCEEDED(
          SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &folder)))
    path = std::filesystem::path(folder) / L"ApoGUI" / L"settings.yaml";
  CoTaskMemFree(folder);
  return path;
}

namespace
{

  std::wstring KeyName(UINT vk)
  {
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

}

std::wstring HotkeyText(const apo::Hotkey &hotkey)
{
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

namespace
{

  void UnregisterHotkeys(HWND hwnd)
  {
    UnregisterHotKey(hwnd, kPowerHotkeyId);
    for (int i = 0; i < g_app.registeredPresetHotkeys; ++i)
      UnregisterHotKey(hwnd, kFirstPresetHotkeyId + i);
    g_app.registeredPresetHotkeys = 0;
  }

}

std::vector<std::wstring> RegisterHotkeys(HWND hwnd)
{
  UnregisterHotkeys(hwnd);
  g_app.hotkeyWindow = hwnd;
  if (g_app.view && g_app.view->CapturingHotkey()) {
    g_app.hotkeysSuspended = true;
    return {};
  }
  g_app.hotkeysSuspended = false;

  std::vector<std::wstring> failed;
  auto add = [&](int id, const apo::Hotkey &hotkey) {
    if (!RegisterHotKey(hwnd, id, hotkey.modifiers | MOD_NOREPEAT, hotkey.key))
      failed.push_back(HotkeyText(hotkey));
  };
  if (g_app.settings.power)
    add(kPowerHotkeyId, *g_app.settings.power);
  for (const apo::Hotkey &hotkey : g_app.settings.presets)
    add(kFirstPresetHotkeyId + g_app.registeredPresetHotkeys++, hotkey);
  return failed;
}

void SyncHotkeyCapture()
{
  HWND hwnd = g_app.hotkeyWindow;
  if (!hwnd || !g_app.view)
    return;
  bool capturing = g_app.view->CapturingHotkey();
  if (capturing == g_app.hotkeysSuspended)
    return;
  if (capturing) {
    UnregisterHotkeys(hwnd);
    g_app.hotkeysSuspended = true;
  } else {
    RegisterHotkeys(hwnd);
  }
}

void SaveSettingsAndHotkeys(HWND hwnd)
{
  apo::SaveSettings(SettingsPath(), g_app.settings);
  std::vector<std::wstring> failed = RegisterHotkeys(hwnd);
  if (failed.empty())
    return;
  std::wstring message = L"These shortcuts are already used by another app:\n";
  for (const std::wstring &f : failed)
    message += L"\n" + f;
  ShowError(hwnd, message);
}

void UpdateSpectrum(HWND hwnd)
{
  bool want =
      g_app.settings.showSpectrum && IsWindowVisible(hwnd) && !IsIconic(hwnd);
  if (want) {
    if (!g_app.capture)
      g_app.capture = std::make_unique<apo::LoopbackCapture>();
    g_app.capture->SetActive(true);
    g_app.spectrumIdle = false;
    SetTimer(hwnd, kSpectrumTimer, kSpectrumIntervalMs, nullptr);
  } else {
    if (g_app.capture)
      g_app.capture->SetActive(false);
    KillTimer(hwnd, kSpectrumTimer);
    if (g_app.view->SetSpectrum({}))
      InvalidateRect(hwnd, nullptr, FALSE);
  }
}

bool StartsWithWindows()
{
  return RegGetValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, RRF_RT_REG_SZ,
                      nullptr, nullptr, nullptr) == ERROR_SUCCESS;
}

void SetStartWithWindows(bool start)
{
  HKEY key;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &key) !=
      ERROR_SUCCESS)
    return;
  if (start) {
    std::wstring command = L"\"" + ExePath().wstring() + L"\" --tray";
    RegSetValueExW(key, kRunValue, 0, REG_SZ,
                   reinterpret_cast<const BYTE *>(command.c_str()),
                   static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
  } else {
    RegDeleteValueW(key, kRunValue);
  }
  RegCloseKey(key);
}
