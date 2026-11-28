#include "app/App.h"

void CheckForUpdate(HWND hwnd, bool manual)
{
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

bool HasUpdate()
{
  return g_app.update &&
         apo::IsNewerVersion(g_app.update->version, ToUtf8(APOGUI_VERSION_W));
}

void InstallUpdate(HWND hwnd)
{
  if (!HasUpdate())
    return;
  std::wstring prompt = L"Download and install ApoGUI " +
                        FromUtf8(g_app.update->version) +
                        L"? ApoGUI restarts when it's done.";
  if (MessageBoxW(hwnd, prompt.c_str(), L"ApoGUI",
                  MB_YESNO | MB_ICONQUESTION) != IDYES)
    return;
  if (g_app.downloading)
    return;
  g_app.downloading = true;
  std::thread([hwnd, url = g_app.update->downloadUrl] {
    auto *body =
        new std::optional<std::string>(apo::HttpGet(url, apo::kMaxUpdateBytes));
    if (!PostMessageW(hwnd, kUpdateDownloaded, 0,
                      reinterpret_cast<LPARAM>(body)))
      delete body;
  }).detach();
}

void FinishUpdate(HWND hwnd, const std::optional<std::string> &body)
{
  g_app.downloading = false;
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
  if (g_app.instanceMutex) {
    CloseHandle(g_app.instanceMutex);
    g_app.instanceMutex = nullptr;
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
  g_app.quitting = true;
  PostMessageW(hwnd, WM_CLOSE, 0, 0);
}
