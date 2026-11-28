#pragma once

#include "core/ApoConfig.h"
#include "core/Band.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace apo {

struct ChannelEq {
  std::string channel;
  std::vector<Band> bands;
  double delayMs = 0.0;
  bool mute = false;
  bool invert = false;

  bool Empty() const {
    return bands.empty() && delayMs == 0.0 && !mute && !invert;
  }
  bool operator==(const ChannelEq &) const = default;
};

struct Profile {
  std::string device;
  std::string preset;
  double preampDb = 0.0;
  bool preventClipping = false;
  bool enabled = true;
  std::vector<Band> bands;
  std::vector<ChannelEq> channels;

  bool operator==(const Profile &) const = default;
};

ChannelEq *FindChannel(Profile &profile, const std::string &channel);
const ChannelEq *FindChannel(const Profile &profile,
                             const std::string &channel);
ApoConfig ResponseConfig(const Profile &profile, const std::string &channel);

std::optional<Profile> ParseProfile(std::string_view yaml);
std::string SerializeProfile(const Profile &profile);
ApoConfig ToApoConfig(const Profile &profile);
double ClipSafePreampDb(const Profile &profile);
Profile EqualizerOnly(Profile profile);

std::optional<Profile> LoadProfile(const std::filesystem::path &path);
bool SaveProfile(const std::filesystem::path &path, const Profile &profile);

}
