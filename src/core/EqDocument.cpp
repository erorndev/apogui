#include "core/EqDocument.h"

#include "dsp/Response.h"

#include <algorithm>
#include <cmath>

namespace apo
{
  namespace
  {

    constexpr size_t kMaxUndo = 100;
    constexpr double kExpandFactor = 1.25;
    constexpr double kShiftOctaves = 1.0 / 3.0;
    constexpr double kGraphicEqHz[] = {31.0,   63.0,   125.0,  250.0,  500.0,
                                       1000.0, 2000.0, 4000.0, 8000.0, 16000.0};

  }

  namespace
  {

    void ApplyToBand(Band &band, EqDocument::BulkOp op)
    {
      using BulkOp = EqDocument::BulkOp;
      switch (op) {
      case BulkOp::Flatten:
        band.gainDb = 0.0;
        break;
      case BulkOp::Expand:
        band.gainDb *= kExpandFactor;
        break;
      case BulkOp::Compress:
        band.gainDb /= kExpandFactor;
        break;
      case BulkOp::ShiftUp:
        band.frequencyHz = ShiftOctaves(band.frequencyHz, kShiftOctaves);
        break;
      case BulkOp::ShiftDown:
        band.frequencyHz = ShiftOctaves(band.frequencyHz, -kShiftOctaves);
        break;
      default:
        break;
      }
      band.gainDb = std::clamp(band.gainDb, kMinGainDb, kMaxGainDb);
      RoundBand(band);
    }

  }

  double RoundTo(double value, double perUnit)
  {
    return std::round(value * perUnit) / perUnit;
  }

  void RoundBand(Band &band)
  {
    band.frequencyHz =
        RoundTo(band.frequencyHz, band.frequencyHz < 100.0 ? 10.0 : 1.0);
    band.gainDb = RoundTo(band.gainDb, 10.0);
    band.q = RoundTo(band.q, 100.0);
  }

  double ShiftOctaves(double hz, double octaves)
  {
    return std::clamp(hz * std::pow(2.0, octaves), kCurveMinHz, kCurveMaxHz);
  }

  EqDocument::EqDocument(Profile profile) : profile_(std::move(profile)) {}

  std::vector<Band> &EqDocument::Bands()
  {
    if (channel_.empty())
      return profile_.bands;
    if (ChannelEq *eq = FindChannel(profile_, channel_))
      return eq->bands;
    profile_.channels.push_back(ChannelEq{channel_, {}});
    return profile_.channels.back().bands;
  }

  const std::vector<Band> &EqDocument::Bands() const
  {
    static const std::vector<Band> kEmpty;
    if (channel_.empty())
      return profile_.bands;
    const ChannelEq *eq = FindChannel(profile_, channel_);
    return eq ? eq->bands : kEmpty;
  }

  ChannelEq *EqDocument::Section()
  {
    if (channel_.empty())
      return nullptr;
    Bands();
    return FindChannel(profile_, channel_);
  }

  void EqDocument::Checkpoint() { Checkpoint(profile_); }

  void EqDocument::Checkpoint(Profile before)
  {
    undo_.push_back(std::move(before));
    if (undo_.size() > kMaxUndo)
      undo_.erase(undo_.begin());
    redo_.clear();
  }

  void EqDocument::DropCheckpoint()
  {
    if (!undo_.empty())
      undo_.pop_back();
  }

  bool EqDocument::Step(std::vector<Profile> &from, std::vector<Profile> &to)
  {
    if (from.empty())
      return false;
    Profile next = std::move(from.back());
    from.pop_back();
    next.enabled = profile_.enabled;
    next.device = profile_.device;
    to.push_back(std::move(profile_));
    profile_ = std::move(next);
    return true;
  }

  bool EqDocument::Undo() { return Step(undo_, redo_); }

  bool EqDocument::Redo() { return Step(redo_, undo_); }

  void EqDocument::Reset(Profile profile)
  {
    profile_ = std::move(profile);
    undo_.clear();
    redo_.clear();
    channel_.clear();
  }

  size_t EqDocument::AddBand(double frequencyHz)
  {
    Checkpoint();
    Band band{Band::Type::Peaking, frequencyHz, 0.0, kDefaultQ, true};
    RoundBand(band);
    Bands().push_back(band);
    return Bands().size() - 1;
  }

  void EqDocument::RemoveBand(size_t band)
  {
    if (band >= Bands().size())
      return;
    Checkpoint();
    Bands().erase(Bands().begin() + static_cast<std::ptrdiff_t>(band));
  }

  void EqDocument::CycleType(size_t band)
  {
    if (band >= Bands().size())
      return;
    Checkpoint();
    Band &b = Bands()[band];
    size_t next = 0;
    for (size_t i = 0; i < std::size(kBandTypes); ++i) {
      if (kBandTypes[i] == b.type)
        next = (i + 1) % std::size(kBandTypes);
    }
    b.type = kBandTypes[next];
    RoundBand(b);
  }

  void EqDocument::ApplyBulk(BulkOp op)
  {
    std::vector<Band> &bands = Bands();
    if (op != BulkOp::GraphicEq && bands.empty())
      return;
    Checkpoint();
    switch (op) {
    case BulkOp::GraphicEq:
      bands.clear();
      for (double hz : kGraphicEqHz)
        bands.push_back(Band{Band::Type::Peaking, hz, 0.0, kDefaultQ, true});
      return;
    case BulkOp::Clear:
      bands.clear();
      return;
    default:
      for (Band &band : bands)
        ApplyToBand(band, op);
    }
  }
  void EqDocument::AdjustTone(Tone tone, double deltaDb)
  {
    Checkpoint();
    apo::AdjustTone(Bands(), tone, deltaDb);
  }

  bool EqDocument::SetEnabled(bool enabled)
  {
    if (profile_.enabled == enabled)
      return false;
    profile_.enabled = enabled;
    return true;
  }

  bool EqDocument::SetCrossfeed(int level)
  {
    if (profile_.crossfeed == level)
      return false;
    Checkpoint();
    profile_.crossfeed = level;
    return true;
  }

  bool EqDocument::SetPlugins(std::vector<VstPlugin> plugins)
  {
    if (profile_.plugins == plugins)
      return false;
    Checkpoint();
    profile_.plugins = std::move(plugins);
    return true;
  }

  void EqDocument::ReplaceEqualizer(Profile next)
  {
    Checkpoint();
    next.device = profile_.device;
    next.enabled = profile_.enabled;
    next.crossfeed = profile_.crossfeed;
    next.plugins = profile_.plugins;
    profile_ = std::move(next);
  }

  void EqDocument::ApplyClipGuard()
  {
    if (profile_.preventClipping)
      profile_.preampDb = ClipSafePreampDb(profile_);
  }

}
