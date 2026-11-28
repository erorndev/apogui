#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace apo
{

  std::optional<std::string> ReadTextFile(const std::filesystem::path &path);
  bool WriteTextFileAtomic(const std::filesystem::path &path,
                           std::string_view text);

}
