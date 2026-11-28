#pragma once

#include "core/ApoConfig.h"

namespace apo
{

  inline constexpr double kCurveMinHz = 20.0;
  inline constexpr double kCurveMaxHz = 20000.0;

  double ResponseDb(const ApoConfig &config, double frequencyHz,
                    double sampleRate);
  double PhaseDegrees(const ApoConfig &config, double frequencyHz,
                      double sampleRate);

}
