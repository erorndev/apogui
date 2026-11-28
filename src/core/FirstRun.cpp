#include "core/FirstRun.h"

#include "core/ConfigFile.h"
#include "core/TextFile.h"

#include <cctype>
#include <charconv>
#include <format>

namespace apo {
namespace {

constexpr int kMaxIncludeDepth = 8;

std::string_view Trim(std::string_view s) {
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front())))
    s.remove_prefix(1);
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back())))
    s.remove_suffix(1);
  return s;
}

std::optional<std::string_view> ValueOf(std::string_view line,
                                        std::string_view key) {
  if (line.size() < key.size())
    return std::nullopt;
  for (size_t i = 0; i < key.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(line[i])) !=
        std::tolower(static_cast<unsigned char>(key[i])))
      return std::nullopt;
  }
  return Trim(line.substr(key.size()));
}

bool IsAll(std::string_view s) {
  return s.size() == 3 && std::tolower(static_cast<unsigned char>(s[0])) == 'a' &&
         std::tolower(static_cast<unsigned char>(s[1])) == 'l' &&
         std::tolower(static_cast<unsigned char>(s[2])) == 'l';
}

void Resolve(const std::filesystem::path &file, int depth, ApoConfig &out) {
  auto config = LoadConfig(file);
  if (!config)
    return;

  for (ConfigEntry &entry : config->entries) {
    if (const auto *raw = std::get_if<std::string>(&entry)) {
      auto include = ValueOf(Trim(*raw), "Include:");
      if (include && depth < kMaxIncludeDepth) {
        std::filesystem::path target = file.parent_path() / *include;
        if (std::filesystem::exists(target)) {
          Resolve(target, depth + 1, out);
          continue;
        }
      }
    }
    out.entries.push_back(std::move(entry));
  }
}

}

ApoConfig LoadResolved(const std::filesystem::path &file) {
  ApoConfig out;
  Resolve(file, 0, out);
  return out;
}

ImportResult ImportProfile(const ApoConfig &resolved) {
  ImportResult result;
  std::string current;
  auto section = [&](const std::string &code) -> ChannelEq & {
    if (ChannelEq *eq = FindChannel(result.profile, code))
      return *eq;
    result.profile.channels.push_back(ChannelEq{code, {}});
    return result.profile.channels.back();
  };
  for (const ConfigEntry &entry : resolved.entries) {
    if (const auto *preamp = std::get_if<Preamp>(&entry)) {
      if (current.empty())
        result.profile.preampDb += preamp->gainDb;
      else
        result.unsupported.push_back(
            std::format("Preamp: {} dB (per channel)", preamp->gainDb));
    } else if (const auto *band = std::get_if<Band>(&entry)) {
      (current.empty() ? result.profile.bands : section(current).bands)
          .push_back(*band);
    } else {
      const std::string &raw = std::get<std::string>(entry);
      std::string_view line = Trim(raw);
      if (line.empty() || line.front() == '#')
        continue;
      if (auto device = ValueOf(line, "Device:")) {
        result.profile.device = std::string(*device);
        continue;
      }
      if (auto channel = ValueOf(line, "Channel:")) {
        current = IsAll(*channel) ? std::string() : std::string(*channel);
        if (!current.empty())
          section(current);
        continue;
      }
      if (auto delay = ValueOf(line, "Delay:"); delay && !current.empty()) {
        std::string_view value = *delay;
        if (auto ms = value.find("ms"); ms != std::string_view::npos)
          value = Trim(value.substr(0, ms));
        double parsed = 0.0;
        auto [end, ec] =
            std::from_chars(value.data(), value.data() + value.size(), parsed);
        if (ec == std::errc{} && end == value.data() + value.size() &&
            parsed >= 0.0) {
          section(current).delayMs += parsed;
          continue;
        }
      }
      if (auto copy = ValueOf(line, "Copy:")) {
        std::string_view rule = *copy;
        size_t eq = rule.find('=');
        if (eq != std::string_view::npos && rule.find(' ') == std::string_view::npos) {
          std::string code(rule.substr(0, eq));
          std::string_view source = rule.substr(eq + 1);
          if (source == "0") {
            section(code).mute = true;
            continue;
          }
          if (source == "-1*" + code || source == "-" + code) {
            section(code).invert = true;
            continue;
          }
        }
      }
      result.unsupported.push_back(raw);
    }
  }
  return result;
}

std::optional<std::string> RunFirstTimeSetup(const std::filesystem::path &dir) {
  std::filesystem::path configPath = dir / kConfigFile;
  ImportResult imported = ImportProfile(LoadResolved(configPath));
  if (!imported.unsupported.empty()) {
    std::string message =
        "These lines can't be imported yet, so nothing was changed:\n";
    for (const std::string &line : imported.unsupported)
      message += "\n" + line;
    return message;
  }

  if (!SaveProfile(dir / kProfileFile, imported.profile))
    return "Couldn't write " + (dir / kProfileFile).string();
  if (!SaveConfig(dir / kApoFile, ToApoConfig(imported.profile)))
    return "Couldn't write " + (dir / kApoFile).string();

  return PointConfigToApoGui(dir);
}

bool UsesApoGui(const std::filesystem::path &dir) {
  auto text = ReadTextFile(dir / kConfigFile);
  if (!text)
    return false;
  std::string_view rest = *text;
  while (!rest.empty()) {
    size_t end = rest.find('\n');
    std::string_view line = Trim(rest.substr(0, end));
    rest = end == std::string_view::npos ? "" : rest.substr(end + 1);
    auto include = ValueOf(line, "Include:");
    if (include && ValueOf(*include, kApoFile) &&
        include->size() == std::string_view(kApoFile).size())
      return true;
  }
  return false;
}

std::optional<std::string>
PointConfigToApoGui(const std::filesystem::path &dir) {
  std::filesystem::path configPath = dir / kConfigFile;
  auto original = ReadTextFile(configPath);
  if (original && !std::filesystem::exists(dir / kBackupFile)) {
    if (!WriteTextFileAtomic(dir / kBackupFile, *original))
      return "Couldn't back up " + configPath.string();
  }

  std::string include = std::string("Include: ") + kApoFile + "\r\n";
  if (!WriteTextFileAtomic(configPath, include))
    return "Couldn't update " + configPath.string();
  return std::nullopt;
}

}
