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


bool ReadBands(ryml::ConstNodeRef node, std::vector<Band> &out) {
  if (!node.readable())
    return true;
  if (!node.is_seq())
    return false;
  for (ryml::ConstNodeRef child : node.children()) {
    auto band = ReadBand(child);
    if (!band)
      return false;
    out.push_back(*band);
  }
  return true;
}

std::optional<std::string> ReadString(ryml::ConstNodeRef node) {
  if (!node.readable() || !node.has_val())
    return std::nullopt;
  return std::string(View(node.val()));
}

void WriteBands(ryml::Tree &tree, ryml::NodeRef bands,
                const std::vector<Band> &list) {
  bands.set_seq();
  for (const Band &band : list) {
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
}

double PeakDb(const std::vector<const std::vector<Band> *> &lists) {
  ApoConfig config;
  for (const auto *list : lists) {
    for (const Band &band : *list)
      config.entries.emplace_back(band);
  }
  double peak = 0.0;
  for (int i = 0; i <= kClipSamples; ++i) {
    double hz = 20.0 * std::pow(1000.0, static_cast<double>(i) / kClipSamples);
    peak = std::max(peak, ResponseDb(config, hz, kClipSampleRate));
  }
  return peak;
}

}

ChannelEq *FindChannel(Profile &profile, const std::string &channel) {
  auto it = std::ranges::find(profile.channels, channel, &ChannelEq::channel);
  return it == profile.channels.end() ? nullptr : &*it;
}

const ChannelEq *FindChannel(const Profile &profile,
                             const std::string &channel) {
  auto it = std::ranges::find(profile.channels, channel, &ChannelEq::channel);
  return it == profile.channels.end() ? nullptr : &*it;
}

std::optional<Profile> ParseProfile(std::string_view yaml) {
  try {
    ryml::Tree tree =
        ryml::parse_in_arena(ryml::csubstr(yaml.data(), yaml.size()));
    ryml::ConstNodeRef root = tree.crootref();
    if (!root.is_map())
      return std::nullopt;

    Profile profile;
    std::string legacyChannel;
    for (auto [key, target] : {std::pair{"device", &profile.device},
                               std::pair{"channel", &legacyChannel},
                               std::pair{"preset", &profile.preset}}) {
      ryml::ConstNodeRef node = root.find_child(ryml::to_csubstr(key));
      if (!node.readable())
        continue;
      auto value = ReadString(node);
      if (!value)
        return std::nullopt;
      *target = *value;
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

    ryml::ConstNodeRef crossfeed = root.find_child("crossfeed");
    if (crossfeed.readable()) {
      auto value = ReadDouble(crossfeed);
      if (!value || *value < 0.0 || *value > std::size(kCrossfeedLevels))
        return std::nullopt;
      profile.crossfeed = static_cast<int>(*value);
    }

    ryml::ConstNodeRef preamp = root.find_child("preamp");
    if (preamp.readable()) {
      auto value = ReadDouble(preamp);
      if (!value)
        return std::nullopt;
      profile.preampDb = *value;
    }

    if (!ReadBands(root.find_child("bands"), profile.bands))
      return std::nullopt;

    ryml::ConstNodeRef channels = root.find_child("channels");
    if (channels.readable()) {
      if (!channels.is_seq())
        return std::nullopt;
      for (ryml::ConstNodeRef child : channels.children()) {
        if (!child.is_map())
          return std::nullopt;
        auto code = ReadString(child.find_child("channel"));
        if (!code || code->empty())
          return std::nullopt;
        ChannelEq eq{*code, {}};
        if (!ReadBands(child.find_child("bands"), eq.bands))
          return std::nullopt;
        ryml::ConstNodeRef delay = child.find_child("delay_ms");
        if (delay.readable()) {
          auto value = ReadDouble(delay);
          if (!value || *value < 0.0)
            return std::nullopt;
          eq.delayMs = *value;
        }
        for (auto [key, target] : {std::pair{"mute", &eq.mute},
                                   std::pair{"invert", &eq.invert}}) {
          ryml::ConstNodeRef node = child.find_child(ryml::to_csubstr(key));
          if (!node.readable())
            continue;
          auto value = ReadBool(node);
          if (!value)
            return std::nullopt;
          *target = *value;
        }
        profile.channels.push_back(std::move(eq));
      }
    }

    ryml::ConstNodeRef plugins = root.find_child("plugins");
    if (plugins.readable()) {
      if (!plugins.is_seq())
        return std::nullopt;
      for (ryml::ConstNodeRef child : plugins.children()) {
        if (!child.is_map())
          return std::nullopt;
        VstPlugin plugin;
        auto library = ReadString(child.find_child("library"));
        if (!library || library->empty())
          return std::nullopt;
        plugin.library = *library;
        if (auto name = ReadString(child.find_child("name")))
          plugin.name = *name;
        if (auto chunk = ReadString(child.find_child("chunk")))
          plugin.chunk = *chunk;
        ryml::ConstNodeRef enabled = child.find_child("enabled");
        if (enabled.readable()) {
          auto value = ReadBool(enabled);
          if (!value)
            return std::nullopt;
          plugin.enabled = *value;
        }
        ryml::ConstNodeRef params = child.find_child("params");
        if (params.readable()) {
          if (!params.is_seq())
            return std::nullopt;
          for (ryml::ConstNodeRef param : params.children()) {
            auto name = ReadString(param.find_child("name"));
            auto value = ReadDouble(param.find_child("value"));
            if (!name || !value)
              return std::nullopt;
            plugin.params.emplace_back(*name, *value);
          }
        }
        profile.plugins.push_back(std::move(plugin));
      }
    }

    if (!legacyChannel.empty() && !profile.bands.empty()) {
      profile.channels.insert(profile.channels.begin(),
                              ChannelEq{legacyChannel, profile.bands});
      profile.bands.clear();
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
  if (!profile.preset.empty())
    root["preset"].set_val(Arena(tree, profile.preset));
  if (profile.preventClipping)
    root["prevent_clipping"].set_val("true");
  if (!profile.enabled)
    root["enabled"].set_val("false");
  if (profile.crossfeed > 0)
    root["crossfeed"].set_val(Arena(tree, std::format("{}", profile.crossfeed)));
  root["preamp"].set_val(Arena(tree, std::format("{}", profile.preampDb)));
  WriteBands(tree, root["bands"], profile.bands);

  bool any = std::ranges::any_of(profile.channels, [](const ChannelEq &eq) {
    return !eq.Empty();
  });
  if (any) {
    ryml::NodeRef channels = root["channels"];
    channels.set_seq();
    for (const ChannelEq &eq : profile.channels) {
      if (eq.Empty())
        continue;
      ryml::NodeRef node = channels.append_child();
      node.set_map();
      node["channel"].set_val(Arena(tree, eq.channel));
      if (eq.delayMs > 0.0)
        node["delay_ms"].set_val(Arena(tree, std::format("{}", eq.delayMs)));
      if (eq.mute)
        node["mute"].set_val("true");
      if (eq.invert)
        node["invert"].set_val("true");
      WriteBands(tree, node["bands"], eq.bands);
    }
  }
  if (!profile.plugins.empty()) {
    ryml::NodeRef plugins = root["plugins"];
    plugins.set_seq();
    for (const VstPlugin &plugin : profile.plugins) {
      ryml::NodeRef node = plugins.append_child();
      node.set_map();
      node["library"].set_val(Arena(tree, plugin.library));
      if (!plugin.name.empty())
        node["name"].set_val(Arena(tree, plugin.name));
      if (!plugin.enabled)
        node["enabled"].set_val("false");
      if (!plugin.chunk.empty())
        node["chunk"].set_val(Arena(tree, plugin.chunk));
      if (!plugin.params.empty()) {
        ryml::NodeRef params = node["params"];
        params.set_seq();
        for (const auto &[name, value] : plugin.params) {
          ryml::NodeRef param = params.append_child();
          param.set_map();
          param["name"].set_val(Arena(tree, name));
          param["value"].set_val(Arena(tree, std::format("{}", value)));
        }
      }
    }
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
  config.entries.emplace_back(Preamp{profile.preampDb});
  for (const Band &band : profile.bands)
    config.entries.emplace_back(band);

  bool sections = false;
  for (const ChannelEq &eq : profile.channels) {
    if (eq.bands.empty() && eq.delayMs <= 0.0)
      continue;
    sections = true;
    config.entries.emplace_back("Channel: " + eq.channel);
    for (const Band &band : eq.bands)
      config.entries.emplace_back(band);
    if (eq.delayMs > 0.0)
      config.entries.emplace_back(std::format("Delay: {} ms", eq.delayMs));
  }
  if (sections)
    config.entries.emplace_back(std::string("Channel: all"));
  for (const ChannelEq &eq : profile.channels) {
    if (!eq.mute && !eq.invert)
      continue;
    std::string_view codes = eq.channel;
    while (!codes.empty()) {
      size_t space = codes.find(' ');
      std::string code(codes.substr(0, space));
      codes = space == std::string_view::npos ? "" : codes.substr(space + 1);
      if (code.empty())
        continue;
      config.entries.emplace_back(
          "Copy: " + code + "=" + (eq.mute ? std::string("0") : "-1*" + code));
    }
  }
  for (const VstPlugin &plugin : profile.plugins) {
    if (plugin.enabled)
      config.entries.emplace_back(VstPluginLine(plugin));
  }
  if (const CrossfeedLevel *level = FindCrossfeed(profile.crossfeed)) {
    double cross = std::pow(10.0, -level->feedDb / 20.0);
    double direct = 1.0 / (1.0 + cross);
    cross *= direct;
    config.entries.emplace_back(std::string("Channel: all"));
    config.entries.emplace_back(std::string("Copy: XFL=L XFR=R"));
    config.entries.emplace_back(std::string("Channel: XFL XFR"));
    config.entries.emplace_back(
        Band{Band::Type::LowPass, level->cutoffHz, 0.0, 0.5, true});
    config.entries.emplace_back(
        std::format("Delay: {} ms", level->delayMs));
    config.entries.emplace_back(std::string("Channel: all"));
    config.entries.emplace_back(
        std::format("Copy: L={:.4f}*L+{:.4f}*XFR R={:.4f}*R+{:.4f}*XFL", direct,
                    cross, direct, cross));
  }
  return config;
}

const CrossfeedLevel *FindCrossfeed(int level) {
  if (level < 1 || level > static_cast<int>(std::size(kCrossfeedLevels)))
    return nullptr;
  return &kCrossfeedLevels[level - 1];
}

ApoConfig ResponseConfig(const Profile &profile, const std::string &channel) {
  ApoConfig config;
  config.entries.emplace_back(Preamp{profile.preampDb});
  for (const Band &band : profile.bands)
    config.entries.emplace_back(band);
  if (const ChannelEq *eq = FindChannel(profile, channel)) {
    for (const Band &band : eq->bands)
      config.entries.emplace_back(band);
  }
  return config;
}

double ClipSafePreampDb(const Profile &profile) {
  double peak = PeakDb({&profile.bands});
  for (const ChannelEq &eq : profile.channels)
    peak = std::max(peak, PeakDb({&profile.bands, &eq.bands}));
  return peak <= 0.0 ? 0.0 : -std::ceil(peak * 10.0 - 1e-9) / 10.0;
}

Profile EqualizerOnly(Profile profile) {
  profile.device.clear();
  profile.preset.clear();
  profile.enabled = true;
  profile.crossfeed = 0;
  profile.plugins.clear();
  std::erase_if(profile.channels,
                [](const ChannelEq &eq) { return eq.Empty(); });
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
