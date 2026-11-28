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
    size_t from = 0;
    while (true) {
      auto url = StringAfter(json, "\"browser_download_url\"", from);
      if (!url)
        return std::nullopt;
      if (url->starts_with(kReleaseDownloadPrefix) &&
          url->ends_with("/ApoGUI.exe") && url->find("..") == std::string::npos)
        return Release{*tag, *url};
      from = json.find("\"browser_download_url\"", from) + 1;
    }
  }

  bool IsNewerVersion(std::string_view candidate, std::string_view current)
  {
    return Parts(candidate) > Parts(current);
  }

}
