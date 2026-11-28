#include "core/TextFile.h"

#include <fstream>
#include <iterator>
#include <system_error>

namespace apo
{

  std::optional<std::string> ReadTextFile(const std::filesystem::path &path)
  {
    std::ifstream in(path, std::ios::binary);
    if (!in)
      return std::nullopt;
    return std::string((std::istreambuf_iterator<char>(in)),
                       std::istreambuf_iterator<char>());
  }

  bool WriteTextFileAtomic(const std::filesystem::path &path,
                           std::string_view text)
  {
    std::filesystem::path temp = path;
    temp += ".tmp";

    {
      std::ofstream out(temp, std::ios::binary | std::ios::trunc);
      if (!out)
        return false;
      out.write(text.data(), static_cast<std::streamsize>(text.size()));
      out.close();
      if (!out) {
        std::error_code ec;
        std::filesystem::remove(temp, ec);
        return false;
      }
    }

    std::error_code ec;
    std::filesystem::rename(temp, path, ec);
    if (ec) {
      std::filesystem::remove(temp, ec);
      return false;
    }
    return true;
  }

}
