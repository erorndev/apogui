#include "core/Settings.h"

#include "core/TextFile.h"

#include <ryml.hpp>
#include <ryml_std.hpp>

#include <algorithm>
#include <charconv>
#include <exception>
#include <system_error>

namespace apo {
namespace {

std::string_view View(ryml::csubstr s) { return {s.str, s.len}; }

std::optional<uint32_t> ReadUint(ryml::ConstNodeRef node) {
  if (!node.readable() || !node.has_val())
    return std::nullopt;
  std::string_view s = View(node.val());
  uint32_t value = 0;
  auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), value);
  if (ec != std::errc{} || end != s.data() + s.size())
    return std::nullopt;
  return value;
}

std::optional<Hotkey> ReadHotkey(ryml::ConstNodeRef node) {
  if (!node.is_map())
    return std::nullopt;
  auto modifiers = ReadUint(node.find_child("modifiers"));
  auto key = ReadUint(node.find_child("key"));
  if (!modifiers || !key)
    return std::nullopt;
  Hotkey hotkey{*modifiers, *key, {}};
  ryml::ConstNodeRef preset = node.find_child("preset");
  if (preset.readable() && preset.has_val())
    hotkey.preset = std::string(View(preset.val()));
  return hotkey;
}

void WriteHotkey(ryml::Tree &tree, ryml::NodeRef node, const Hotkey &hotkey) {
  node.set_map();
  if (!hotkey.preset.empty())
    node["preset"].set_val(tree.to_arena(
        ryml::csubstr(hotkey.preset.data(), hotkey.preset.size())));
  node["modifiers"] << hotkey.modifiers;
  node["key"] << hotkey.key;
}

}

std::optional<Settings> ParseSettings(std::string_view yaml) {
  try {
    ryml::Tree tree =
        ryml::parse_in_arena(ryml::csubstr(yaml.data(), yaml.size()));
    ryml::ConstNodeRef root = tree.crootref();
    Settings settings;
    if (!root.is_map())
      return root.has_val() || root.is_seq() ? std::nullopt
                                             : std::optional(settings);
    ryml::ConstNodeRef power = root.find_child("power_hotkey");
    if (power.readable()) {
      settings.power = ReadHotkey(power);
      if (!settings.power)
        return std::nullopt;
    }
    ryml::ConstNodeRef spectrum = root.find_child("show_spectrum");
    if (spectrum.readable()) {
      if (!spectrum.has_val())
        return std::nullopt;
      std::string_view value = View(spectrum.val());
      if (value != "true" && value != "false")
        return std::nullopt;
      settings.showSpectrum = value == "true";
    }
    ryml::ConstNodeRef phase = root.find_child("show_phase");
    if (phase.readable()) {
      if (!phase.has_val())
        return std::nullopt;
      std::string_view value = View(phase.val());
      if (value != "true" && value != "false")
        return std::nullopt;
      settings.showPhase = value == "true";
    }
    ryml::ConstNodeRef presets = root.find_child("preset_hotkeys");
    if (presets.readable()) {
      if (!presets.is_seq())
        return std::nullopt;
      for (ryml::ConstNodeRef child : presets.children()) {
        auto hotkey = ReadHotkey(child);
        if (!hotkey || hotkey->preset.empty())
          return std::nullopt;
        settings.presets.push_back(*hotkey);
      }
    }
    return settings;
  } catch (const std::exception &) {
    return std::nullopt;
  }
}

std::string SerializeSettings(const Settings &settings) {
  ryml::Tree tree;
  ryml::NodeRef root = tree.rootref();
  root.set_map();
  if (settings.power)
    WriteHotkey(tree, root["power_hotkey"], *settings.power);
  if (!settings.showSpectrum)
    root["show_spectrum"].set_val("false");
  if (settings.showPhase)
    root["show_phase"].set_val("true");
  ryml::NodeRef presets = root["preset_hotkeys"];
  presets.set_seq();
  for (const Hotkey &hotkey : settings.presets)
    WriteHotkey(tree, presets.append_child(), hotkey);
  return ryml::emitrs_yaml<std::string>(tree);
}

Settings LoadSettings(const std::filesystem::path &path) {
  auto text = ReadTextFile(path);
  if (!text)
    return {};
  return ParseSettings(*text).value_or(Settings{});
}

bool SaveSettings(const std::filesystem::path &path, const Settings &settings) {
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  return WriteTextFileAtomic(path, SerializeSettings(settings));
}

void SetPresetHotkey(Settings &settings, const std::string &preset,
                     std::optional<Hotkey> hotkey) {
  std::erase_if(settings.presets,
                [&](const Hotkey &h) { return h.preset == preset; });
  if (!hotkey)
    return;
  hotkey->preset = preset;
  settings.presets.push_back(*hotkey);
}

void RenamePresetHotkey(Settings &settings, const std::string &from,
                        const std::string &to) {
  for (Hotkey &hotkey : settings.presets) {
    if (hotkey.preset == from)
      hotkey.preset = to;
  }
}

const Hotkey *FindPresetHotkey(const Settings &settings,
                               const std::string &preset) {
  auto it = std::ranges::find(settings.presets, preset, &Hotkey::preset);
  return it == settings.presets.end() ? nullptr : &*it;
}

}
