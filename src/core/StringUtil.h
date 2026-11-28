#pragma once

#include <charconv>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <vector>

namespace apo
{

  std::string_view Trim(std::string_view text);
  std::string_view TrimEnd(std::string_view text);
  bool IEquals(std::string_view a, std::string_view b);
  bool StartsWithI(std::string_view text, std::string_view prefix);
  std::optional<std::string_view> ValueAfter(std::string_view line,
                                             std::string_view key);
  std::string ToLower(std::string_view text);
  std::vector<std::string_view> SplitLines(std::string_view text);
  std::vector<std::string_view> SplitWhitespace(std::string_view text);

  template <typename T> std::optional<T> ParseNumber(std::string_view text)
  {
    T value{};
    const char *end = text.data() + text.size();
    auto [ptr, ec] = std::from_chars(text.data(), end, value);
    if (ec != std::errc{} || ptr != end)
      return std::nullopt;
    if constexpr (std::is_floating_point_v<T>) {
      if (!std::isfinite(value))
        return std::nullopt;
    }
    return value;
  }

}
