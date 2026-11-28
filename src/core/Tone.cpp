#include "core/Tone.h"

#include <algorithm>
#include <cmath>

namespace apo
{
  namespace
  {

    constexpr double kMaxToneDb = 12.0;

    bool Matches(const Band &band, const Band &anchor)
    {
      return band.type == anchor.type &&
             std::abs(band.frequencyHz - anchor.frequencyHz) < 0.5 &&
             std::abs(band.q - anchor.q) < 0.005;
    }

    template <typename Bands> auto FindTone(Bands &bands, const Band &anchor)
    {
      return std::ranges::find_if(
          bands, [&](const Band &band) { return Matches(band, anchor); });
    }

  }

  Band ToneBand(Tone tone)
  {
    switch (tone) {
    case Tone::Bass:
      return {Band::Type::LowShelf, 105.0, 0.0, 0.71, true};
    case Tone::Vocals:
      return {Band::Type::Peaking, 2500.0, 0.0, 1.0, true};
    case Tone::Treble:
      return {Band::Type::HighShelf, 8000.0, 0.0, 0.71, true};
    }
    return {};
  }

  double ToneGain(const std::vector<Band> &bands, Tone tone)
  {
    auto it = FindTone(bands, ToneBand(tone));
    return it == bands.end() ? 0.0 : it->gainDb;
  }

  void AdjustTone(std::vector<Band> &bands, Tone tone, double deltaDb)
  {
    Band anchor = ToneBand(tone);
    auto it = FindTone(bands, anchor);
    if (it == bands.end()) {
      bands.push_back(anchor);
      it = bands.end() - 1;
    }
    it->gainDb = std::clamp(std::round((it->gainDb + deltaDb) * 10.0) / 10.0,
                            -kMaxToneDb, kMaxToneDb);
    it->enabled = true;
    if (std::abs(it->gainDb) < 0.05)
      bands.erase(it);
  }

}
