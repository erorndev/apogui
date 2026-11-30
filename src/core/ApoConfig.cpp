#include "core/ApoConfig.h"

#include "core/StringUtil.h"

#include <algorithm>
#include <cctype>
#include <format>
#include <optional>

namespace apo
{
  namespace
  {

    std::optional<Preamp> ParsePreamp(std::string_view line)
    {
      auto value = ValueAfter(line, "Preamp:");
      if (!value)
        return std::nullopt;
      auto tokens = SplitWhitespace(*value);
      if (tokens.size() != 2 || !IEquals(tokens[1], "dB"))
        return std::nullopt;
      auto gain = ParseNumber<double>(tokens[0]);
      if (!gain)
        return std::nullopt;
      return Preamp{*gain};
    }

    std::optional<bool> ParseState(std::string_view token)
    {
      if (IEquals(token, "ON"))
        return true;
      if (IEquals(token, "OFF"))
        return false;
      return std::nullopt;
    }

    std::optional<Band> ParseFilter(std::string_view line)
    {
      constexpr std::string_view kKey = "Filter";
      size_t colon = line.find(':');
      if (!StartsWithI(line, kKey) || colon == std::string_view::npos)
        return std::nullopt;
      std::string_view label =
          Trim(line.substr(kKey.size(), colon - kKey.size()));
      if (!std::ranges::all_of(label, [](char c) {
            return std::isdigit(static_cast<unsigned char>(c)) != 0;
          }))
        return std::nullopt;

      auto tokens = SplitWhitespace(line.substr(colon + 1));
      if (tokens.size() < 2)
        return std::nullopt;
      auto enabled = ParseState(tokens[0]);
      auto type = TypeFromCode(tokens[1]);
      if (!enabled || !type)
        return std::nullopt;

      Band band;
      band.enabled = *enabled;
      band.type = *type;
      bool hasFc = false, hasGain = false, hasQ = false;
      size_t i = 2;
      auto read = [&](std::string_view key, std::string_view unit,
                      double &target, bool &seen) {
        size_t width = unit.empty() ? 2 : 3;
        if (!IEquals(tokens[i], key) || i + width > tokens.size() ||
            (!unit.empty() && !IEquals(tokens[i + 2], unit)))
          return false;
        auto value = ParseNumber<double>(tokens[i + 1]);
        if (!value)
          return false;
        target = *value;
        seen = true;
        i += width;
        return true;
      };
      while (i < tokens.size()) {
        if (!read("Fc", "Hz", band.frequencyHz, hasFc) &&
            !read("Gain", "dB", band.gainDb, hasGain) &&
            !read("Q", "", band.q, hasQ))
          return std::nullopt;
      }
      if (!hasFc || !hasQ || hasGain != HasGain(band.type) ||
          !SanitizeBand(band))
        return std::nullopt;
      return band;
    }

  }

  ApoConfig ParseConfig(std::string_view text)
  {
    ApoConfig config;
    for (std::string_view line : SplitLines(text)) {
      std::string_view trimmed = Trim(line);
      if (auto preamp = ParsePreamp(trimmed))
        config.entries.emplace_back(*preamp);
      else if (auto band = ParseFilter(trimmed))
        config.entries.emplace_back(*band);
      else
        config.entries.emplace_back(std::string(line));
    }
    return config;
  }
  std::string SerializeConfig(const ApoConfig &config)
  {
    std::string out;
    int filterNumber = 0;
    for (const ConfigEntry &entry : config.entries) {
      if (const auto *preamp = std::get_if<Preamp>(&entry)) {
        out += std::format("Preamp: {} dB", preamp->gainDb);
      } else if (const auto *band = std::get_if<Band>(&entry)) {
        ++filterNumber;
        out += std::format("Filter {}: {} {} Fc {} Hz", filterNumber,
                           band->enabled ? "ON" : "OFF", TypeCode(band->type),
                           band->frequencyHz);
        if (HasGain(band->type))
          out += std::format(" Gain {} dB", band->gainDb);
        out += std::format(" Q {}", band->q);
      } else {
        for (char c : std::get<std::string>(entry))
          out += c == '\r' || c == '\n' ? ' ' : c;
      }
      out += "\r\n";
    }
    return out;
  }

}
