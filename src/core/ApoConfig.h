#pragma once

#include "core/Band.h"

#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace apo {

struct Preamp {
  double gainDb = 0.0;

  bool operator==(const Preamp &) const = default;
};

// One line of config.txt. Lines we don't model (Device:, Channel:, Include:,
// comments, unsupported filter types) are kept verbatim as std::string so
// saving never drops or reorders them.
using ConfigEntry = std::variant<Preamp, Band, std::string>;

struct ApoConfig {
  std::vector<ConfigEntry> entries;

  bool operator==(const ApoConfig &) const = default;
};

ApoConfig ParseConfig(std::string_view text);
std::string SerializeConfig(const ApoConfig &config);

} // namespace apo
