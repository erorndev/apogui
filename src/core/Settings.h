#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace apo
{

  struct Hotkey {
    uint32_t modifiers = 0;
    uint32_t key = 0;
    std::string preset;

    bool operator==(const Hotkey &) const = default;
  };

  struct Settings {
    std::optional<Hotkey> power;
    std::vector<Hotkey> presets;
    bool showSpectrum = true;
    bool showPhase = false;

    bool operator==(const Settings &) const = default;
  };

  std::optional<Settings> ParseSettings(std::string_view yaml);
  std::string SerializeSettings(const Settings &settings);
  Settings LoadSettings(const std::filesystem::path &path);
  bool SaveSettings(const std::filesystem::path &path,
                    const Settings &settings);

  void SetPresetHotkey(Settings &settings, const std::string &preset,
                       std::optional<Hotkey> hotkey);
  void RenamePresetHotkey(Settings &settings, const std::string &from,
                          const std::string &to);
  const Hotkey *FindPresetHotkey(const Settings &settings,
                                 const std::string &preset);

}
