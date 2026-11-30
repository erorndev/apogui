#include "app/App.h"

AppState g_app;

void OfferFirstTimeSetup(HWND hwnd, const std::filesystem::path &dir)
{
  std::wstring prompt =
      L"ApoGUI will import your current Equalizer APO settings into "
      L"apogui.yaml and point config.txt to apogui.txt.\n\n"
      L"Your current config.txt is saved as config.txt.apogui-backup, and "
      L"files like peace.txt are left untouched.\n\nContinue?";
  if (MessageBoxW(hwnd, prompt.c_str(), L"ApoGUI",
                  MB_YESNO | MB_ICONQUESTION) != IDYES)
    return;

  if (auto error = apo::RunFirstTimeSetup(dir))
    MessageBoxW(hwnd, FromAnsi(*error).c_str(), L"ApoGUI",
                MB_OK | MB_ICONWARNING);
}

std::unique_ptr<apo::MainView> CreateView(HWND hwnd)
{
  std::filesystem::path path = g_app.profileArg;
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

  g_app.profilePath = path;
  if (apo::MigrateLegacyDevice(path.parent_path(), *profile))
    apo::SaveProfile(path, *profile);
  g_app.generic = *profile;
  return std::make_unique<apo::MainView>(std::move(*profile), L"");
}

std::filesystem::path ConfigDir() { return g_app.profilePath.parent_path(); }

bool WriteApoFile()
{
  std::vector<std::string> active;
  for (const apo::AudioDevice &device : apo::ListOutputDevices())
    active.push_back(device.apoName);
  return apo::SaveConfig(
      ConfigDir() / apo::kApoFile,
      apo::BuildApoConfig(g_app.generic, apo::LoadDeviceProfiles(ConfigDir()),
                          active, g_app.generic.enabled && !g_app.comparing));
}

void PreviewAppearance(HWND hwnd, const apo::ThemeSettings &theme)
{
  apo::ThemeChoice choice = apo::ChooseTheme(theme, apo::SystemPrefersDark(),
                                             apo::ReadSystemAccents());
  g_app.palette = apo::BuildPalette(choice);
  g_app.view->SetPalette(g_app.palette);
  g_app.renderer.SetBackground(g_app.palette.background.rgb);
  InvalidateRect(hwnd, nullptr, FALSE);
}

void ApplyAppearance(HWND hwnd)
{
  apo::ThemeChoice choice = apo::ChooseTheme(
      g_app.settings.theme, apo::SystemPrefersDark(), apo::ReadSystemAccents());
  g_app.palette = apo::BuildPalette(choice);
  apo::ApplyWindowAppearance(hwnd, g_app.palette);
  g_app.view->SetPalette(g_app.palette);
  g_app.renderer.SetBackground(g_app.palette.background.rgb);
}

void SaveNow()
{
  if (g_app.profilePath.empty())
    return;
  apo::Profile profile = g_app.view->GetProfile();
  bool saved = true;
  if (apo::DeviceKey(profile.device).empty()) {
    g_app.generic = profile;
  } else {
    g_app.generic.enabled = profile.enabled;
    std::filesystem::path path =
        apo::DeviceProfilePath(ConfigDir(), profile.device);
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    saved = apo::SaveProfile(path, profile);
  }
  saved = saved && apo::SaveProfile(g_app.profilePath, g_app.generic) &&
          WriteApoFile();
  g_app.view->SetMessage(saved ? L""
                               : L"Couldn't save. Check that the Equalizer APO "
                                 L"config folder is writable.");
}

void EditDevice(const std::string &device)
{
  if (g_app.profilePath.empty() || device == g_app.view->GetProfile().device)
    return;
  SaveNow();
  apo::Profile next = g_app.generic;
  if (!device.empty()) {
    auto saved = apo::LoadProfile(apo::DeviceProfilePath(ConfigDir(), device));
    next = saved ? *saved : g_app.view->GetProfile();
    next.device = device;
  }
  next.enabled = g_app.generic.enabled;
  g_app.view->SwitchProfile(std::move(next));
  SaveNow();
}

void RemoveDeviceEq(const std::string &device)
{
  std::error_code ec;
  std::filesystem::remove(apo::DeviceProfilePath(ConfigDir(), device), ec);
  apo::Profile next = g_app.generic;
  g_app.view->SwitchProfile(std::move(next));
  SaveNow();
}

bool HasDeviceEq(const std::string &device)
{
  std::error_code ec;
  return std::filesystem::exists(apo::DeviceProfilePath(ConfigDir(), device),
                                 ec);
}

void FollowDefaultDevice()
{
  if (g_app.profilePath.empty())
    return;
  auto device = apo::DefaultOutputDevice();
  std::string target =
      device && HasDeviceEq(device->apoName) ? device->apoName : std::string();
  const std::string &current = g_app.view->GetProfile().device;
  if (target.empty() ? !current.empty() : !apo::SameDevice(current, target))
    EditDevice(target);
  else
    WriteApoFile();
}

void SetComparing(HWND hwnd, bool comparing)
{
  if (g_app.comparing == comparing || g_app.profilePath.empty())
    return;
  g_app.comparing = comparing;
  WriteApoFile();
  g_app.view->SetComparing(comparing);
  InvalidateRect(hwnd, nullptr, FALSE);
}

std::wstring TrayTip()
{
  std::wstring preset = g_app.view->PresetName();
  std::wstring tip = L"ApoGUI";
  if (!preset.empty())
    tip += L": " + preset;
  if (!g_app.view->GetProfile().enabled)
    tip += L" (off)";
  return tip;
}

void AddTray(HWND hwnd)
{
  HICON icon = static_cast<HICON>(LoadImageW(
      GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON,
      GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
  if (!icon)
    icon = LoadIcon(nullptr, IDI_APPLICATION);
  g_app.tray.Add(hwnd, icon, TrayTip());
}

void AfterInput(HWND hwnd, bool redraw)
{
  if (auto action = g_app.view->TakeAction()) {
    InvalidateRect(hwnd, nullptr, FALSE);
    UpdateWindow(hwnd);
    HandleAction(hwnd, *action);
    redraw = true;
  }
  if (g_app.view->TakeEdited())
    SetTimer(hwnd, kSaveTimer, kSaveDelayMs, nullptr);
  if (redraw)
    InvalidateRect(hwnd, nullptr, FALSE);
  g_app.tray.Update(TrayTip());
  SyncHotkeyCapture();
}

void ShowError(HWND hwnd, const std::wstring &message)
{
  MessageBoxW(hwnd, message.c_str(), L"ApoGUI", MB_OK | MB_ICONWARNING);
}

std::filesystem::path PresetFolder()
{
  return ConfigDir() / apo::kPresetFolder;
}

void RefreshPresets()
{
  if (!g_app.profilePath.empty())
    g_app.view->SetPresetNames(apo::ListPresets(PresetFolder()));
}

void CheckConfig(HWND hwnd)
{
  if (g_app.profilePath.empty())
    return;
  bool uses = apo::UsesApoGui(ConfigDir());
  bool changed = g_app.view->SetConfigWarning(!uses);

  using Status = apo::MainView::Status;
  std::string target = g_app.view->GetProfile().device;
  if (target.empty()) {
    if (auto device = apo::DefaultOutputDevice())
      target = device->apoName;
  }
  std::wstring name =
      target.empty() ? L"this device" : apo::DeviceDisplayName(target);
  if (!target.empty() && !apo::ApoInstalledOn(target))
    changed |= g_app.view->SetStatus(
        Status::Problem, L"Equalizer APO isn't installed on " + name +
                             L". Add it with the Equalizer APO Configurator.");
  else if (!uses)
    changed |= g_app.view->SetStatus(
        Status::Problem, L"Equalizer APO isn't reading ApoGUI's settings");
  else if (!g_app.view->GetProfile().enabled)
    changed |= g_app.view->SetStatus(Status::Off, L"Equalizer is off");
  else
    changed |= g_app.view->SetStatus(Status::Running,
                                     L"Equalizer APO is running on " + name);
  if (changed)
    InvalidateRect(hwnd, nullptr, FALSE);
}

void ApplyPreset(HWND hwnd, const std::wstring &name)
{
  if (auto preset = apo::LoadPreset(PresetFolder(), name))
    g_app.view->LoadPreset(*preset, name);
  else
    ShowError(hwnd, L"Couldn't read the preset " + name + L".");
}

void ShowWindowFromTray(HWND hwnd)
{
  ShowWindow(hwnd, IsIconic(hwnd) ? SW_RESTORE : SW_SHOW);
  SetForegroundWindow(hwnd);
}

std::filesystem::path ExePath()
{
  wchar_t buffer[MAX_PATH]{};
  GetModuleFileNameW(nullptr, buffer, MAX_PATH);
  return buffer;
}

void RemoveOldExe()
{
  std::error_code ec;
  std::filesystem::path old = ExePath();
  old += L".old";
  std::filesystem::remove(old, ec);
}
