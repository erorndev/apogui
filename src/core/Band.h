#pragma once

namespace apo {

struct Band {
  enum class Type { Peaking, LowShelf, HighShelf, LowPass, HighPass };

  Type type = Type::Peaking;
  double frequencyHz = 1000.0;
  double gainDb = 0.0;
  double q = 0.707;
  bool enabled = true;

  bool operator==(const Band &) const = default;
};

}
