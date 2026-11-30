#include "app/App.h"

namespace
{

  bool SamePlugin(const apo::VstPlugin &a, const apo::VstPlugin &b)
  {
    return a.library == b.library && a.name == b.name && a.chunk == b.chunk &&
           a.params == b.params;
  }

  void EditPlugin(HWND hwnd, std::optional<apo::VstPlugin> original,
                  const apo::VstPlugin &plugin)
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
    HANDLE wait = nullptr;
    if (!DuplicateHandle(GetCurrentProcess(), process.hProcess,
                         GetCurrentProcess(), &wait, 0, FALSE,
                         DUPLICATE_SAME_ACCESS)) {
      TerminateProcess(process.hProcess, 1);
      CloseHandle(process.hProcess);
      std::error_code ec;
      std::filesystem::remove(state, ec);
      ShowError(hwnd, L"Couldn't open the plugin window.");
      return;
    }
    g_app.editingPlugin = true;
    g_app.pluginProcess = process.hProcess;
    g_app.pluginState = state;
    std::thread([hwnd, state, wait, device = g_app.view->GetProfile().device,
                 original = std::move(original)] {
      WaitForSingleObject(wait, INFINITE);
      DWORD code = 1;
      GetExitCodeProcess(wait, &code);
      CloseHandle(wait);
      auto *edit =
          new PluginEdit{device, original, static_cast<int>(code), state};
      if (!PostMessageW(hwnd, kPluginEdited, 0, reinterpret_cast<LPARAM>(edit)))
        delete edit;
    }).detach();
  }

}

void ClosePluginEditor()
{
  if (!g_app.pluginProcess)
    return;
  TerminateProcess(g_app.pluginProcess, 1);
  WaitForSingleObject(g_app.pluginProcess, 2000);
  CloseHandle(g_app.pluginProcess);
  g_app.pluginProcess = nullptr;
  std::error_code ec;
  std::filesystem::remove(g_app.pluginState, ec);
  g_app.pluginState.clear();
  g_app.editingPlugin = false;
}

void FinishPluginEdit(HWND hwnd, const PluginEdit &edit)
{
  g_app.editingPlugin = false;
  if (g_app.pluginProcess) {
    CloseHandle(g_app.pluginProcess);
    g_app.pluginProcess = nullptr;
  }
  g_app.pluginState.clear();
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
  if (g_app.view->GetProfile().device != edit.device)
    return;
  std::vector<apo::VstPlugin> plugins = g_app.view->GetProfile().plugins;
  if (!edit.original) {
    plugins.push_back(*plugin);
  } else {
    auto found = std::ranges::find_if(plugins, [&](const apo::VstPlugin &p) {
      return SamePlugin(p, *edit.original);
    });
    if (found == plugins.end())
      return;
    plugin->enabled = found->enabled;
    *found = *plugin;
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
  EditPlugin(hwnd, std::nullopt, plugin);
}

void ApplyPluginAction(HWND hwnd, size_t index, PluginAction action)
{
  std::vector<apo::VstPlugin> plugins = g_app.view->GetProfile().plugins;
  if (index >= plugins.size() || g_app.editingPlugin)
    return;
  switch (action) {
  case PluginAction::Settings:
    EditPlugin(hwnd, plugins[index], plugins[index]);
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
