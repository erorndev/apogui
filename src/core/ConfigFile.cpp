#include "core/ConfigFile.h"

#include "core/TextFile.h"

namespace apo
{

  std::optional<ApoConfig> LoadConfig(const std::filesystem::path &path)
  {
    auto text = ReadTextFile(path);
    if (!text)
      return std::nullopt;
    return ParseConfig(*text);
  }

  bool SaveConfig(const std::filesystem::path &path, const ApoConfig &config)
  {
    return WriteTextFileAtomic(path, SerializeConfig(config));
  }

}
