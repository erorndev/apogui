#include "app/App.h"

#include <bcrypt.h>

namespace
{

  std::optional<std::string> Sha256Hex(const std::string &data)
  {
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(
            &algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0)))
      return std::nullopt;
    UCHAR digest[32]{};
    BCRYPT_HASH_HANDLE hash = nullptr;
    bool ok =
        BCRYPT_SUCCESS(
            BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0)) &&
        BCRYPT_SUCCESS(BCryptHashData(
            hash, reinterpret_cast<PUCHAR>(const_cast<char *>(data.data())),
            static_cast<ULONG>(data.size()), 0)) &&
        BCRYPT_SUCCESS(BCryptFinishHash(hash, digest, sizeof(digest), 0));
    if (hash)
      BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (!ok)
      return std::nullopt;
    std::string hex;
    for (UCHAR byte : digest)
      hex += std::format("{:02x}", byte);
    return hex;
  }

  std::wstring DownloadUpdate(const std::string &url,
                              const std::string &checksumUrl,
                              const std::filesystem::path &exe)
  {
    if (checksumUrl.empty() ||
        !checksumUrl.starts_with(apo::kReleaseDownloadPrefix))
      return L"This update can't be verified because its checksum is "
             L"missing, so it wasn't installed.";
    auto checksumText = apo::HttpGet(checksumUrl, 1024);
    if (!checksumText)
      return L"Couldn't download the update. Try again later.";
    auto expected = apo::ParseSha256(*checksumText);
    if (!expected)
      return L"This update can't be verified because its checksum is "
             L"unreadable, so it wasn't installed.";
    auto body = apo::HttpGet(url, apo::kMaxUpdateBytes);
    if (!body || body->size() < 100000 || !body->starts_with("MZ"))
      return L"Couldn't download the update. Try again later.";
    auto actual = Sha256Hex(*body);
    if (!actual)
      return L"Couldn't verify the update, so it wasn't installed.";
    if (*actual != *expected)
      return L"The downloaded update doesn't match its checksum, so it "
             L"wasn't installed. Try again later.";
    std::filesystem::path fresh = exe;
    fresh += L".new";
    std::ofstream out(fresh, std::ios::binary | std::ios::trunc);
    out.write(body->data(), static_cast<std::streamsize>(body->size()));
    out.close();
    if (!out) {
      DeleteFileW(fresh.c_str());
      return L"Couldn't save the update next to ApoGUI.exe. Check that the "
             L"folder is writable.";
    }
    return {};
  }

}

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
  std::filesystem::path exe = ExePath();
  std::thread([hwnd, exe, url = g_app.update->downloadUrl,
               checksumUrl = g_app.update->checksumUrl] {
    auto *error = new std::wstring(DownloadUpdate(url, checksumUrl, exe));
    if (!PostMessageW(hwnd, kUpdateDownloaded, 0,
                      reinterpret_cast<LPARAM>(error)))
      delete error;
  }).detach();
}

void FinishUpdate(HWND hwnd, const std::wstring &error)
{
  g_app.downloading = false;
  if (!error.empty()) {
    ShowError(hwnd, error.c_str());
    return;
  }
  std::filesystem::path exe = ExePath();
  std::filesystem::path fresh = exe, retired = exe;
  fresh += L".new";
  retired += L".old";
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
  bool single = g_app.instanceMutex != nullptr;
  if (single) {
    CloseHandle(g_app.instanceMutex);
    g_app.instanceMutex = nullptr;
  }
  std::wstring command = L"\"" + exe.wstring() + L"\"";
  if (!IsWindowVisible(hwnd))
    command += L" --tray";
  STARTUPINFOW startup{sizeof(startup)};
  PROCESS_INFORMATION process{};
  if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, 0,
                      nullptr, nullptr, &startup, &process)) {
    if (single)
      g_app.instanceMutex =
          CreateMutexW(nullptr, TRUE, L"ApoGUI.SingleInstance");
    ShowError(hwnd, L"ApoGUI was updated but couldn't restart. Exit ApoGUI "
                    L"and open it again to finish.");
    return;
  }
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  g_app.quitting = true;
  PostMessageW(hwnd, WM_CLOSE, 0, 0);
}
