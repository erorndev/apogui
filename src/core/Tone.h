#pragma once

#include "core/Band.h"

#include <vector>

namespace apo
{

  enum class Tone { Bass, Vocals, Treble };

  inline constexpr double kToneStepDb = 1.5;

  Band ToneBand(Tone tone);
  double ToneGain(const std::vector<Band> &bands, Tone tone);
  void AdjustTone(std::vector<Band> &bands, Tone tone, double deltaDb);

}
