#pragma once

#include <string>
#include <string_view>

namespace apo
{

  std::wstring FromUtf8(std::string_view text);
  std::string ToUtf8(std::wstring_view text);
  std::wstring FromAnsi(std::string_view text);

}
