#include "core/ValueParse.h"

#include "core/StringUtil.h"

#include <cctype>
#include <charconv>
#include <string>

namespace apo
{
  namespace
  {

    std::string Normalize(std::string_view text)
    {
      std::string out;
      for (char c : text) {
        if (std::isspace(static_cast<unsigned char>(c)))
          continue;
        out += c == ',' ? '.'
                        : static_cast<char>(
                              std::tolower(static_cast<unsigned char>(c)));
      }
      return out;
    }

    bool StripSuffix(std::string &s, std::string_view suffix)
    {
      if (s.size() < suffix.size() ||
          s.compare(s.size() - suffix.size(), suffix.size(), suffix) != 0)
        return false;
      s.resize(s.size() - suffix.size());
      return true;
    }

    std::optional<double> ToNumber(std::string s)
    {
      if (!s.empty() && s.front() == '+')
        s.erase(0, 1);
      if (s.empty())
        return std::nullopt;
      return ParseNumber<double>(s);
    }

  }

  std::optional<double> ParseFrequency(std::string_view text)
  {
    std::string s = Normalize(text);
    double scale = 1.0;
    if (StripSuffix(s, "khz") || StripSuffix(s, "k"))
      scale = 1000.0;
    else
      StripSuffix(s, "hz");
    auto value = ToNumber(s);
    if (!value || *value <= 0.0)
      return std::nullopt;
    return *value * scale;
  }

  std::optional<double> ParseGain(std::string_view text)
  {
    std::string s = Normalize(text);
    StripSuffix(s, "db");
    return ToNumber(s);
  }

  std::optional<double> ParseDelay(std::string_view text)
  {
    std::string s = Normalize(text);
    StripSuffix(s, "ms");
    auto value = ToNumber(s);
    if (!value || *value < 0.0)
      return std::nullopt;
    return value;
  }

  std::optional<double> ParseQ(std::string_view text)
  {
    auto value = ToNumber(Normalize(text));
    if (!value || *value <= 0.0)
      return std::nullopt;
    return value;
  }

}
