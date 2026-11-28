#pragma once

namespace apo {

// One parametric EQ band. Maps to a single Equalizer APO "Filter:" line.
struct Band {
  // APO type codes: PK, LSC, HSC, LPQ, HPQ.
  enum class Type { Peaking, LowShelf, HighShelf, LowPass, HighPass };

  Type type = Type::Peaking;
  double frequencyHz = 1000.0;
  double gainDb = 0.0; // Unused for LowPass and HighPass.
  double q = 0.707;
  bool enabled = true;

  bool operator==(const Band &) const = default;
};

} // namespace apo
