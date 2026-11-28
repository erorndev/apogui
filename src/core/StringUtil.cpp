#include "core/StringUtil.h"

#include <algorithm>
#include <cctype>

namespace apo
{
  namespace
  {

    bool IsSpace(char c) { return std::isspace(static_cast<unsigned char>(c)); }

    char Lower(char c)
    {
      return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }

  }

  std::string_view TrimEnd(std::string_view text)
  {
    while (!text.empty() && IsSpace(text.back()))
      text.remove_suffix(1);
    return text;
  }

  std::string_view Trim(std::string_view text)
  {
    while (!text.empty() && IsSpace(text.front()))
      text.remove_prefix(1);
    return TrimEnd(text);
  }

  bool IEquals(std::string_view a, std::string_view b)
  {
    return std::ranges::equal(
        a, b, [](char x, char y) { return Lower(x) == Lower(y); });
  }

  bool StartsWithI(std::string_view text, std::string_view prefix)
  {
    return text.size() >= prefix.size() &&
           IEquals(text.substr(0, prefix.size()), prefix);
  }

  std::optional<std::string_view> ValueAfter(std::string_view line,
                                             std::string_view key)
  {
    if (!StartsWithI(line, key))
      return std::nullopt;
    return Trim(line.substr(key.size()));
  }

  std::string ToLower(std::string_view text)
  {
    std::string out(text);
    std::ranges::transform(out, out.begin(), Lower);
    return out;
  }

  std::vector<std::string_view> SplitLines(std::string_view text)
  {
    std::vector<std::string_view> lines;
    while (!text.empty()) {
      size_t end = std::min(text.find('\n'), text.size());
      std::string_view line = text.substr(0, end);
      if (line.ends_with('\r'))
        line.remove_suffix(1);
      lines.push_back(line);
      text.remove_prefix(std::min(end + 1, text.size()));
    }
    return lines;
  }

  std::vector<std::string_view> SplitWhitespace(std::string_view text)
  {
    std::vector<std::string_view> tokens;
    size_t i = 0;
    while (i < text.size()) {
      while (i < text.size() && IsSpace(text[i]))
        ++i;
      size_t start = i;
      while (i < text.size() && !IsSpace(text[i]))
        ++i;
      if (i > start)
        tokens.push_back(text.substr(start, i - start));
    }
    return tokens;
  }

}
