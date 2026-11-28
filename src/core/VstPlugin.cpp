#include "core/VstPlugin.h"

#include <cstdlib>
#include <format>

namespace apo
{
  namespace
  {

    std::string Quote(std::string_view text)
    {
      std::string out = "\"";
      for (char c : text) {
        if (c == '"')
          out += "\"\"";
        else
          out += c;
      }
      return out + "\"";
    }

    constexpr std::string_view kPrefix = "VSTPlugin:";

  }

  std::vector<std::string> SplitQuoted(std::string_view text)
  {
    std::vector<std::string> result;
    bool inQuotes = false;
    std::string current;
    for (size_t i = 0; i < text.size(); ++i) {
      char c = text[i];
      if (c == ' ' && !inQuotes) {
        if (!current.empty()) {
          result.push_back(current);
          current.clear();
        }
      } else if (c == '"') {
        inQuotes = !inQuotes;
        if (inQuotes && i > 0 && text[i - 1] == '"')
          current += '"';
      } else {
        current += c;
      }
    }
    if (!current.empty())
      result.push_back(current);
    return result;
  }

  std::string VstPluginLine(const VstPlugin &plugin)
  {
    std::string line =
        std::string(kPrefix) + " Library " + Quote(plugin.library);
    if (!plugin.chunk.empty())
      line += " ChunkData " + Quote(plugin.chunk);
    for (const auto &[name, value] : plugin.params) {
      if (name.empty())
        continue;
      line += " " + Quote(name) + std::format(" {}", value);
    }
    return line;
  }

  std::optional<VstPlugin> ParseVstPluginLine(std::string_view line)
  {
    if (!line.starts_with(kPrefix))
      return std::nullopt;
    std::vector<std::string> parts = SplitQuoted(line.substr(kPrefix.size()));
    VstPlugin plugin;
    for (size_t i = 0; i + 1 < parts.size(); i += 2) {
      const std::string &key = parts[i];
      const std::string &value = parts[i + 1];
      if (key == "Library")
        plugin.library = value;
      else if (key == "ChunkData")
        plugin.chunk = value;
      else
        plugin.params.emplace_back(key, std::strtod(value.c_str(), nullptr));
    }
    if (plugin.library.empty())
      return std::nullopt;
    return plugin;
  }

  std::string DisplayName(const VstPlugin &plugin)
  {
    if (!plugin.name.empty())
      return plugin.name;
    size_t slash = plugin.library.find_last_of("\\/");
    std::string file = slash == std::string::npos
                           ? plugin.library
                           : plugin.library.substr(slash + 1);
    if (file.size() > 4 && file.ends_with(".dll"))
      file.resize(file.size() - 4);
    return file;
  }

  std::string SerializeEditorState(const VstPlugin &plugin)
  {
    return plugin.name + "\n" + VstPluginLine(plugin) + "\n";
  }

  std::optional<VstPlugin> ParseEditorState(std::string_view text)
  {
    size_t newline = text.find('\n');
    if (newline == std::string_view::npos)
      return std::nullopt;
    std::string_view name = text.substr(0, newline);
    std::string_view line = text.substr(newline + 1);
    while (!line.empty() && (line.back() == '\n' || line.back() == '\r'))
      line.remove_suffix(1);
    auto plugin = ParseVstPluginLine(line);
    if (plugin)
      plugin->name = std::string(name);
    return plugin;
  }

}
