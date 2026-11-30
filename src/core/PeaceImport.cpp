#include "core/PeaceImport.h"

#include "core/StringUtil.h"
#include "core/TextFile.h"

#include <algorithm>
#include <format>
#include <map>
#include <optional>
#include <string>

namespace apo
{
  namespace
  {

    using Section = std::map<std::string, std::string>;
    using Ini = std::map<std::string, Section>;

    constexpr int kMaxPeaceBands = 64;
    constexpr int kMaxPeaceSpeakers = 32;
    constexpr double kDefaultPeaceQ = 1.0;
    constexpr const char *kSpeakerCodes[] = {"all", "L",  "R",  "C", "SUB",
                                             "RL",  "RR", "SL", "SR"};

    Ini ParseIni(std::string_view text)
    {
      Ini ini;
      Section *current = nullptr;
      for (std::string_view raw : SplitLines(text)) {
        std::string_view line = Trim(raw);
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

    const std::string *Find(const Ini &ini, const std::string &section,
                            const std::string &key)
    {
      auto s = ini.find(section);
      if (s == ini.end())
        return nullptr;
      auto k = s->second.find(key);
      return k == s->second.end() ? nullptr : &k->second;
    }

    std::optional<double> Number(const Ini &ini, const std::string &section,
                                 const std::string &key)
    {
      const std::string *value = Find(ini, section, key);
      return value ? ParseNumber<double>(*value) : std::nullopt;
    }

    std::string SpeakerCode(const Ini &ini, int speaker)
    {
      const std::string *target =
          Find(ini, "Speakers", "SpeakerTargets" + std::to_string(speaker));
      if (target && !target->empty())
        return *target;
      if (speaker < static_cast<int>(std::size(kSpeakerCodes)))
        return kSpeakerCodes[speaker];
      return {};
    }

    std::optional<Band::Type> PeaceType(int code)
    {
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

  }

  ImportResult ImportPeace(std::string_view text)
  {
    Ini ini = ParseIni(text);
    ImportResult result;
    result.profile.preampDb = Number(ini, "General", "PreAmp").value_or(0.0);

    auto readBands = [&](const std::string &suffix, bool skipFlat) {
      std::vector<Band> bands;
      std::string frequencies = "Frequencies" + suffix;
      if (!ini.contains(frequencies))
        frequencies = "Frequencies";
      std::string filters =
          ini.contains("Filters" + suffix) ? "Filters" + suffix : "Filters";
      for (int i = 1; i <= kMaxPeaceBands; ++i) {
        std::string n = std::to_string(i);
        auto hz = Number(ini, frequencies, "Frequency" + n);
        if (!hz || *hz <= 0.0)
          continue;
        if (Number(ini, "Disabled", "Disabled" + n).value_or(0.0) != 0.0)
          continue;
        double gain = Number(ini, "Gains" + suffix, "Gain" + n).value_or(0.0);
        int code =
            static_cast<int>(Number(ini, filters, "Filter" + n).value_or(0));
        std::optional<Band::Type> type = PeaceType(code);
        if (skipFlat && gain == 0.0 && (!type || HasGain(*type)))
          continue;
        if (!type) {
          result.unsupported.push_back(
              std::format("Filter {} uses a type ApoGUI can't edit yet", i));
          continue;
        }
        double q = Number(ini, "Qualities" + suffix, "Quality" + n)
                       .value_or(kDefaultPeaceQ);
        Band band{*type, *hz, gain, q, true};
        if (SanitizeBand(band))
          bands.push_back(band);
      }
      return bands;
    };

    result.profile.bands = readBands("", false);

    for (int speaker = 1; speaker <= kMaxPeaceSpeakers; ++speaker) {
      std::string id = std::to_string(speaker);
      if (!ini.contains("Gains" + id))
        continue;
      std::vector<Band> bands = readBands(id, true);
      if (bands.empty())
        continue;
      std::string code = SpeakerCode(ini, speaker);
      if (code.empty() || code == "all") {
        result.unsupported.push_back(
            std::format("Speaker {} has no channel", speaker));
        continue;
      }
      result.profile.channels.push_back(ChannelEq{code, std::move(bands)});
    }
    return result;
  }

  ImportResult ImportFile(const std::filesystem::path &path)
  {
    if (ToLower(path.extension().string()) == ".peace") {
      auto text = ReadTextFile(path);
      return text ? ImportPeace(*text) : ImportResult{};
    }
    return ImportProfile(LoadResolved(path));
  }

}
