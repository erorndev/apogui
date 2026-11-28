#include "core/Profile.h"

#include "core/TextFile.h"
#include "core/YamlUtil.h"
#include "dsp/Response.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <format>
#include <utility>

namespace apo
{
  namespace
  {

    constexpr int kClipSamples = 512;
    constexpr double kClipSampleRate = 48000.0;

    std::optional<Band> ReadBand(ryml::ConstNodeRef node)
    {
      if (!node.is_map())
        return std::nullopt;
      auto code = ReadString(node.find_child("type"));
      auto type = code ? TypeFromCode(*code) : std::nullopt;
      auto frequency = ReadNumber<double>(node.find_child("frequency"));
      auto q = ReadNumber<double>(node.find_child("q"));
      if (!type || !frequency || !q)
        return std::nullopt;

      Band band;
      band.type = *type;
      band.frequencyHz = *frequency;
      band.q = *q;
      if (HasGain(band.type)) {
        auto gain = ReadNumber<double>(node.find_child("gain"));
        if (!gain)
          return std::nullopt;
        band.gainDb = *gain;
      }
      if (!ReadField(node, "enabled", band.enabled))
        return std::nullopt;
      return band;
    }

    std::optional<ChannelEq> ReadChannel(ryml::ConstNodeRef node)
    {
      if (!node.is_map())
        return std::nullopt;
      ChannelEq eq;
      if (!ReadField(node, "channel", eq.channel) || eq.channel.empty() ||
          !ReadList(node.find_child("bands"), eq.bands, ReadBand) ||
          !ReadField(node, "delay_ms", eq.delayMs) || eq.delayMs < 0.0 ||
          !ReadField(node, "mute", eq.mute) ||
          !ReadField(node, "invert", eq.invert))
        return std::nullopt;
      return eq;
    }

    std::optional<std::pair<std::string, double>>
    ReadParam(ryml::ConstNodeRef node)
    {
      if (!node.is_map())
        return std::nullopt;
      auto name = ReadString(node.find_child("name"));
      auto value = ReadNumber<double>(node.find_child("value"));
      if (!name || !value)
        return std::nullopt;
      return std::pair{*name, *value};
    }

    std::optional<VstPlugin> ReadPlugin(ryml::ConstNodeRef node)
    {
      if (!node.is_map())
        return std::nullopt;
      VstPlugin plugin;
      plugin.library = ReadString(node.find_child("library")).value_or("");
      plugin.name = ReadString(node.find_child("name")).value_or("");
      plugin.chunk = ReadString(node.find_child("chunk")).value_or("");
      if (plugin.library.empty() ||
          !ReadField(node, "enabled", plugin.enabled) ||
          !ReadList(node.find_child("params"), plugin.params, ReadParam))
        return std::nullopt;
      return plugin;
    }

    std::optional<Profile> ReadProfile(ryml::ConstNodeRef root)
    {
      if (!root.is_map())
        return std::nullopt;
      Profile profile;
      std::string legacyChannel;
      double crossfeed = 0.0;
      if (!ReadField(root, "device", profile.device) ||
          !ReadField(root, "channel", legacyChannel) ||
          !ReadField(root, "preset", profile.preset) ||
          !ReadField(root, "prevent_clipping", profile.preventClipping) ||
          !ReadField(root, "enabled", profile.enabled) ||
          !ReadField(root, "crossfeed", crossfeed) ||
          !ReadField(root, "preamp", profile.preampDb) ||
          !ReadList(root.find_child("bands"), profile.bands, ReadBand) ||
          !ReadList(root.find_child("channels"), profile.channels,
                    ReadChannel) ||
          !ReadList(root.find_child("plugins"), profile.plugins, ReadPlugin))
        return std::nullopt;
      if (crossfeed < 0.0 || crossfeed > std::size(kCrossfeedLevels))
        return std::nullopt;
      profile.crossfeed = static_cast<int>(crossfeed);

      if (!legacyChannel.empty() && !profile.bands.empty()) {
        profile.channels.insert(profile.channels.begin(),
                                ChannelEq{legacyChannel, profile.bands});
        profile.bands.clear();
      }
      return profile;
    }

    void WriteBands(ryml::Tree &tree, ryml::NodeRef node,
                    const std::vector<Band> &bands)
    {
      node.set_seq();
      for (const Band &band : bands) {
        ryml::NodeRef item = node.append_child();
        item.set_map();
        item["type"].set_val(Arena(tree, TypeCode(band.type)));
        WriteNumber(tree, item["frequency"], band.frequencyHz);
        if (HasGain(band.type))
          WriteNumber(tree, item["gain"], band.gainDb);
        WriteNumber(tree, item["q"], band.q);
        WriteBool(item["enabled"], band.enabled);
      }
    }

    void WriteChannel(ryml::Tree &tree, ryml::NodeRef node, const ChannelEq &eq)
    {
      node.set_map();
      node["channel"].set_val(Arena(tree, eq.channel));
      if (eq.delayMs > 0.0)
        WriteNumber(tree, node["delay_ms"], eq.delayMs);
      if (eq.mute)
        WriteBool(node["mute"], true);
      if (eq.invert)
        WriteBool(node["invert"], true);
      WriteBands(tree, node["bands"], eq.bands);
    }

    void WritePlugin(ryml::Tree &tree, ryml::NodeRef node,
                     const VstPlugin &plugin)
    {
      node.set_map();
      node["library"].set_val(Arena(tree, plugin.library));
      if (!plugin.name.empty())
        node["name"].set_val(Arena(tree, plugin.name));
      if (!plugin.enabled)
        WriteBool(node["enabled"], false);
      if (!plugin.chunk.empty())
        node["chunk"].set_val(Arena(tree, plugin.chunk));
      if (plugin.params.empty())
        return;
      ryml::NodeRef params = node["params"];
      params.set_seq();
      for (const auto &[name, value] : plugin.params) {
        ryml::NodeRef param = params.append_child();
        param.set_map();
        param["name"].set_val(Arena(tree, name));
        WriteNumber(tree, param["value"], value);
      }
    }

    void AppendChannelSections(const Profile &profile, ApoConfig &config)
    {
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
    }

    void AppendMuteAndInvert(const Profile &profile, ApoConfig &config)
    {
      for (const ChannelEq &eq : profile.channels) {
        if (!eq.mute && !eq.invert)
          continue;
        for (std::string_view token : SplitWhitespace(eq.channel)) {
          std::string code(token);
          config.entries.emplace_back(
              "Copy: " + code + "=" +
              (eq.mute ? std::string("0") : "-1*" + code));
        }
      }
    }

    void AppendCrossfeed(const CrossfeedLevel &level, ApoConfig &config)
    {
      double cross = std::pow(10.0, -level.feedDb / 20.0);
      double direct = 1.0 / (1.0 + cross);
      cross *= direct;
      config.entries.emplace_back(std::string("Channel: all"));
      config.entries.emplace_back(std::string("Copy: XFL=L XFR=R"));
      config.entries.emplace_back(std::string("Channel: XFL XFR"));
      config.entries.emplace_back(
          Band{Band::Type::LowPass, level.cutoffHz, 0.0, 0.5, true});
      config.entries.emplace_back(std::format("Delay: {} ms", level.delayMs));
      config.entries.emplace_back(std::string("Channel: all"));
      config.entries.emplace_back(
          std::format("Copy: L={:.4f}*L+{:.4f}*XFR R={:.4f}*R+{:.4f}*XFL",
                      direct, cross, direct, cross));
    }

    double PeakDb(const std::vector<const std::vector<Band> *> &lists)
    {
      ApoConfig config;
      for (const auto *list : lists) {
        for (const Band &band : *list)
          config.entries.emplace_back(band);
      }
      double peak = 0.0;
      for (int i = 0; i <= kClipSamples; ++i) {
        double hz =
            20.0 * std::pow(1000.0, static_cast<double>(i) / kClipSamples);
        peak = std::max(peak, ResponseDb(config, hz, kClipSampleRate));
      }
      return peak;
    }

    template <typename Channels>
    auto FindIn(Channels &channels, const std::string &channel)
        -> decltype(&channels.front())
    {
      auto it = std::ranges::find(channels, channel, &ChannelEq::channel);
      return it == channels.end() ? nullptr : &*it;
    }

  }

  ChannelEq *FindChannel(Profile &profile, const std::string &channel)
  {
    return FindIn(profile.channels, channel);
  }

  const ChannelEq *FindChannel(const Profile &profile,
                               const std::string &channel)
  {
    return FindIn(profile.channels, channel);
  }

  std::optional<Profile> ParseProfile(std::string_view yaml)
  {
    try {
      ryml::Tree tree =
          ryml::parse_in_arena(ryml::csubstr(yaml.data(), yaml.size()));
      return ReadProfile(tree.crootref());
    } catch (const std::exception &) {
      return std::nullopt;
    }
  }

  std::string SerializeProfile(const Profile &profile)
  {
    ryml::Tree tree;
    ryml::NodeRef root = tree.rootref();
    root.set_map();
    if (!profile.device.empty())
      root["device"].set_val(Arena(tree, profile.device));
    if (!profile.preset.empty())
      root["preset"].set_val(Arena(tree, profile.preset));
    if (profile.preventClipping)
      WriteBool(root["prevent_clipping"], true);
    if (!profile.enabled)
      WriteBool(root["enabled"], false);
    if (profile.crossfeed > 0)
      WriteNumber(tree, root["crossfeed"], profile.crossfeed);
    WriteNumber(tree, root["preamp"], profile.preampDb);
    WriteBands(tree, root["bands"], profile.bands);

    if (std::ranges::any_of(profile.channels,
                            [](const ChannelEq &eq) { return !eq.Empty(); })) {
      ryml::NodeRef channels = root["channels"];
      channels.set_seq();
      for (const ChannelEq &eq : profile.channels) {
        if (!eq.Empty())
          WriteChannel(tree, channels.append_child(), eq);
      }
    }
    if (!profile.plugins.empty()) {
      ryml::NodeRef plugins = root["plugins"];
      plugins.set_seq();
      for (const VstPlugin &plugin : profile.plugins)
        WritePlugin(tree, plugins.append_child(), plugin);
    }
    return ryml::emitrs_yaml<std::string>(tree);
  }

  ApoConfig ToApoConfig(const Profile &profile)
  {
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
    AppendChannelSections(profile, config);
    AppendMuteAndInvert(profile, config);
    for (const VstPlugin &plugin : profile.plugins) {
      if (plugin.enabled)
        config.entries.emplace_back(VstPluginLine(plugin));
    }
    if (const CrossfeedLevel *level = FindCrossfeed(profile.crossfeed))
      AppendCrossfeed(*level, config);
    return config;
  }

  const CrossfeedLevel *FindCrossfeed(int level)
  {
    if (level < 1 || level > static_cast<int>(std::size(kCrossfeedLevels)))
      return nullptr;
    return &kCrossfeedLevels[level - 1];
  }

  ApoConfig ResponseConfig(const Profile &profile, const std::string &channel)
  {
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

  double ClipSafePreampDb(const Profile &profile)
  {
    double peak = PeakDb({&profile.bands});
    for (const ChannelEq &eq : profile.channels)
      peak = std::max(peak, PeakDb({&profile.bands, &eq.bands}));
    return peak <= 0.0 ? 0.0 : -std::ceil(peak * 10.0 - 1e-9) / 10.0;
  }

  Profile EqualizerOnly(Profile profile)
  {
    profile.device.clear();
    profile.preset.clear();
    profile.enabled = true;
    profile.crossfeed = 0;
    profile.plugins.clear();
    std::erase_if(profile.channels,
                  [](const ChannelEq &eq) { return eq.Empty(); });
    return profile;
  }

  std::optional<Profile> LoadProfile(const std::filesystem::path &path)
  {
    auto text = ReadTextFile(path);
    if (!text)
      return std::nullopt;
    return ParseProfile(*text);
  }

  bool SaveProfile(const std::filesystem::path &path, const Profile &profile)
  {
    return WriteTextFileAtomic(path, SerializeProfile(profile));
  }

}
