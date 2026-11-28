#pragma once

#include "core/Band.h"

namespace apo
{

  struct Biquad {
    double b0 = 1.0;
    double b1 = 0.0;
    double b2 = 0.0;
    double a1 = 0.0;
    double a2 = 0.0;
  };

  Biquad MakeBiquad(const Band &band, double sampleRate);
  double MagnitudeDb(const Biquad &biquad, double frequencyHz,
                     double sampleRate);
  double PhaseRadians(const Biquad &biquad, double frequencyHz,
                      double sampleRate);

}
