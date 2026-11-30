#include "core/EqDocument.h"

#include <catch2/catch_test_macros.hpp>

using apo::Band;
using apo::EqDocument;

TEST_CASE("Undo and redo restore whole profiles")
{
  EqDocument doc{apo::Profile{}};
  size_t index = doc.AddBand(1000.0);
  REQUIRE(index == 0);
  doc.Checkpoint();
  doc.Bands()[0].gainDb = 4.0;
  REQUIRE(doc.Undo());
  REQUIRE(doc.Bands()[0].gainDb == 0.0);
  REQUIRE(doc.Undo());
  REQUIRE(doc.Bands().empty());
  REQUIRE_FALSE(doc.Undo());
  REQUIRE(doc.Redo());
  REQUIRE(doc.Bands().size() == 1);
}

TEST_CASE("Dropping a checkpoint leaves no undo step")
{
  EqDocument doc{apo::Profile{}};
  doc.Checkpoint();
  doc.DropCheckpoint();
  REQUIRE_FALSE(doc.Undo());
}

TEST_CASE("Channel sections are created on demand")
{
  EqDocument doc{apo::Profile{}};
  doc.SetChannel("L");
  REQUIRE(doc.Bands().empty());
  doc.AddBand(500.0);
  REQUIRE(doc.Current().bands.empty());
  REQUIRE(apo::FindChannel(doc.Current(), "L")->bands.size() == 1);
}

TEST_CASE("Bulk edits clamp, round and build a graphic EQ")
{
  apo::Profile profile;
  profile.bands.push_back(Band{Band::Type::Peaking, 1000.0, 18.0, 1.0, true});
  EqDocument doc{profile};
  doc.ApplyBulk(EqDocument::BulkOp::Expand);
  REQUIRE(doc.Bands()[0].gainDb == apo::kMaxGainDb);
  doc.ApplyBulk(EqDocument::BulkOp::ShiftUp);
  REQUIRE(doc.Bands()[0].frequencyHz == 1260.0);
  doc.ApplyBulk(EqDocument::BulkOp::GraphicEq);
  REQUIRE(doc.Bands().size() == 10);
  REQUIRE(doc.Bands()[0].frequencyHz == 31.0);
  doc.ApplyBulk(EqDocument::BulkOp::Clear);
  REQUIRE(doc.Bands().empty());
}

TEST_CASE("Replacing the equalizer keeps device, crossfeed and plugins")
{
  apo::Profile profile;
  profile.device = "Speakers";
  profile.crossfeed = 2;
  profile.plugins.push_back({"C:\\a.dll"});
  EqDocument doc{profile};
  apo::Profile next;
  next.bands.push_back(Band{});
  doc.ReplaceEqualizer(next);
  REQUIRE(doc.Current().device == "Speakers");
  REQUIRE(doc.Current().crossfeed == 2);
  REQUIRE(doc.Current().plugins.size() == 1);
  REQUIRE(doc.Bands().size() == 1);
}

TEST_CASE("Unchanged settings don't add undo steps")
{
  EqDocument doc{apo::Profile{}};
  REQUIRE_FALSE(doc.SetCrossfeed(0));
  REQUIRE_FALSE(doc.SetPlugins({}));
  REQUIRE_FALSE(doc.Undo());
  REQUIRE(doc.SetCrossfeed(1));
  REQUIRE(doc.Undo());
}

TEST_CASE("Undo, redo and replacing the equalizer keep on/off and device")
{
  apo::Profile profile;
  profile.device = "Speakers";
  EqDocument doc{profile};
  doc.AddBand(1000.0);
  REQUIRE(doc.SetEnabled(false));
  doc.Current().device = "Headphones";
  REQUIRE(doc.Undo());
  REQUIRE(doc.Bands().empty());
  REQUIRE_FALSE(doc.Current().enabled);
  REQUIRE(doc.Current().device == "Headphones");
  REQUIRE(doc.SetEnabled(true));
  REQUIRE(doc.Redo());
  REQUIRE(doc.Bands().size() == 1);
  REQUIRE(doc.Current().enabled);

  REQUIRE(doc.SetEnabled(false));
  apo::Profile next;
  next.bands.push_back(Band{});
  doc.ReplaceEqualizer(next);
  REQUIRE_FALSE(doc.Current().enabled);
}
