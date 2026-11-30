#include "core/FirstRun.h"

#include "core/ConfigFile.h"
#include "core/StringUtil.h"
#include "core/TextFile.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <format>

namespace apo
{
  namespace
  {

    constexpr int kMaxIncludeDepth = 8;

    std::string IncludeLine() { return std::string("Include: ") + kApoFile; }

    bool IsApoGuiInclude(std::string_view line)
    {
      auto include = ValueAfter(Trim(line), "Include:");
      return include && IEquals(*include, kApoFile);
    }

    std::string Timestamp()
    {
      std::time_t now = std::chrono::system_clock::to_time_t(
          std::chrono::system_clock::now());
      std::tm local{};
      localtime_s(&local, &now);
      return std::format("{:04}{:02}{:02}-{:02}{:02}{:02}",
                         local.tm_year + 1900, local.tm_mon + 1, local.tm_mday,
                         local.tm_hour, local.tm_min, local.tm_sec);
    }

    std::optional<std::string> BackUpConfig(const std::filesystem::path &dir,
                                            const std::string &original)
    {
      std::filesystem::path backup = dir / kBackupFile;
      auto existing = ReadTextFile(backup);
      if (existing && *existing == original)
        return std::nullopt;
      if (existing || std::filesystem::exists(backup))
        backup += "-" + Timestamp();
      if (!WriteTextFileAtomic(backup, original))
        return "Couldn't back up " + (dir / kConfigFile).string();
      return std::nullopt;
    }

    std::optional<std::string>
    ReplaceConfigWithInclude(const std::filesystem::path &dir)
    {
      std::filesystem::path configPath = dir / kConfigFile;
      if (auto original = ReadTextFile(configPath)) {
        if (auto error = BackUpConfig(dir, *original))
          return error;
      }
      if (!WriteTextFileAtomic(configPath, IncludeLine() + "\r\n"))
        return "Couldn't update " + configPath.string();
      return std::nullopt;
    }

    void Resolve(const std::filesystem::path &file, int depth, ApoConfig &out)
    {
      auto config = LoadConfig(file);
      if (!config)
        return;

      for (ConfigEntry &entry : config->entries) {
        if (const auto *raw = std::get_if<std::string>(&entry)) {
          auto include = ValueAfter(Trim(*raw), "Include:");
          std::filesystem::path target =
              include ? file.parent_path() / *include : std::filesystem::path();
          if (include && depth < kMaxIncludeDepth &&
              std::filesystem::exists(target)) {
            Resolve(target, depth + 1, out);
            continue;
          }
        }
        out.entries.push_back(std::move(entry));
      }
    }

    std::optional<double> ParseDelayMs(std::string_view value)
    {
      if (size_t ms = value.find("ms"); ms != std::string_view::npos)
        value = Trim(value.substr(0, ms));
      auto parsed = ParseNumber<double>(value);
      if (!parsed || *parsed < 0.0)
        return std::nullopt;
      return parsed;
    }

    class Importer
    {
    public:
      ImportResult Run(const ApoConfig &resolved)
      {
        for (const ConfigEntry &entry : resolved.entries) {
          if (const auto *preamp = std::get_if<Preamp>(&entry)) {
            AddPreamp(*preamp);
            imported_ = true;
          } else if (const auto *band = std::get_if<Band>(&entry)) {
            CurrentBands().push_back(*band);
            imported_ = true;
          } else
            AddLine(std::get<std::string>(entry));
        }
        return std::move(result_);
      }

    private:
      ChannelEq &Section(const std::string &code)
      {
        if (ChannelEq *eq = FindChannel(result_.profile, code))
          return *eq;
        result_.profile.channels.push_back(ChannelEq{code, {}});
        return result_.profile.channels.back();
      }

      std::vector<Band> &CurrentBands()
      {
        return channel_.empty() ? result_.profile.bands
                                : Section(channel_).bands;
      }

      void AddPreamp(const Preamp &preamp)
      {
        if (channel_.empty())
          result_.profile.preampDb += preamp.gainDb;
        else
          result_.unsupported.push_back(
              std::format("Preamp: {} dB (per channel)", preamp.gainDb));
      }

      bool ApplyCopy(std::string_view rule)
      {
        size_t eq = rule.find('=');
        if (eq == std::string_view::npos ||
            rule.find(' ') != std::string_view::npos)
          return false;
        std::string code(rule.substr(0, eq));
        std::string_view source = rule.substr(eq + 1);
        if (source == "0") {
          Section(code).mute = true;
          return true;
        }
        if (source == "-1*" + code || source == "-" + code) {
          Section(code).invert = true;
          return true;
        }
        return false;
      }

      bool ApplyLine(std::string_view line)
      {
        if (auto device = ValueAfter(line, "Device:")) {
          if (deviceSeen_ || imported_)
            return false;
          deviceSeen_ = true;
          result_.profile.device = std::string(*device);
          return true;
        }
        if (auto channel = ValueAfter(line, "Channel:")) {
          channel_ =
              IEquals(*channel, "all") ? std::string() : std::string(*channel);
          if (!channel_.empty())
            Section(channel_);
          return true;
        }
        if (auto delay = ValueAfter(line, "Delay:");
            delay && !channel_.empty()) {
          if (auto ms = ParseDelayMs(*delay)) {
            Section(channel_).delayMs += *ms;
            return true;
          }
        }
        if (auto copy = ValueAfter(line, "Copy:"))
          return ApplyCopy(*copy);
        return false;
      }

      void AddLine(const std::string &raw)
      {
        std::string_view line = Trim(raw);
        if (line.empty() || line.front() == '#' || ApplyLine(line))
          return;
        result_.unsupported.push_back(raw);
      }

      ImportResult result_;
      std::string channel_;
      bool deviceSeen_ = false;
      bool imported_ = false;
    };

  }

  ApoConfig LoadResolved(const std::filesystem::path &file)
  {
    ApoConfig out;
    Resolve(file, 0, out);
    return out;
  }

  ImportResult ImportProfile(const ApoConfig &resolved)
  {
    return Importer().Run(resolved);
  }

  std::optional<std::string> RunFirstTimeSetup(const std::filesystem::path &dir)
  {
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

    return ReplaceConfigWithInclude(dir);
  }

  bool UsesApoGui(const std::filesystem::path &dir)
  {
    auto text = ReadTextFile(dir / kConfigFile);
    if (!text)
      return false;
    return std::ranges::any_of(SplitLines(*text), IsApoGuiInclude);
  }

  std::optional<std::string>
  PointConfigToApoGui(const std::filesystem::path &dir)
  {
    std::filesystem::path configPath = dir / kConfigFile;
    auto original = ReadTextFile(configPath);
    if (!original)
      return ReplaceConfigWithInclude(dir);
    if (std::ranges::any_of(SplitLines(*original), IsApoGuiInclude))
      return std::nullopt;
    if (auto error = BackUpConfig(dir, *original))
      return error;

    std::string updated = *original;
    if (!updated.empty() && updated.back() != '\n')
      updated += "\r\n";
    updated += IncludeLine() + "\r\n";
    if (!WriteTextFileAtomic(configPath, updated))
      return "Couldn't update " + configPath.string();
    return std::nullopt;
  }

}
