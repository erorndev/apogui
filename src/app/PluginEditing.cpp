#include "app/App.h"

void EditPlugin(HWND hwnd, int index, const apo::VstPlugin &plugin)
{
  if (g_app.editingPlugin)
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
  g_app.editingPlugin = true;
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

void FinishPluginEdit(HWND hwnd, const PluginEdit &edit)
{
  g_app.editingPlugin = false;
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
  std::vector<apo::VstPlugin> plugins = g_app.view->GetProfile().plugins;
  if (edit.index < 0) {
    plugins.push_back(*plugin);
  } else if (edit.index < static_cast<int>(plugins.size())) {
    plugin->enabled = plugins[edit.index].enabled;
    plugins[edit.index] = *plugin;
  }
  g_app.view->SetPlugins(std::move(plugins));
  if (edit.exitCode == apo::kVstEditorNoWindow)
    MessageBoxW(hwnd,
                L"This plugin has no settings window, so it runs with its "
                L"default settings.",
                L"ApoGUI", MB_OK | MB_ICONINFORMATION);
}

void AddPlugin(HWND hwnd)
{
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

void ApplyPluginAction(HWND hwnd, size_t index, PluginAction action)
{
  std::vector<apo::VstPlugin> plugins = g_app.view->GetProfile().plugins;
  if (index >= plugins.size())
    return;
  switch (action) {
  case PluginAction::Settings:
    EditPlugin(hwnd, static_cast<int>(index), plugins[index]);
    return;
  case PluginAction::Toggle:
    plugins[index].enabled = !plugins[index].enabled;
    break;
  case PluginAction::MoveUp:
    if (index > 0)
      std::swap(plugins[index], plugins[index - 1]);
    break;
  case PluginAction::MoveDown:
    if (index + 1 < plugins.size())
      std::swap(plugins[index], plugins[index + 1]);
    break;
  case PluginAction::Remove:
    plugins.erase(plugins.begin() + static_cast<std::ptrdiff_t>(index));
    break;
  }
  g_app.view->SetPlugins(std::move(plugins));
}
