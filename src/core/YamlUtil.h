#pragma once

#include "core/StringUtil.h"

#include <ryml.hpp>
#include <ryml_std.hpp>

#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace apo
{

  inline std::string_view View(ryml::csubstr text)
  {
    return {text.str, text.len};
  }

  inline ryml::csubstr Key(std::string_view key)
  {
    return ryml::csubstr(key.data(), key.size());
  }

  inline ryml::csubstr Arena(ryml::Tree &tree, std::string_view text)
  {
    return tree.to_arena(Key(text));
  }

  ryml::Tree ParseYaml(std::string_view text);

  std::optional<std::string> ReadString(ryml::ConstNodeRef node);
  std::optional<bool> ReadBool(ryml::ConstNodeRef node);

  template <typename T> std::optional<T> ReadNumber(ryml::ConstNodeRef node)
  {
    if (!node.readable() || !node.has_val())
      return std::nullopt;
    return ParseNumber<T>(View(node.val()));
  }

  bool ReadField(ryml::ConstNodeRef map, std::string_view key,
                 std::string &out);
  bool ReadField(ryml::ConstNodeRef map, std::string_view key, bool &out);
  bool ReadField(ryml::ConstNodeRef map, std::string_view key, double &out);

  template <typename T, typename Reader>
  bool ReadList(ryml::ConstNodeRef node, std::vector<T> &out, Reader read)
  {
    if (!node.readable())
      return true;
    if (!node.is_seq())
      return false;
    for (ryml::ConstNodeRef child : node.children()) {
      auto item = read(child);
      if (!item)
        return false;
      out.push_back(std::move(*item));
    }
    return true;
  }

  inline void WriteNumber(ryml::Tree &tree, ryml::NodeRef node, double value)
  {
    node.set_val(Arena(tree, std::format("{}", value)));
  }

  inline void WriteBool(ryml::NodeRef node, bool value)
  {
    node.set_val(value ? "true" : "false");
  }

}
