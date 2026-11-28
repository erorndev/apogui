#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace apo
{

  struct VstPlugin {
    std::string library;
    std::string name;
    std::string chunk;
    std::vector<std::pair<std::string, double>> params;
    bool enabled = true;

    bool operator==(const VstPlugin &) const = default;
  };

  std::vector<std::string> SplitQuoted(std::string_view text);
  std::string VstPluginLine(const VstPlugin &plugin);
  std::optional<VstPlugin> ParseVstPluginLine(std::string_view line);
  std::string DisplayName(const VstPlugin &plugin);

  std::string SerializeEditorState(const VstPlugin &plugin);
  std::optional<VstPlugin> ParseEditorState(std::string_view text);

}
