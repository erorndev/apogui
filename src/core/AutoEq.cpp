#include "core/AutoEq.h"

#include "core/TextFile.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <system_error>

namespace apo {
namespace {

std::string_view TrimLine(std::string_view line) {
  while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
    line.remove_suffix(1);
  return line;
}

bool ReadNumber(std::string_view &rest, double &out) {
  const char *begin = rest.data();
  auto [end, ec] = std::from_chars(begin, begin + rest.size(), out);
  if (ec != std::errc())
    return false;
  rest.remove_prefix(end - begin);
  return true;
}

bool IsParametric(std::string_view line) {
  return line.size() > 1 && line[0] == 'A' &&
         line.find_first_of("MPI", 1) != std::string_view::npos;
}

std::optional<HeadphoneEq> ParseFilters(std::string_view line) {
  HeadphoneEq eq;
  line.remove_prefix(1);
  if (!ReadNumber(line, eq.preampDb))
    return std::nullopt;
  while (!line.empty()) {
    Band band;
    switch (line[0]) {
    case 'M':
      band.type = Band::Type::LowShelf;
      break;
    case 'P':
      band.type = Band::Type::Peaking;
      break;
    case 'I':
      band.type = Band::Type::HighShelf;
      break;
    default:
      return std::nullopt;
    }
    line.remove_prefix(1);
    if (!ReadNumber(line, band.frequencyHz) || line.empty() || line[0] != 'G')
      return std::nullopt;
    line.remove_prefix(1);
    if (!ReadNumber(line, band.gainDb) || line.empty() || line[0] != 'Q')
      return std::nullopt;
    line.remove_prefix(1);
    if (!ReadNumber(line, band.q))
      return std::nullopt;
    eq.bands.push_back(band);
  }
  return eq;
}

}

std::vector<HeadphoneEq> ParseAutoEq(std::string_view text) {
  std::vector<HeadphoneEq> result;
  std::string source, category, name;
  bool first = true;
  bool pending = false;
  while (!text.empty()) {
    size_t end = text.find('\n');
    std::string_view line =
        TrimLine(text.substr(0, end == std::string_view::npos ? text.size() : end));
    text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
    if (first) {
      first = false;
      continue;
    }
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

std::vector<OnlineHeadphone> ParseAutoEqIndex(std::string_view text) {
  std::vector<OnlineHeadphone> result;
  while (!text.empty()) {
    size_t end = text.find('\n');
    std::string_view line = TrimLine(
        text.substr(0, end == std::string_view::npos ? text.size() : end));
    text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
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

std::string ParametricEqUrl(const OnlineHeadphone &headphone) {
  std::string_view path = headphone.path;
  size_t slash = path.rfind('/');
  std::string_view leaf =
      slash == std::string_view::npos ? path : path.substr(slash + 1);
  return std::string(kAutoEqResultsUrl) + std::string(path) + "/" +
         std::string(leaf) + "%20ParametricEQ.txt";
}

std::vector<std::filesystem::path> FindAutoEqFiles(
    const std::filesystem::path &dir) {
  std::vector<std::filesystem::path> files;
  std::error_code ec;
  for (const auto &entry : std::filesystem::directory_iterator(dir, ec)) {
    std::string name = entry.path().filename().string();
    if (name.starts_with("AutoEQCompressed") && name.ends_with(".txt"))
      files.push_back(entry.path());
  }
  std::ranges::sort(files);
  return files;
}

std::string AutoEqTargetName(const std::filesystem::path &file) {
  std::string name = file.stem().string();
  name.erase(0, std::string_view("AutoEQCompressed").size());
  while (!name.empty() && std::isdigit(static_cast<unsigned char>(name.back())))
    name.pop_back();
  if (name == "IEFBass")
    return "IEF with bass boost";
  return name;
}

std::vector<HeadphoneEq> LoadAutoEq(const std::filesystem::path &file) {
  auto text = ReadTextFile(file);
  if (!text)
    return {};
  return ParseAutoEq(*text);
}

}
