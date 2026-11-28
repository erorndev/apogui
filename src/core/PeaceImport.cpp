#include "core/PeaceImport.h"

#include "core/TextFile.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <format>
#include <map>
#include <optional>
#include <string>

namespace apo {
namespace {

using Section = std::map<std::string, std::string>;
using Ini = std::map<std::string, Section>;

std::string_view Trim(std::string_view s) {
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front())))
    s.remove_prefix(1);
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back())))
    s.remove_suffix(1);
  return s;
}

Ini ParseIni(std::string_view text) {
  Ini ini;
  Section *current = nullptr;
  while (!text.empty()) {
    size_t end = text.find('\n');
    std::string_view line = Trim(text.substr(0, end));
    text = end == std::string_view::npos ? "" : text.substr(end + 1);
    if (line.size() >= 2 && line.front() == '[' && line.back() == ']') {
      current = &ini[std::string(line.substr(1, line.size() - 2))];
      continue;
    }
    size_t eq = line.find('=');
    if (current && eq != std::string_view::npos)
      (*current)[std::string(Trim(line.substr(0, eq)))] =
          std::string(Trim(line.substr(eq + 1)));
  }
  return ini;
}

std::optional<double> Number(const Ini &ini, const std::string &section,
                             const std::string &key) {
  auto s = ini.find(section);
  if (s == ini.end())
    return std::nullopt;
  auto k = s->second.find(key);
  if (k == s->second.end())
    return std::nullopt;
  double value = 0.0;
  const std::string &text = k->second;
  auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (ec != std::errc{} || ptr != text.data() + text.size())
    return std::nullopt;
  return value;
}

std::optional<Band::Type> PeaceType(int code) {
  switch (code) {
  case 0:
    return Band::Type::Peaking;
  case 1:
    return Band::Type::LowPass;
  case 2:
    return Band::Type::HighPass;
  case 4:
  case 8:
  case 14:
  case 16:
    return Band::Type::LowShelf;
  case 5:
  case 9:
  case 15:
  case 17:
    return Band::Type::HighShelf;
  default:
    return std::nullopt;
  }
}

constexpr int kMaxPeaceBands = 64;
constexpr int kMaxPeaceSpeakers = 32;
constexpr double kDefaultPeaceQ = 1.0;

}

ImportResult ImportPeace(std::string_view text) {
  Ini ini = ParseIni(text);
  ImportResult result;
  result.profile.preampDb = Number(ini, "General", "PreAmp").value_or(0.0);

  for (int i = 1; i <= kMaxPeaceBands; ++i) {
    std::string n = std::to_string(i);
    auto hz = Number(ini, "Frequencies", "Frequency" + n);
    if (!hz || *hz <= 0.0)
      continue;
    if (Number(ini, "Disabled", "Disabled" + n).value_or(0.0) != 0.0)
      continue;
    int code = static_cast<int>(Number(ini, "Filters", "Filter" + n).value_or(0));
    std::optional<Band::Type> type = PeaceType(code);
    if (!type) {
      result.unsupported.push_back(
          std::format("Filter {} uses a type ApoGUI can't edit yet", i));
      continue;
    }
    Band band;
    band.type = *type;
    band.frequencyHz = *hz;
    band.gainDb = Number(ini, "Gains", "Gain" + n).value_or(0.0);
    band.q = Number(ini, "Qualities", "Quality" + n).value_or(kDefaultPeaceQ);
    result.profile.bands.push_back(band);
  }

  for (int speaker = 1; speaker <= kMaxPeaceSpeakers; ++speaker) {
    auto section = ini.find("Gains" + std::to_string(speaker));
    if (section == ini.end())
      continue;
    bool used = std::ranges::any_of(section->second, [](const auto &entry) {
      return entry.second != "0";
    });
    if (used) {
      result.unsupported.push_back(
          std::format("Speaker {} has its own gains", speaker));
    }
  }
  return result;
}

ImportResult ImportFile(const std::filesystem::path &path) {
  std::string ext = path.extension().string();
  std::ranges::transform(ext, ext.begin(), [](char c) {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  });
  if (ext == ".peace") {
    auto text = ReadTextFile(path);
    return text ? ImportPeace(*text) : ImportResult{};
  }
  return ImportProfile(LoadResolved(path));
}

}
