#pragma once

#include "core/ApoConfig.h"
#include "core/Band.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace apo {

struct Profile {
  std::string device;
  std::string channel;
  std::string preset;
  double preampDb = 0.0;
  bool preventClipping = false;
  bool enabled = true;
  std::vector<Band> bands;

  bool operator==(const Profile &) const = default;
};

std::optional<Profile> ParseProfile(std::string_view yaml);
std::string SerializeProfile(const Profile &profile);
ApoConfig ToApoConfig(const Profile &profile);
double ClipSafePreampDb(const Profile &profile);
Profile EqualizerOnly(Profile profile);

std::optional<Profile> LoadProfile(const std::filesystem::path &path);
bool SaveProfile(const std::filesystem::path &path, const Profile &profile);

}
