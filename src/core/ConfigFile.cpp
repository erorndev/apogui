#include "core/ConfigFile.h"

#include <fstream>
#include <iterator>
#include <system_error>

namespace apo {

std::optional<ApoConfig> LoadConfig(const std::filesystem::path &path) {
  std::ifstream in(path, std::ios::binary);
  if (!in)
    return std::nullopt;
  std::string text((std::istreambuf_iterator<char>(in)),
                   std::istreambuf_iterator<char>());
  return ParseConfig(text);
}

bool SaveConfig(const std::filesystem::path &path, const ApoConfig &config) {
  std::filesystem::path temp = path;
  temp += ".tmp";

  {
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out)
      return false;
    out << SerializeConfig(config);
    if (!out)
      return false;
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
