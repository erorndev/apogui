#pragma once

#include <optional>
#include <string_view>

namespace apo
{

  std::optional<double> ParseFrequency(std::string_view text);
  std::optional<double> ParseGain(std::string_view text);
  std::optional<double> ParseQ(std::string_view text);
  std::optional<double> ParseDelay(std::string_view text);

}
