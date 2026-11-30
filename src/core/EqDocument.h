#pragma once

#include "core/Profile.h"
#include "core/Tone.h"

#include <string>
#include <vector>

namespace apo
{

  inline constexpr double kMinGainDb = -20.0;
  inline constexpr double kMaxGainDb = 20.0;
  inline constexpr double kMinQ = 0.1;
  inline constexpr double kMaxQ = 20.0;
  inline constexpr double kDefaultQ = 1.41;

  double RoundTo(double value, double perUnit);
  void RoundBand(Band &band);
  double ShiftOctaves(double hz, double octaves);

  class EqDocument
  {
  public:
    enum class BulkOp {
      Flatten,
      Expand,
      Compress,
      ShiftUp,
      ShiftDown,
      Clear,
      GraphicEq
    };

    explicit EqDocument(Profile profile);

    Profile &Current() { return profile_; }
    const Profile &Current() const { return profile_; }
    const std::string &Channel() const { return channel_; }
    void SetChannel(std::string channel) { channel_ = std::move(channel); }

    std::vector<Band> &Bands();
    const std::vector<Band> &Bands() const;
    ChannelEq *Section();

    void Checkpoint();
    void Checkpoint(Profile before);
    void DropCheckpoint();
    bool Undo();
    bool Redo();
    void Reset(Profile profile);

    size_t AddBand(double frequencyHz);
    void RemoveBand(size_t band);
    void CycleType(size_t band);
    void ApplyBulk(BulkOp op);
    void AdjustTone(Tone tone, double deltaDb);
    bool SetEnabled(bool enabled);
    bool SetCrossfeed(int level);
    bool SetPlugins(std::vector<VstPlugin> plugins);
    void ReplaceEqualizer(Profile next);
    void ApplyClipGuard();

  private:
    bool Step(std::vector<Profile> &from, std::vector<Profile> &to);

    Profile profile_;
    std::string channel_;
    std::vector<Profile> undo_;
    std::vector<Profile> redo_;
  };

}
