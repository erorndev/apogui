#pragma once

#include "core/ApoConfig.h"

namespace apo {

double ResponseDb(const ApoConfig &config, double frequencyHz,
                  double sampleRate);
double PhaseDegrees(const ApoConfig &config, double frequencyHz,
                    double sampleRate);

}
