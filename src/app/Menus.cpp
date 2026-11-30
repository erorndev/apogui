#include "app/App.h"

#include <functional>

namespace
{

  class MenuCommands
  {
  public:
    UINT Add(std::function<void()> run)
    {
      runs_.push_back(std::move(run));
      return static_cast<UINT>(runs_.size());
    }

    UINT Append(HMENU menu, const std::wstring &label,
                std::function<void()> run, UINT flags = 0)
    {
      UINT id = Add(std::move(run));
      AppendMenuW(menu, MF_STRING | flags, id, label.c_str());
      return id;
    }

    void Run(UINT id) const
    {
      if (id >= 1 && id <= runs_.size())
        runs_[id - 1]();
    }

  private:
    std::vector<std::function<void()>> runs_;
  };

  UINT Checked(bool checked) { return checked ? MF_CHECKED : 0; }

  UINT Grayed(bool grayed) { return grayed ? MF_GRAYED : 0; }

  void AppendSubmenu(HMENU menu, HMENU submenu, const std::wstring &label)
  {
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(submenu),
                label.c_str());
  }

  void AppendSeparator(HMENU menu)
  {
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  }

  std::optional<uint32_t> &ThemeSlot(apo::ThemeSettings &theme,
                                     ThemeColor which)
  {
    return which == ThemeColor::Accent ? theme.accentRgb : theme.backgroundRgb;
  }

}

void CommitTheme(HWND hwnd)
{
  apo::SaveSettings(SettingsPath(), g_app.settings);
  ApplyAppearance(hwnd);
  SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
               SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                   SWP_NOACTIVATE);
  InvalidateRect(hwnd, nullptr, FALSE);
}

std::optional<uint32_t> ThemeColorValue(ThemeColor which)
{
  return ThemeSlot(g_app.settings.theme, which);
}

void SetThemeColor(HWND hwnd, ThemeColor which, std::optional<uint32_t> rgb)
{
  ThemeSlot(g_app.settings.theme, which) = rgb;
  CommitTheme(hwnd);
}

void PickThemeColor(HWND hwnd, HWND owner, ThemeColor which,
                    const std::function<void()> &onPreview)
{
  bool background = which == ThemeColor::Background;
  uint32_t current =
      background ? g_app.palette.background.rgb : g_app.palette.accent.rgb;
  apo::ThemeSettings saved = g_app.settings.theme;
  auto chosen = ShowColorPicker(
      owner, background ? L"Background color" : L"Accent color", current,
      background, [hwnd, which, &onPreview](uint32_t rgb) {
        ThemeSlot(g_app.settings.theme, which) = rgb;
        PreviewAppearance(hwnd, g_app.settings.theme);
        if (onPreview)
          onPreview();
      });
  if (chosen) {
    SetThemeColor(hwnd, which, *chosen);
    return;
  }
  g_app.settings.theme = saved;
  PreviewAppearance(hwnd, saved);
  if (onPreview)
    onPreview();
}

void BeginPowerHotkeyCapture()
{
  g_app.captureTarget = std::string();
  g_app.view->BeginHotkeyCapture(L"turning the equalizer on or off");
  SyncHotkeyCapture();
}

void ToggleSpectrum(HWND hwnd)
{
  g_app.settings.showSpectrum = !g_app.settings.showSpectrum;
  apo::SaveSettings(SettingsPath(), g_app.settings);
  UpdateSpectrum(hwnd);
}

void TogglePhase(HWND hwnd)
{
  g_app.settings.showPhase = !g_app.settings.showPhase;
  apo::SaveSettings(SettingsPath(), g_app.settings);
  g_app.view->SetShowPhase(g_app.settings.showPhase);
  InvalidateRect(hwnd, nullptr, FALSE);
}

UINT ShowMenu(HWND hwnd, HMENU menu, const D2D1_RECT_F &anchor)
{
  float scale = g_app.renderer.Dpi() / 96.0f;
  POINT p{
      static_cast<LONG>(anchor.left * scale),
      static_cast<LONG>((anchor.bottom + apo::theme::kTitleBarHeight) * scale)};
  ClientToScreen(hwnd, &p);
  p.y += static_cast<LONG>(4 * scale);
  float top = apo::theme::kTitleBarHeight;
  RECT button{static_cast<LONG>(anchor.left * scale),
              static_cast<LONG>((anchor.top + top) * scale),
              static_cast<LONG>(anchor.right * scale),
              static_cast<LONG>((anchor.bottom + top) * scale)};
  MapWindowPoints(hwnd, nullptr, reinterpret_cast<POINT *>(&button), 2);
  UINT id = apo::ShowPopupMenu(hwnd, menu, p, apo::MenuAnchor::TopLeft,
                               g_app.palette, &button);
  DestroyMenu(menu);
  return id;
}

std::optional<std::filesystem::path> PickFile(HWND hwnd, bool save,
                                              const std::wstring &name)
{
  using Microsoft::WRL::ComPtr;
  ComPtr<IFileDialog> dialog;
  if (FAILED(CoCreateInstance(
          save ? CLSID_FileSaveDialog : CLSID_FileOpenDialog, nullptr,
          CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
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

void CreatePresetShortcut(HWND hwnd, const std::wstring &name)
{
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
  bool ok =
      !folder.empty() &&
      SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                 IID_PPV_ARGS(&shell))) &&
      SUCCEEDED(shell->SetPath(exe)) &&
      SUCCEEDED(shell->SetArguments(args.c_str())) &&
      SUCCEEDED(shell->SetIconLocation(exe, 0)) &&
      SUCCEEDED(shell->SetDescription((L"Switch ApoGUI to " + name).c_str())) &&
      SUCCEEDED(shell.As(&file)) && SUCCEEDED(file->Save(link.c_str(), TRUE));
  if (ok)
    MessageBoxW(
        hwnd,
        (L"Created \"" + link.filename().wstring() + L"\" on your desktop.")
            .c_str(),
        L"ApoGUI", MB_OK | MB_ICONINFORMATION);
  else
    ShowError(hwnd, L"Couldn't create the shortcut.");
}

void ImportPeacePresets(HWND hwnd)
{
  std::filesystem::path dir = g_app.profilePath.parent_path();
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
                   const wchar_t *empty)
{
  if (imported.profile.bands.empty() && imported.profile.preampDb == 0.0) {
    ShowError(hwnd, empty);
    return false;
  }
  g_app.view->ImportProfile(imported.profile);
  if (!imported.unsupported.empty()) {
    std::wstring message = L"Imported. These lines were skipped:\n";
    for (size_t i = 0; i < imported.unsupported.size() && i < 10; ++i)
      message += L"\n" + FromAnsi(imported.unsupported[i]);
    if (imported.unsupported.size() > 10)
      message += L"\n...";
    MessageBoxW(hwnd, message.c_str(), L"ApoGUI", MB_OK | MB_ICONINFORMATION);
  }
  return true;
}

void ImportFile(HWND hwnd)
{
  auto path = PickFile(hwnd, false, L"");
  if (path)
    ApplyImported(hwnd, apo::ImportFile(*path),
                  L"No filters were found in this file.");
}

void PasteEq(HWND hwnd)
{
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

void ExportFile(HWND hwnd)
{
  std::wstring name = g_app.view->PresetName();
  auto path = PickFile(hwnd, true, (name.empty() ? L"ApoGUI" : name) + L".txt");
  if (!path)
    return;
  apo::Profile profile = apo::EqualizerOnly(g_app.view->GetProfile());
  if (!apo::SaveConfig(*path, apo::ToApoConfig(profile)))
    ShowError(hwnd, L"Couldn't write " + path->wstring());
}

void ShowTrayMenu(HWND hwnd)
{
  std::vector<std::wstring> names = g_app.profilePath.empty()
                                        ? std::vector<std::wstring>{}
                                        : apo::ListPresets(PresetFolder());
  std::wstring current = g_app.view->PresetName();
  MenuCommands commands;

  HMENU presets = CreatePopupMenu();
  for (const std::wstring &name : names)
    commands.Append(
        presets, name, [hwnd, name] { ApplyPreset(hwnd, name); },
        Checked(name == current));
  if (names.empty())
    AppendMenuW(presets, MF_STRING | MF_GRAYED, 0, L"No saved presets");

  HMENU menu = CreatePopupMenu();
  UINT open = commands.Append(menu, L"Open ApoGUI",
                              [hwnd] { ShowWindowFromTray(hwnd); });
  SetMenuDefaultItem(menu, open, FALSE);
  AppendSeparator(menu);
  bool enabled = g_app.view->GetProfile().enabled;
  commands.Append(
      menu, L"Equalizer on", [enabled] { g_app.view->SetEnabled(!enabled); },
      Checked(enabled));
  AppendSubmenu(menu, presets, L"Presets");
  AppendSeparator(menu);
  commands.Append(menu, L"Exit", [hwnd] {
    g_app.quitting = true;
    PostMessageW(hwnd, WM_CLOSE, 0, 0);
  });

  POINT p;
  GetCursorPos(&p);
  SetForegroundWindow(hwnd);
  UINT id = apo::ShowPopupMenu(hwnd, menu, p, apo::MenuAnchor::BottomLeft,
                               g_app.palette);
  DestroyMenu(menu);
  commands.Run(id);
  AfterInput(hwnd, true);
}

HMENU CrossfeedMenu(MenuCommands &commands)
{
  HMENU menu = CreatePopupMenu();
  int level = g_app.view->GetProfile().crossfeed;
  for (int i = 0; i <= static_cast<int>(std::size(apo::kCrossfeedLevels));
       ++i) {
    std::wstring label = i == 0 ? L"Off" : apo::kCrossfeedLevels[i - 1].name;
    commands.Append(
        menu, label, [i] { g_app.view->SetCrossfeed(i); }, Checked(level == i));
  }
  return menu;
}

HMENU PluginsMenu(HWND hwnd, MenuCommands &commands)
{
  const auto &plugins = g_app.view->GetProfile().plugins;
  HMENU menu = CreatePopupMenu();
  for (size_t i = 0; i < plugins.size(); ++i) {
    HMENU item = CreatePopupMenu();
    auto act = [hwnd, i](PluginAction action) {
      return [hwnd, i, action] { ApplyPluginAction(hwnd, i, action); };
    };
    UINT busy = Grayed(g_app.editingPlugin);
    commands.Append(item, L"Settings...", act(PluginAction::Settings), busy);
    commands.Append(item, L"On", act(PluginAction::Toggle),
                    Checked(plugins[i].enabled) | busy);
    if (i > 0)
      commands.Append(item, L"Move up", act(PluginAction::MoveUp), busy);
    if (i + 1 < plugins.size())
      commands.Append(item, L"Move down", act(PluginAction::MoveDown), busy);
    AppendSeparator(item);
    commands.Append(item, L"Remove", act(PluginAction::Remove), busy);
    std::wstring label = FromUtf8(apo::DisplayName(plugins[i]));
    if (!plugins[i].enabled)
      label += L"\tOff";
    AppendSubmenu(menu, item, label);
  }
  if (!plugins.empty())
    AppendSeparator(menu);
  commands.Append(
      menu, L"Add plugin...", [hwnd] { AddPlugin(hwnd); },
      Grayed(g_app.editingPlugin));
  return menu;
}

void ShowEffectsMenu(HWND hwnd, const D2D1_RECT_F &anchor)
{
  MenuCommands commands;
  HMENU menu = CreatePopupMenu();

  int level = g_app.view->GetProfile().crossfeed;
  std::wstring crossfeedLabel = L"Crossfeed\t";
  crossfeedLabel += level == 0 ? L"Off" : apo::kCrossfeedLevels[level - 1].name;
  AppendSubmenu(menu, CrossfeedMenu(commands), crossfeedLabel);

  size_t pluginCount = g_app.view->GetProfile().plugins.size();
  std::wstring pluginLabel = L"Plugins";
  if (pluginCount > 0)
    pluginLabel += std::format(L"\t{}", pluginCount);
  AppendSubmenu(menu, PluginsMenu(hwnd, commands), pluginLabel);

  commands.Run(ShowMenu(hwnd, menu, anchor));
}

void ShowMoreMenu(HWND hwnd, const D2D1_RECT_F &anchor)
{
  MenuCommands commands;
  HMENU menu = CreatePopupMenu();

  commands.Append(menu, L"Settings...\tCtrl+,", [hwnd] { ShowSettings(hwnd); });

  if (g_app.downloading)
    AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, L"Downloading update...");
  else if (HasUpdate())
    commands.Append(menu, L"Update to " + FromUtf8(g_app.update->version),
                    [hwnd] { InstallUpdate(hwnd); });
  else
    commands.Append(menu, L"Check for updates",
                    [hwnd] { CheckForUpdate(hwnd, true); });
  commands.Append(menu, L"About ApoGUI", [hwnd] { ShowAbout(hwnd); });
  commands.Append(menu, L"Exit ApoGUI", [hwnd] {
    g_app.quitting = true;
    PostMessageW(hwnd, WM_CLOSE, 0, 0);
  });

  commands.Run(ShowMenu(hwnd, menu, anchor));
}

bool IsCurrentPreset(const std::wstring &name, const std::string &device)
{
  return g_app.view->PresetName() == name &&
         g_app.view->GetProfile().device == device;
}

void DeleteCurrentPreset(HWND hwnd, const std::wstring &current,
                         const std::string &device)
{
  if (!IsCurrentPreset(current, device))
    return;
  std::wstring prompt =
      L"Delete the preset \"" + current + L"\"? This can't be undone.";
  if (MessageBoxW(hwnd, prompt.c_str(), L"ApoGUI",
                  MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES ||
      !IsCurrentPreset(current, device))
    return;
  if (apo::DeletePreset(PresetFolder(), current)) {
    g_app.view->SetPresetName(L"");
    apo::SetPresetHotkey(g_app.settings, ToUtf8(current), std::nullopt);
    SaveSettingsAndHotkeys(hwnd);
  } else {
    ShowError(hwnd, L"Couldn't delete the preset.");
  }
  RefreshPresets();
}

void ShowPresetMenu(HWND hwnd, const D2D1_RECT_F &anchor)
{
  bool storage = !g_app.profilePath.empty();
  std::vector<std::wstring> names =
      storage ? apo::ListPresets(PresetFolder()) : std::vector<std::wstring>{};
  g_app.view->SetPresetNames(names);
  std::wstring current = g_app.view->PresetName();
  std::string device = g_app.view->GetProfile().device;
  bool hasCurrent = storage && !current.empty();
  MenuCommands commands;

  HMENU menu = CreatePopupMenu();
  if (storage) {
    if (hasCurrent)
      commands.Append(menu, L"Save “" + current + L"”",
                      [hwnd, current, device] {
                        if (!IsCurrentPreset(current, device))
                          return;
                        if (!apo::SavePreset(PresetFolder(), current,
                                             g_app.view->GetProfile()))
                          ShowError(hwnd, L"Couldn't save the preset.");
                      });
    commands.Append(menu, L"Save as new preset...",
                    [] { g_app.view->BeginNameEdit(false); });
  }

  HMENU load = CreatePopupMenu();
  if (storage)
    commands.Append(load, L"Find my headphones...",
                    [hwnd] { ShowHeadphonePicker(hwnd); });
  commands.Append(load, L"Paste from autoeq.app", [hwnd] { PasteEq(hwnd); });
  commands.Append(load, L"Import from file...", [hwnd] { ImportFile(hwnd); });
  if (storage)
    commands.Append(load, L"Import Peace presets...",
                    [hwnd] { ImportPeacePresets(hwnd); });
  AppendSeparator(load);
  commands.Append(load, L"Export to file...", [hwnd] { ExportFile(hwnd); });
  AppendSubmenu(menu, load, L"Import and export");

  if (hasCurrent) {
    HMENU manage = CreatePopupMenu();
    commands.Append(manage, L"Rename...", [current, device] {
      if (IsCurrentPreset(current, device))
        g_app.view->BeginNameEdit(true);
    });
    commands.Append(manage, L"Keyboard shortcut...", [current, device] {
      if (!IsCurrentPreset(current, device))
        return;
      g_app.captureTarget = ToUtf8(current);
      g_app.view->BeginHotkeyCapture(current);
      SyncHotkeyCapture();
    });
    commands.Append(manage, L"Create desktop shortcut",
                    [hwnd, current] { CreatePresetShortcut(hwnd, current); });
    AppendSeparator(manage);
    commands.Append(manage, L"Delete", [hwnd, current, device] {
      DeleteCurrentPreset(hwnd, current, device);
    });
    AppendSubmenu(menu, manage, L"This preset");
  }

  if (!names.empty())
    AppendSeparator(menu);
  for (const std::wstring &name : names) {
    std::wstring label = name;
    if (const apo::Hotkey *hotkey =
            apo::FindPresetHotkey(g_app.settings, ToUtf8(name)))
      label += L"\t" + HotkeyText(*hotkey);
    commands.Append(
        menu, label, [hwnd, name] { ApplyPreset(hwnd, name); },
        Checked(name == current));
  }

  commands.Run(ShowMenu(hwnd, menu, anchor));
}

void ShowDeviceMenu(HWND hwnd, const D2D1_RECT_F &anchor)
{
  std::vector<apo::AudioDevice> devices = apo::ListOutputDevices();
  std::string current = g_app.view->GetProfile().device;
  bool found = current.empty();
  MenuCommands commands;

  HMENU menu = CreatePopupMenu();
  commands.Append(
      menu, L"Other devices (shared EQ)", [] { EditDevice(""); },
      Checked(current.empty()));
  AppendSeparator(menu);
  for (const apo::AudioDevice &device : devices) {
    bool same = !current.empty() && apo::SameDevice(current, device.apoName);
    found = found || same;
    std::wstring label = device.name;
    if (HasDeviceEq(device.apoName))
      label += L"\tOwn EQ";
    commands.Append(
        menu, label,
        [same, name = device.apoName] {
          if (!same)
            EditDevice(name);
        },
        Checked(same));
  }
  if (!found)
    AppendMenuW(menu, MF_STRING | MF_CHECKED | MF_GRAYED, 0,
                L"Saved device (not connected)");
  if (!current.empty()) {
    AppendSeparator(menu);
    commands.Append(menu, L"Use the shared EQ on this device",
                    [current] { RemoveDeviceEq(current); });
  }

  commands.Run(ShowMenu(hwnd, menu, anchor));
  InvalidateRect(hwnd, nullptr, FALSE);
}

void ShowChannelMenu(HWND hwnd, const D2D1_RECT_F &anchor)
{
  const apo::Profile &profile = g_app.view->GetProfile();
  std::string current = g_app.view->Channel();
  auto countText = [](size_t count) {
    return count == 0
               ? std::wstring()
               : std::format(L"\t{} band{}", count, count == 1 ? L"" : L"s");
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

  MenuCommands commands;
  HMENU menu = CreatePopupMenu();
  for (size_t i = 0; i < codes.size(); ++i) {
    size_t count = 0;
    if (codes[i].empty())
      count = profile.bands.size();
    else if (const apo::ChannelEq *eq = apo::FindChannel(profile, codes[i]))
      count = eq->bands.size();
    commands.Append(
        menu, apo::ChannelText(codes[i]) + countText(count),
        [code = codes[i]] { g_app.view->SetChannel(code); },
        Checked(codes[i] == current));
    if (i == 0)
      AppendSeparator(menu);
  }
  commands.Run(ShowMenu(hwnd, menu, anchor));
}

void ShowBandMenu(HWND hwnd, const D2D1_RECT_F &anchor)
{
  using Op = apo::MainView::BulkOp;
  const auto &bands = g_app.view->CurrentBands();
  MenuCommands commands;
  HMENU menu = CreatePopupMenu();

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
  for (const ToneItem &item : kTones) {
    double gain = apo::ToneGain(bands, item.tone);
    std::wstring suffix =
        gain == 0.0 ? L"" : std::format(L"\t{:+.1f} dB", gain);
    apo::Tone tone = item.tone;
    commands.Append(menu, item.more + suffix,
                    [tone] { g_app.view->AdjustTone(tone, apo::kToneStepDb); });
    commands.Append(menu, item.less, [tone] {
      g_app.view->AdjustTone(tone, -apo::kToneStepDb);
    });
  }

  auto bulk = [&](const wchar_t *label, Op op) {
    commands.Append(menu, label, [op] { g_app.view->ApplyBulk(op); });
  };
  AppendSeparator(menu);
  bulk(L"Start a 10-band graphic EQ", Op::GraphicEq);
  if (!bands.empty()) {
    AppendSeparator(menu);
    bulk(L"Stronger (gains +25%)", Op::Expand);
    bulk(L"Gentler (gains -20%)", Op::Compress);
    bulk(L"Shift up 1/3 octave", Op::ShiftUp);
    bulk(L"Shift down 1/3 octave", Op::ShiftDown);
    AppendSeparator(menu);
    bulk(L"Flatten all gains", Op::Flatten);
    bulk(L"Remove all bands", Op::Clear);
  }
  commands.Run(ShowMenu(hwnd, menu, anchor));
}

void ApplyHotkey(HWND hwnd, const apo::ViewAction &action)
{
  if (!g_app.captureTarget)
    return;
  std::optional<apo::Hotkey> hotkey;
  if (action.kind == apo::ViewAction::Kind::HotkeySet)
    hotkey = apo::Hotkey{action.modifiers, action.key, {}};
  if (g_app.captureTarget->empty())
    g_app.settings.power = hotkey;
  else
    apo::SetPresetHotkey(g_app.settings, *g_app.captureTarget, hotkey);
  g_app.captureTarget.reset();
  SaveSettingsAndHotkeys(hwnd);
}

void RenameCurrentPreset(HWND hwnd, const std::wstring &name)
{
  std::wstring current = g_app.view->PresetName();
  if (apo::RenamePreset(PresetFolder(), current, name)) {
    apo::RenamePresetHotkey(g_app.settings, ToUtf8(current), ToUtf8(name));
    SaveSettingsAndHotkeys(hwnd);
    g_app.view->SetPresetName(name);
  } else {
    ShowError(hwnd, L"Couldn't rename the preset.");
  }
  RefreshPresets();
}

void HandleAction(HWND hwnd, const apo::ViewAction &action)
{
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
  case Kind::MoreMenu:
    ShowMoreMenu(hwnd, action.anchor);
    break;
  case Kind::EffectsMenu:
    ShowEffectsMenu(hwnd, action.anchor);
    break;
  case Kind::BandMenu:
    ShowBandMenu(hwnd, action.anchor);
    break;
  case Kind::FixConfig:
    if (auto error = apo::PointConfigToApoGui(g_app.profilePath.parent_path()))
      ShowError(hwnd, FromAnsi(*error));
    CheckConfig(hwnd);
    break;
  case Kind::SaveAs:
    if (apo::SavePreset(PresetFolder(), action.name, g_app.view->GetProfile()))
      g_app.view->SetPresetName(action.name);
    else
      ShowError(hwnd, L"Couldn't save the preset.");
    RefreshPresets();
    break;
  case Kind::HotkeySet:
  case Kind::HotkeyClear:
    ApplyHotkey(hwnd, action);
    break;
  case Kind::Rename:
    RenameCurrentPreset(hwnd, action.name);
    break;
  }
}