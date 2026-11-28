#pragma once

#include <optional>
#include <string>

namespace apo
{

  inline constexpr size_t kDefaultMaxHttpBytes = 8 * 1024 * 1024;

  std::optional<std::string> HttpGet(const std::string &url,
                                     size_t maxBytes = kDefaultMaxHttpBytes);

}
