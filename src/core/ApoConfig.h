#pragma once

#include "core/Band.h"

#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace apo
{

  struct Preamp {
    double gainDb = 0.0;

    bool operator==(const Preamp &) const = default;
  };

  using ConfigEntry = std::variant<Preamp, Band, std::string>;

  struct ApoConfig {
    std::vector<ConfigEntry> entries;

    bool operator==(const ApoConfig &) const = default;
  };

  ApoConfig ParseConfig(std::string_view text);
  std::string SerializeConfig(const ApoConfig &config);

}
