#pragma once

#include "core/Band.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace apo
{

  struct HeadphoneEq {
    std::string name;
    std::string source;
    std::string category;
    double preampDb = 0.0;
    std::vector<Band> bands;
  };

  struct OnlineHeadphone {
    std::string name;
    std::string source;
    std::string rig;
    std::string path;
  };

  inline constexpr const char *kAutoEqResultsUrl =
      "https://raw.githubusercontent.com/jaakkopasanen/AutoEq/master/results/";

  std::vector<HeadphoneEq> ParseAutoEq(std::string_view text);
  std::vector<OnlineHeadphone> ParseAutoEqIndex(std::string_view text);
  std::string ParametricEqUrl(const OnlineHeadphone &headphone);
  std::vector<std::filesystem::path>
  FindAutoEqFiles(const std::filesystem::path &dir);
  std::string AutoEqTargetName(const std::filesystem::path &file);
  std::vector<HeadphoneEq> LoadAutoEq(const std::filesystem::path &file);

}
