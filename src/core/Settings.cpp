#include "core/Settings.h"

#include "core/TextFile.h"
#include "core/YamlUtil.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <exception>
#include <format>
#include <system_error>

namespace apo
{
  namespace
  {

    std::optional<Hotkey> ReadHotkey(ryml::ConstNodeRef node)
    {
      if (!node.is_map())
        return std::nullopt;
      auto modifiers = ReadNumber<uint32_t>(node.find_child("modifiers"));
      auto key = ReadNumber<uint32_t>(node.find_child("key"));
      if (!modifiers || !key)
        return std::nullopt;
      Hotkey hotkey{*modifiers, *key, {}};
      hotkey.preset = ReadString(node.find_child("preset")).value_or("");
      return hotkey;
    }

    std::optional<Hotkey> ReadPresetHotkey(ryml::ConstNodeRef node)
    {
      auto hotkey = ReadHotkey(node);
      if (!hotkey || hotkey->preset.empty())
        return std::nullopt;
      return hotkey;
    }

    void WriteHotkey(ryml::Tree &tree, ryml::NodeRef node, const Hotkey &hotkey)
    {
      node.set_map();
      if (!hotkey.preset.empty())
        node["preset"].set_val(Arena(tree, hotkey.preset));
      node["modifiers"] << hotkey.modifiers;
      node["key"] << hotkey.key;
    }

    bool ReadColorField(ryml::ConstNodeRef map, std::string_view key,
                        std::optional<uint32_t> &out)
    {
      ryml::ConstNodeRef node = map.find_child(Key(key));
      if (!node.readable())
        return true;
      auto text = ReadString(node);
      if (!text)
        return false;
      auto color = ParseHexColor(*text);
      if (!color)
        return false;
      out = *color;
      return true;
    }

    void WriteColor(ryml::Tree &tree, ryml::NodeRef node, uint32_t rgb)
    {
      node.set_val(Arena(tree, FormatHexColor(rgb)));
      node |= ryml::VAL_DQUO;
    }

    std::optional<Settings> ReadSettings(ryml::ConstNodeRef root)
    {
      Settings settings;
      if (!root.is_map()) {
        if (root.has_val() || root.is_seq())
          return std::nullopt;
        return settings;
      }
      ryml::ConstNodeRef power = root.find_child("power_hotkey");
      if (power.readable()) {
        settings.power = ReadHotkey(power);
        if (!settings.power)
          return std::nullopt;
      }
      if (!ReadField(root, "show_spectrum", settings.showSpectrum) ||
          !ReadField(root, "show_phase", settings.showPhase) ||
          !ReadColorField(root, "accent_color", settings.theme.accentRgb) ||
          !ReadColorField(root, "background_color",
                          settings.theme.backgroundRgb) ||
          !ReadList(root.find_child("preset_hotkeys"), settings.presets,
                    ReadPresetHotkey))
        return std::nullopt;
      return settings;
    }

  }

  std::optional<uint32_t> ParseHexColor(std::string_view text)
  {
    if (!text.empty() && text.front() == '#')
      text.remove_prefix(1);
    if (text.size() != 6 || !std::ranges::all_of(text, [](char c) {
          return std::isxdigit(static_cast<unsigned char>(c)) != 0;
        }))
      return std::nullopt;
    uint32_t value = 0;
    auto [end, ec] = std::from_chars(text.data(), text.data() + 6, value, 16);
    if (ec != std::errc{} || end != text.data() + 6)
      return std::nullopt;
    return value;
  }

  std::string FormatHexColor(uint32_t rgb)
  {
    return std::format("#{:06X}", rgb & 0xFFFFFFu);
  }

  std::optional<Settings> ParseSettings(std::string_view yaml)
  {
    try {
      ryml::Tree tree = ParseYaml(yaml);
      return ReadSettings(tree.crootref());
    } catch (const std::exception &) {
      return std::nullopt;
    }
  }
  std::string SerializeSettings(const Settings &settings)
  {
    ryml::Tree tree;
    ryml::NodeRef root = tree.rootref();
    root.set_map();
    if (settings.power)
      WriteHotkey(tree, root["power_hotkey"], *settings.power);
    if (!settings.showSpectrum)
      WriteBool(root["show_spectrum"], false);
    if (settings.showPhase)
      WriteBool(root["show_phase"], true);
    if (settings.theme.accentRgb)
      WriteColor(tree, root["accent_color"], *settings.theme.accentRgb);
    if (settings.theme.backgroundRgb)
      WriteColor(tree, root["background_color"], *settings.theme.backgroundRgb);
    ryml::NodeRef presets = root["preset_hotkeys"];
    presets.set_seq();
    for (const Hotkey &hotkey : settings.presets)
      WriteHotkey(tree, presets.append_child(), hotkey);
    return ryml::emitrs_yaml<std::string>(tree);
  }

  Settings LoadSettings(const std::filesystem::path &path)
  {
    auto text = ReadTextFile(path);
    if (!text)
      return {};
    return ParseSettings(*text).value_or(Settings{});
  }

  bool SaveSettings(const std::filesystem::path &path, const Settings &settings)
  {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    return WriteTextFileAtomic(path, SerializeSettings(settings));
  }

  void SetPresetHotkey(Settings &settings, const std::string &preset,
                       std::optional<Hotkey> hotkey)
  {
    std::erase_if(settings.presets,
                  [&](const Hotkey &h) { return h.preset == preset; });
    if (!hotkey)
      return;
    hotkey->preset = preset;
    settings.presets.push_back(*hotkey);
  }

  void RenamePresetHotkey(Settings &settings, const std::string &from,
                          const std::string &to)
  {
    for (Hotkey &hotkey : settings.presets) {
      if (hotkey.preset == from)
        hotkey.preset = to;
    }
  }

  const Hotkey *FindPresetHotkey(const Settings &settings,
                                 const std::string &preset)
  {
    auto it = std::ranges::find(settings.presets, preset, &Hotkey::preset);
    return it == settings.presets.end() ? nullptr : &*it;
  }

}
