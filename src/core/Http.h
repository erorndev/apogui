#pragma once

#include <optional>
#include <string>

namespace apo {

std::optional<std::string> HttpGet(const std::string &url);

}
