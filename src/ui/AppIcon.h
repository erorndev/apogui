#pragma once

#include <windows.h>

#include <cstdint>
#include <vector>

namespace apo
{

  std::vector<uint32_t> AppIconPixels(int pixels, uint32_t accent);
  HICON CreateAppIcon(int pixels, uint32_t accent);

}
