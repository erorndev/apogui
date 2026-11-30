#include "core/AutoEq.h"

#include "core/StringUtil.h"
#include "core/TextFile.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <system_error>

namespace apo
{
  namespace
  {

    bool ReadNumber(std::string_view &rest, double &out)
    {
      const char *begin = rest.data();
      auto [end, ec] = std::from_chars(begin, begin + rest.size(), out);
      if (ec != std::errc())
        return false;
      rest.remove_prefix(end - begin);
      return true;
    }

    bool IsParametric(std::string_view line)
    {
      return line.size() > 1 && line[0] == 'A' &&
             line.find_first_of("MPI", 1) != std::string_view::npos;
    }

    bool ReadTagged(std::string_view &rest, char tag, double &out)
    {
      if (rest.empty() || rest.front() != tag)
        return false;
      rest.remove_prefix(1);
      return ReadNumber(rest, out);
    }

    std::optional<Band::Type> CompressedType(char code)
    {
      switch (code) {
      case 'M':
        return Band::Type::LowShelf;
      case 'P':
        return Band::Type::Peaking;
      case 'I':
        return Band::Type::HighShelf;
      default:
        return std::nullopt;
      }
    }

    std::optional<HeadphoneEq> ParseFilters(std::string_view line)
    {
      HeadphoneEq eq;
      if (!ReadTagged(line, 'A', eq.preampDb) || !std::isfinite(eq.preampDb))
        return std::nullopt;
      while (!line.empty()) {
        auto type = CompressedType(line.front());
        if (!type)
          return std::nullopt;
        line.remove_prefix(1);
        Band band;
        band.type = *type;
        if (!ReadNumber(line, band.frequencyHz) ||
            !ReadTagged(line, 'G', band.gainDb) ||
            !ReadTagged(line, 'Q', band.q) || !SanitizeBand(band))
          return std::nullopt;
        eq.bands.push_back(band);
      }
      return eq;
    }

  }

  std::vector<HeadphoneEq> ParseAutoEq(std::string_view text)
  {
    std::vector<HeadphoneEq> result;
    std::string source, category, name;
    bool pending = false;
    std::vector<std::string_view> lines = SplitLines(text);
    for (size_t i = 1; i < lines.size(); ++i) {
      std::string_view line = TrimEnd(lines[i]);
      if (line.empty())
        continue;
      if (line[0] == 'D') {
        name = std::string(line.substr(1));
        pending = true;
      } else if (line[0] == 'M') {
        source = std::string(line.substr(1));
      } else if (line[0] == 'W') {
        category = std::string(line.substr(1));
      } else if (pending && IsParametric(line)) {
        pending = false;
        if (auto eq = ParseFilters(line)) {
          eq->name = name;
          eq->source = source;
          eq->category = category;
          result.push_back(std::move(*eq));
        }
      }
    }
    return result;
  }

  std::vector<OnlineHeadphone> ParseAutoEqIndex(std::string_view text)
  {
    std::vector<OnlineHeadphone> result;
    for (std::string_view raw : SplitLines(text)) {
      std::string_view line = TrimEnd(raw);
      if (!line.starts_with("- ["))
        continue;
      size_t nameEnd = line.find("](./");
      if (nameEnd == std::string_view::npos)
        continue;
      size_t pathStart = nameEnd + 4;
      size_t pathEnd = line.find(") by ", pathStart);
      if (pathEnd == std::string_view::npos)
        continue;
      OnlineHeadphone headphone;
      headphone.name = std::string(line.substr(3, nameEnd - 3));
      headphone.path = std::string(line.substr(pathStart, pathEnd - pathStart));
      std::string_view by = line.substr(pathEnd + 5);
      size_t on = by.find(" on ");
      headphone.source = std::string(by.substr(0, on));
      if (on != std::string_view::npos)
        headphone.rig = std::string(by.substr(on + 4));
      result.push_back(std::move(headphone));
    }
    return result;
  }

  std::string ParametricEqUrl(const OnlineHeadphone &headphone)
  {
    std::string_view path = headphone.path;
    size_t slash = path.rfind('/');
    std::string_view leaf =
        slash == std::string_view::npos ? path : path.substr(slash + 1);
    return std::string(kAutoEqResultsUrl) + std::string(path) + "/" +
           std::string(leaf) + "%20ParametricEQ.txt";
  }

  std::vector<std::filesystem::path>
  FindAutoEqFiles(const std::filesystem::path &dir)
  {
    std::vector<std::filesystem::path> files;
    std::error_code ec;
    for (const auto &entry : std::filesystem::directory_iterator(dir, ec)) {
      std::wstring name = entry.path().filename().wstring();
      if (name.starts_with(L"AutoEQCompressed") && name.ends_with(L".txt"))
        files.push_back(entry.path());
    }
    std::ranges::sort(files);
    return files;
  }

  std::string AutoEqTargetName(const std::filesystem::path &file)
  {
    std::u8string stem = file.stem().u8string();
    std::string name(stem.begin(), stem.end());
    name.erase(
        0, std::min(name.size(), std::string_view("AutoEQCompressed").size()));
    while (!name.empty() &&
           std::isdigit(static_cast<unsigned char>(name.back())))
      name.pop_back();
    if (name == "IEFBass")
      return "IEF with bass boost";
    return name;
  }

  std::vector<HeadphoneEq> LoadAutoEq(const std::filesystem::path &file)
  {
    auto text = ReadTextFile(file);
    if (!text)
      return {};
    return ParseAutoEq(*text);
  }

}
