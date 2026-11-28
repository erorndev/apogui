#include "core/ApoConfig.h"

#include <cctype>
#include <charconv>
#include <format>
#include <optional>

namespace apo {
namespace {

std::string_view Trim(std::string_view s) {
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front())))
    s.remove_prefix(1);
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back())))
    s.remove_suffix(1);
  return s;
}

bool IEquals(std::string_view a, std::string_view b) {
  if (a.size() != b.size())
    return false;
  for (size_t i = 0; i < a.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(a[i])) !=
        std::tolower(static_cast<unsigned char>(b[i])))
      return false;
  }
  return true;
}

bool StartsWithI(std::string_view s, std::string_view prefix) {
  return s.size() >= prefix.size() && IEquals(s.substr(0, prefix.size()), prefix);
}

std::vector<std::string_view> SplitWhitespace(std::string_view s) {
  std::vector<std::string_view> tokens;
  size_t i = 0;
  while (i < s.size()) {
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i])))
      ++i;
    size_t start = i;
    while (i < s.size() && !std::isspace(static_cast<unsigned char>(s[i])))
      ++i;
    if (i > start)
      tokens.push_back(s.substr(start, i - start));
  }
  return tokens;
}

std::optional<double> ToDouble(std::string_view s) {
  double value = 0.0;
  auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), value);
  if (ec != std::errc{} || end != s.data() + s.size())
    return std::nullopt;
  return value;
}

struct TypeCode {
  Band::Type type;
  std::string_view code;
};

constexpr TypeCode kTypeCodes[] = {
    {Band::Type::Peaking, "PK"},    {Band::Type::LowShelf, "LSC"},
    {Band::Type::HighShelf, "HSC"}, {Band::Type::LowPass, "LPQ"},
    {Band::Type::HighPass, "HPQ"},
};

bool HasGain(Band::Type type) {
  return type != Band::Type::LowPass && type != Band::Type::HighPass;
}

std::string_view CodeFor(Band::Type type) {
  for (const TypeCode &tc : kTypeCodes) {
    if (tc.type == type)
      return tc.code;
  }
  return "PK";
}

// "Preamp: -6.2 dB"
std::optional<Preamp> ParsePreamp(std::string_view line) {
  constexpr std::string_view kKey = "Preamp:";
  if (!StartsWithI(line, kKey))
    return std::nullopt;
  auto tokens = SplitWhitespace(line.substr(kKey.size()));
  if (tokens.size() != 2 || !IEquals(tokens[1], "dB"))
    return std::nullopt;
  auto gain = ToDouble(tokens[0]);
  if (!gain)
    return std::nullopt;
  return Preamp{*gain};
}

// "Filter 1: ON PK Fc 1000 Hz Gain 3 dB Q 1.41" (the number is optional).
std::optional<Band> ParseFilter(std::string_view line) {
  constexpr std::string_view kKey = "Filter";
  if (!StartsWithI(line, kKey))
    return std::nullopt;
  size_t colon = line.find(':');
  if (colon == std::string_view::npos)
    return std::nullopt;
  std::string_view label = Trim(line.substr(kKey.size(), colon - kKey.size()));
  for (char c : label) {
    if (!std::isdigit(static_cast<unsigned char>(c)))
      return std::nullopt;
  }

  auto t = SplitWhitespace(line.substr(colon + 1));
  if (t.size() < 2)
    return std::nullopt;

  Band band;
  if (IEquals(t[0], "ON"))
    band.enabled = true;
  else if (IEquals(t[0], "OFF"))
    band.enabled = false;
  else
    return std::nullopt;

  bool knownType = false;
  for (const TypeCode &tc : kTypeCodes) {
    if (IEquals(t[1], tc.code)) {
      band.type = tc.type;
      knownType = true;
      break;
    }
  }
  if (!knownType)
    return std::nullopt;

  bool hasFc = false, hasGain = false, hasQ = false;
  size_t i = 2;
  while (i < t.size()) {
    if (IEquals(t[i], "Fc") && i + 2 < t.size() && IEquals(t[i + 2], "Hz")) {
      auto v = ToDouble(t[i + 1]);
      if (!v)
        return std::nullopt;
      band.frequencyHz = *v;
      hasFc = true;
      i += 3;
    } else if (IEquals(t[i], "Gain") && i + 2 < t.size() &&
               IEquals(t[i + 2], "dB")) {
      auto v = ToDouble(t[i + 1]);
      if (!v)
        return std::nullopt;
      band.gainDb = *v;
      hasGain = true;
      i += 3;
    } else if (IEquals(t[i], "Q") && i + 1 < t.size()) {
      auto v = ToDouble(t[i + 1]);
      if (!v)
        return std::nullopt;
      band.q = *v;
      hasQ = true;
      i += 2;
    } else {
      return std::nullopt;
    }
  }

  if (!hasFc || !hasQ || hasGain != HasGain(band.type))
    return std::nullopt;
  return band;
}

} // namespace

ApoConfig ParseConfig(std::string_view text) {
  ApoConfig config;
  size_t pos = 0;
  while (pos < text.size()) {
    size_t end = text.find('\n', pos);
    if (end == std::string_view::npos)
      end = text.size();
    std::string_view line = text.substr(pos, end - pos);
    if (!line.empty() && line.back() == '\r')
      line.remove_suffix(1);
    pos = end + 1;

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

std::string SerializeConfig(const ApoConfig &config) {
  std::string out;
  int filterNumber = 0;
  for (const ConfigEntry &entry : config.entries) {
    if (const auto *preamp = std::get_if<Preamp>(&entry)) {
      out += std::format("Preamp: {} dB", preamp->gainDb);
    } else if (const auto *band = std::get_if<Band>(&entry)) {
      ++filterNumber;
      out += std::format("Filter {}: {} {} Fc {} Hz", filterNumber,
                         band->enabled ? "ON" : "OFF", CodeFor(band->type),
                         band->frequencyHz);
      if (HasGain(band->type))
        out += std::format(" Gain {} dB", band->gainDb);
      out += std::format(" Q {}", band->q);
    } else {
      out += std::get<std::string>(entry);
    }
    out += '\n';
  }
  return out;
}

} // namespace apo
