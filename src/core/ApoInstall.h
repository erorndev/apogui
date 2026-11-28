#pragma once

#include <filesystem>
#include <optional>

namespace apo
{

  std::optional<std::filesystem::path> FindConfigDirectory();

}
