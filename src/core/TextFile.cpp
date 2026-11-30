#include "core/TextFile.h"

#include <windows.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <system_error>

namespace apo
{
  namespace
  {

    constexpr std::string_view kUtf8Bom = "\xEF\xBB\xBF";
    constexpr int kMoveAttempts = 5;
    constexpr DWORD kMoveRetryMs = 20;

    std::optional<std::string> ReadRaw(const std::filesystem::path &path)
    {
      std::ifstream in(path, std::ios::binary);
      if (!in)
        return std::nullopt;
      return std::string((std::istreambuf_iterator<char>(in)),
                         std::istreambuf_iterator<char>());
    }

    bool WriteFlushed(const std::filesystem::path &path, std::string_view text)
    {
      HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                                CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
      if (file == INVALID_HANDLE_VALUE)
        return false;
      bool ok = true;
      size_t offset = 0;
      while (ok && offset < text.size()) {
        DWORD chunk = static_cast<DWORD>(
            std::min<size_t>(text.size() - offset, 1u << 30));
        DWORD written = 0;
        ok = WriteFile(file, text.data() + offset, chunk, &written, nullptr) &&
             written == chunk;
        offset += written;
      }
      ok = ok && FlushFileBuffers(file);
      return CloseHandle(file) && ok;
    }

    bool MoveReplacing(const std::filesystem::path &from,
                       const std::filesystem::path &to)
    {
      for (int attempt = 0; attempt < kMoveAttempts; ++attempt) {
        if (MoveFileExW(from.c_str(), to.c_str(),
                        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
          return true;
        DWORD error = GetLastError();
        if (error != ERROR_SHARING_VIOLATION && error != ERROR_ACCESS_DENIED &&
            error != ERROR_LOCK_VIOLATION)
          return false;
        Sleep(kMoveRetryMs);
      }
      return false;
    }

  }

  std::optional<std::string> ReadTextFile(const std::filesystem::path &path)
  {
    auto text = ReadRaw(path);
    if (text && text->starts_with(kUtf8Bom))
      text->erase(0, kUtf8Bom.size());
    return text;
  }

  bool WriteTextFileAtomic(const std::filesystem::path &path,
                           std::string_view text)
  {
    if (auto existing = ReadRaw(path); existing && *existing == text)
      return true;

    std::filesystem::path temp = path;
    temp += ".tmp";

    std::error_code ec;
    if (!WriteFlushed(temp, text) || !MoveReplacing(temp, path)) {
      std::filesystem::remove(temp, ec);
      return false;
    }
    return true;
  }

}
