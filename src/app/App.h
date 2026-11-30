#pragma once

#include "core/ApoInstall.h"
#include "core/AudioDevices.h"
#include "core/AutoEq.h"
#include "core/ConfigFile.h"
#include "core/DeviceProfiles.h"
#include "core/FirstRun.h"
#include "core/Http.h"
#include "core/PeaceImport.h"
#include "core/Presets.h"
#include "core/Profile.h"
#include "core/Settings.h"
#include "core/TextFile.h"
#include "core/Update.h"
#include "core/Utf8.h"
#include "core/VstPlugin.h"
#include "ui/Appearance.h"
#include "ui/Channels.h"
#include "ui/Gdi.h"
#include "ui/LoopbackCapture.h"
#include "ui/MainView.h"
#include "ui/PopupMenu.h"
#include "ui/Renderer.h"
#include "ui/ResponseCurve.h"
#include "ui/Text.h"
#include "ui/TitleBar.h"
#include "ui/TrayIcon.h"
#include "ui/VstHost.h"

#include <commctrl.h>
#include <dwmapi.h>
#include <mmdeviceapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <uxtheme.h>
#include <windows.h>
#include <windowsx.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <cwchar>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

using apo::Blend;
using apo::FromAnsi;
using apo::FromUtf8;
using apo::ToColorRef;
using apo::ToUtf8;

inline constexpr ULONG_PTR kApplyPresetData = 0x41504F47;
inline constexpr UINT_PTR kSaveTimer = 1;
inline constexpr UINT kSaveDelayMs = 300;
inline constexpr UINT_PTR kSpectrumTimer = 2;
inline constexpr UINT kSpectrumIntervalMs = 33;
inline constexpr UINT kSpectrumIdleIntervalMs = 250;
inline constexpr UINT_PTR kDevicesTimer = 3;
inline constexpr UINT kDevicesDelayMs = 250;
inline constexpr size_t kSpectrumBands = 160;
inline constexpr UINT kDevicesChanged = WM_APP + 3;
inline constexpr UINT kUpdateChecked = WM_APP + 4;
inline constexpr UINT kUpdateDownloaded = WM_APP + 5;
inline constexpr UINT kPluginEdited = WM_APP + 6;
inline constexpr int kPowerHotkeyId = 1;
inline constexpr int kFirstPresetHotkeyId = 100;
inline constexpr wchar_t kRunKey[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
inline constexpr wchar_t kRunValue[] = L"ApoGUI";

struct UpdateResult {
  std::optional<apo::Release> release;
  bool manual = false;
};

enum class PluginAction { Settings, Toggle, MoveUp, MoveDown, Remove };

struct PluginEdit {
  std::string device;
  std::optional<apo::VstPlugin> original;
  int exitCode;
  std::filesystem::path state;
};

struct AppState {
  std::filesystem::path profileArg;
  std::wstring presetArg;
  bool startHidden = false;
  HANDLE instanceMutex = nullptr;

  std::filesystem::path profilePath;
  apo::Profile generic;
  apo::Settings settings;

  apo::Renderer renderer;
  apo::Text text;
  std::unique_ptr<apo::MainView> view;
  apo::TitleBar titleBar;
  apo::Palette palette;
  apo::TrayIcon tray;
  UINT taskbarCreated = 0;

  bool comparing = false;
  bool quitting = false;
  std::optional<std::string> captureTarget;
  int registeredPresetHotkeys = 0;
  HWND hotkeyWindow = nullptr;
  bool hotkeysSuspended = false;

  std::unique_ptr<apo::LoopbackCapture> capture;
  bool spectrumIdle = false;

  std::optional<apo::Release> update;
  bool downloading = false;
  bool editingPlugin = false;
  HANDLE pluginProcess = nullptr;
  std::filesystem::path pluginState;
};

extern AppState g_app;

std::unique_ptr<apo::MainView> CreateView(HWND hwnd);
void OfferFirstTimeSetup(HWND hwnd, const std::filesystem::path &dir);
std::filesystem::path ConfigDir();
std::filesystem::path PresetFolder();
std::filesystem::path SettingsPath();
std::filesystem::path ExePath();
void RemoveOldExe();

bool WriteApoFile();
void SaveNow();
void EditDevice(const std::string &device);
void RemoveDeviceEq(const std::string &device);
bool HasDeviceEq(const std::string &device);
void FollowDefaultDevice();
void CheckConfig(HWND hwnd);
void RefreshPresets();
void ApplyPreset(HWND hwnd, const std::wstring &name);
bool ApplyImported(HWND hwnd, const apo::ImportResult &imported,
                   const wchar_t *empty);

void SetComparing(HWND hwnd, bool comparing);
void AfterInput(HWND hwnd, bool redraw);
void ShowError(HWND hwnd, const std::wstring &message);

std::wstring TrayTip();
void AddTray(HWND hwnd);
void ShowWindowFromTray(HWND hwnd);

std::wstring HotkeyText(const apo::Hotkey &hotkey);
std::vector<std::wstring> RegisterHotkeys(HWND hwnd);
void SyncHotkeyCapture();
void SaveSettingsAndHotkeys(HWND hwnd);
void UpdateSpectrum(HWND hwnd);
bool StartsWithWindows();
void SetStartWithWindows(bool start);

void WatchDevices(HWND hwnd);
void StopWatchingDevices();

void ShowHeadphonePicker(HWND owner);
void ShowAbout(HWND owner);
std::optional<uint32_t>
ShowColorPicker(HWND owner, const wchar_t *title, uint32_t initialRgb,
                bool background,
                const std::function<void(uint32_t)> &onPreview = {});

void CheckForUpdate(HWND hwnd, bool manual);
bool HasUpdate();
void InstallUpdate(HWND hwnd);
void FinishUpdate(HWND hwnd, const std::wstring &error);

void AddPlugin(HWND hwnd);
void ApplyPluginAction(HWND hwnd, size_t index, PluginAction action);
void FinishPluginEdit(HWND hwnd, const PluginEdit &edit);
void ClosePluginEditor();

UINT ShowMenu(HWND hwnd, HMENU menu, const D2D1_RECT_F &anchor);
void ShowTrayMenu(HWND hwnd);
void HandleAction(HWND hwnd, const apo::ViewAction &action);
void ImportPeacePresets(HWND hwnd);

enum class ThemeColor { Accent, Background };

void CommitTheme(HWND hwnd);
std::optional<uint32_t> ThemeColorValue(ThemeColor which);
void SetThemeColor(HWND hwnd, ThemeColor which, std::optional<uint32_t> rgb);
void PickThemeColor(HWND hwnd, HWND owner, ThemeColor which,
                    const std::function<void()> &onPreview);
void ShowSettings(HWND owner);
void BeginPowerHotkeyCapture();
void ToggleSpectrum(HWND hwnd);
void TogglePhase(HWND hwnd);

void ApplyAppearance(HWND hwnd);
void PreviewAppearance(HWND hwnd, const apo::ThemeSettings &theme);
float ToDips(int pixels);
float ViewY(int pixels);
