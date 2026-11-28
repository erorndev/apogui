#include "core/Profile.h"

#include "core/TextFile.h"
#include "dsp/Response.h"

#include <ryml.hpp>
#include <ryml_std.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <utility>
#include <exception>
#include <format>

namespace apo {
namespace {

constexpr int kClipSamples = 512;
constexpr double kClipSampleRate = 48000.0;

std::string_view View(ryml::csubstr s) { return {s.str, s.len}; }

ryml::csubstr Arena(ryml::Tree &tree, const std::string &s) {
  return tree.to_arena(ryml::csubstr(s.data(), s.size()));
}

std::optional<double> ReadDouble(ryml::ConstNodeRef node) {
  if (!node.readable() || !node.has_val())
    return std::nullopt;
  std::string_view s = View(node.val());
  double value = 0.0;
  auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), value);
  if (ec != std::errc{} || end != s.data() + s.size())
    return std::nullopt;
  return value;
}

std::optional<bool> ReadBool(ryml::ConstNodeRef node) {
  if (!node.readable() || !node.has_val())
    return std::nullopt;
  std::string_view s = View(node.val());
  if (s == "true")
    return true;
  if (s == "false")
    return false;
  return std::nullopt;
}

std::optional<Band> ReadBand(ryml::ConstNodeRef node) {
  if (!node.is_map())
    return std::nullopt;

  ryml::ConstNodeRef typeNode = node.find_child("type");
  if (!typeNode.readable() || !typeNode.has_val())
    return std::nullopt;

  Band band;
  bool knownType = false;
  for (Band::Type type : kBandTypes) {
    if (View(typeNode.val()) == TypeCode(type)) {
      band.type = type;
      knownType = true;
      break;
    }
  }
  if (!knownType)
    return std::nullopt;

  auto frequency = ReadDouble(node.find_child("frequency"));
  auto q = ReadDouble(node.find_child("q"));
  if (!frequency || !q)
    return std::nullopt;
  band.frequencyHz = *frequency;
  band.q = *q;

  if (HasGain(band.type)) {
    auto gain = ReadDouble(node.find_child("gain"));
    if (!gain)
      return std::nullopt;
    band.gainDb = *gain;
  }

  ryml::ConstNodeRef enabledNode = node.find_child("enabled");
  if (enabledNode.readable()) {
    auto enabled = ReadBool(enabledNode);
    if (!enabled)
      return std::nullopt;
    band.enabled = *enabled;
  }
  return band;
}

}

std::optional<Profile> ParseProfile(std::string_view yaml) {
  try {
    ryml::Tree tree =
        ryml::parse_in_arena(ryml::csubstr(yaml.data(), yaml.size()));
    ryml::ConstNodeRef root = tree.crootref();
    if (!root.is_map())
      return std::nullopt;

    Profile profile;
    ryml::ConstNodeRef device = root.find_child("device");
    if (device.readable()) {
      if (!device.has_val())
        return std::nullopt;
      profile.device = std::string(View(device.val()));
    }

    for (auto [key, target] : {std::pair{"channel", &profile.channel},
                               std::pair{"preset", &profile.preset}}) {
      ryml::ConstNodeRef node = root.find_child(ryml::to_csubstr(key));
      if (!node.readable())
        continue;
      if (!node.has_val())
        return std::nullopt;
      *target = std::string(View(node.val()));
    }

    for (auto [key, target] :
         {std::pair{"prevent_clipping", &profile.preventClipping},
          std::pair{"enabled", &profile.enabled}}) {
      ryml::ConstNodeRef node = root.find_child(ryml::to_csubstr(key));
      if (!node.readable())
        continue;
      auto value = ReadBool(node);
      if (!value)
        return std::nullopt;
      *target = *value;
    }

    ryml::ConstNodeRef preamp = root.find_child("preamp");
    if (preamp.readable()) {
      auto value = ReadDouble(preamp);
      if (!value)
        return std::nullopt;
      profile.preampDb = *value;
    }

    ryml::ConstNodeRef bands = root.find_child("bands");
    if (bands.readable()) {
      if (!bands.is_seq())
        return std::nullopt;
      for (ryml::ConstNodeRef child : bands.children()) {
        auto band = ReadBand(child);
        if (!band)
          return std::nullopt;
        profile.bands.push_back(*band);
      }
    }
    return profile;
  } catch (const std::exception &) {
    return std::nullopt;
  }
}

std::string SerializeProfile(const Profile &profile) {
  ryml::Tree tree;
  ryml::NodeRef root = tree.rootref();
  root.set_map();
  if (!profile.device.empty())
    root["device"].set_val(Arena(tree, profile.device));
  if (!profile.channel.empty())
    root["channel"].set_val(Arena(tree, profile.channel));
  if (!profile.preset.empty())
    root["preset"].set_val(Arena(tree, profile.preset));
  if (profile.preventClipping)
    root["prevent_clipping"].set_val("true");
  if (!profile.enabled)
    root["enabled"].set_val("false");
  root["preamp"].set_val(Arena(tree, std::format("{}", profile.preampDb)));

  ryml::NodeRef bands = root["bands"];
  bands.set_seq();
  for (const Band &band : profile.bands) {
    ryml::NodeRef node = bands.append_child();
    node.set_map();
    std::string_view code = TypeCode(band.type);
    node["type"].set_val(ryml::csubstr(code.data(), code.size()));
    node["frequency"].set_val(Arena(tree, std::format("{}", band.frequencyHz)));
    if (HasGain(band.type))
      node["gain"].set_val(Arena(tree, std::format("{}", band.gainDb)));
    node["q"].set_val(Arena(tree, std::format("{}", band.q)));
    node["enabled"].set_val(band.enabled ? "true" : "false");
  }
  return ryml::emitrs_yaml<std::string>(tree);
}

ApoConfig ToApoConfig(const Profile &profile) {
  ApoConfig config;
  if (!profile.enabled) {
    config.entries.emplace_back(std::string("# Equalizer off"));
    return config;
  }
  if (!profile.device.empty())
    config.entries.emplace_back("Device: " + profile.device);
  if (!profile.channel.empty())
    config.entries.emplace_back("Channel: " + profile.channel);
  config.entries.emplace_back(Preamp{profile.preampDb});
  for (const Band &band : profile.bands)
    config.entries.emplace_back(band);
  return config;
}

double ClipSafePreampDb(const Profile &profile) {
  ApoConfig config;
  for (const Band &band : profile.bands)
    config.entries.emplace_back(band);
  double peak = 0.0;
  for (int i = 0; i <= kClipSamples; ++i) {
    double hz = 20.0 * std::pow(1000.0, static_cast<double>(i) / kClipSamples);
    peak = std::max(peak, ResponseDb(config, hz, kClipSampleRate));
  }
  return peak <= 0.0 ? 0.0 : -std::ceil(peak * 10.0 - 1e-9) / 10.0;
}

Profile EqualizerOnly(Profile profile) {
  profile.device.clear();
  profile.channel.clear();
  profile.preset.clear();
  profile.enabled = true;
  return profile;
}

std::optional<Profile> LoadProfile(const std::filesystem::path &path) {
  auto text = ReadTextFile(path);
  if (!text)
    return std::nullopt;
  return ParseProfile(*text);
}

bool SaveProfile(const std::filesystem::path &path, const Profile &profile) {
  return WriteTextFileAtomic(path, SerializeProfile(profile));
}

}
