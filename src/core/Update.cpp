#include "core/Update.h"

#include <array>
#include <charconv>

namespace apo
{
  namespace
  {

    std::optional<std::string>
    StringAfter(std::string_view json, std::string_view key, size_t from = 0)
    {
      size_t at = json.find(key, from);
      if (at == std::string_view::npos)
        return std::nullopt;
      size_t open = json.find('"', json.find(':', at + key.size()));
      if (open == std::string_view::npos)
        return std::nullopt;
      size_t close = json.find('"', open + 1);
      if (close == std::string_view::npos)
        return std::nullopt;
      return std::string(json.substr(open + 1, close - open - 1));
    }

    std::array<int, 3> Parts(std::string_view version)
    {
      if (!version.empty() && (version[0] == 'v' || version[0] == 'V'))
        version.remove_prefix(1);
      std::array<int, 3> parts{};
      for (int &part : parts) {
        auto [end, ec] = std::from_chars(version.data(),
                                         version.data() + version.size(), part);
        if (ec != std::errc())
          break;
        version.remove_prefix(end - version.data());
        if (version.empty() || version[0] != '.')
          break;
        version.remove_prefix(1);
      }
      return parts;
    }

  }

  std::optional<Release> ParseLatestRelease(std::string_view json)
  {
    auto tag = StringAfter(json, "\"tag_name\"");
    if (!tag)
      return std::nullopt;
    Release release{*tag, {}, {}};
    constexpr std::string_view kKey = "\"browser_download_url\"";
    size_t from = 0;
    while (auto url = StringAfter(json, kKey, from)) {
      if (url->starts_with(kReleaseDownloadPrefix) &&
          url->find("..") == std::string::npos) {
        if (url->ends_with("/ApoGUI.exe") && release.downloadUrl.empty())
          release.downloadUrl = *url;
        else if (url->ends_with("/ApoGUI.exe.sha256") &&
                 release.checksumUrl.empty())
          release.checksumUrl = *url;
      }
      from = json.find(kKey, from) + 1;
    }
    if (release.downloadUrl.empty())
      return std::nullopt;
    return release;
  }

  std::optional<std::string> ParseSha256(std::string_view text)
  {
    constexpr std::string_view kSpace = " \t\r\n";
    if (text.starts_with("\xEF\xBB\xBF"))
      text.remove_prefix(3);
    size_t start = text.find_first_not_of(kSpace);
    if (start == std::string_view::npos)
      return std::nullopt;
    text.remove_prefix(start);
    size_t end = text.find_first_of(kSpace);
    std::string_view word = text.substr(0, end);
    if (word.size() != 64)
      return std::nullopt;
    std::string hash;
    for (char c : word) {
      if (c >= 'A' && c <= 'F')
        c = static_cast<char>(c - 'A' + 'a');
      if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
        return std::nullopt;
      hash += c;
    }
    return hash;
  }

  bool IsNewerVersion(std::string_view candidate, std::string_view current)
  {
    return Parts(candidate) > Parts(current);
  }

}
