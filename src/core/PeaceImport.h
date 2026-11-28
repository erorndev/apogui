#pragma once

#include "core/FirstRun.h"

#include <filesystem>
#include <string_view>

namespace apo
{

  ImportResult ImportPeace(std::string_view ini);
  ImportResult ImportFile(const std::filesystem::path &path);

}
