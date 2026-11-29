#include "core/YamlUtil.h"

namespace apo
{
  namespace
  {

    template <typename T, typename Reader>
    bool ReadOptional(ryml::ConstNodeRef map, std::string_view key, T &out,
                      Reader read)
    {
      ryml::ConstNodeRef node = map.find_child(Key(key));
      if (!node.readable())
        return true;
      auto value = read(node);
      if (!value)
        return false;
      out = std::move(*value);
      return true;
    }

  }

  ryml::Tree ParseYaml(std::string_view text)
  {
    return ryml::parse_in_arena(ryml::csubstr(text.data(), text.size()));
  }

  std::optional<std::string> ReadString(ryml::ConstNodeRef node)
  {
    if (!node.readable() || !node.has_val())
      return std::nullopt;
    return std::string(View(node.val()));
  }

  std::optional<bool> ReadBool(ryml::ConstNodeRef node)
  {
    if (!node.readable() || !node.has_val())
      return std::nullopt;
    std::string_view text = View(node.val());
    if (text == "true")
      return true;
    if (text == "false")
      return false;
    return std::nullopt;
  }

  bool ReadField(ryml::ConstNodeRef map, std::string_view key, std::string &out)
  {
    return ReadOptional(map, key, out, ReadString);
  }

  bool ReadField(ryml::ConstNodeRef map, std::string_view key, bool &out)
  {
    return ReadOptional(map, key, out, ReadBool);
  }

  bool ReadField(ryml::ConstNodeRef map, std::string_view key, double &out)
  {
    return ReadOptional(map, key, out, ReadNumber<double>);
  }

}
