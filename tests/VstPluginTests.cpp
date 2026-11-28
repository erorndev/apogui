#include "core/Profile.h"
#include "core/VstPlugin.h"

#include <catch2/catch_test_macros.hpp>

TEST_CASE("VST plugin lines quote paths and round-trip") {
  apo::VstPlugin plugin;
  plugin.library = R"(C:\VST Plugins\My "Comp".dll)";
  plugin.params = {{"Input gain", 0.5}, {"Mix", 1.0}};
  std::string line = apo::VstPluginLine(plugin);
  std::string expected =
      R"(VSTPlugin: Library "C:\VST Plugins\My ""Comp"".dll" "Input gain" 0.5 "Mix" 1)";
  REQUIRE(line == expected);
  auto parsed = apo::ParseVstPluginLine(line);
  REQUIRE(parsed);
  REQUIRE(parsed->library == plugin.library);
  REQUIRE(parsed->params == plugin.params);
}

TEST_CASE("Chunk plugins write ChunkData") {
  apo::VstPlugin plugin{"C:\\x.dll", "X", "QUJD", {}, true};
  std::string expected = R"(VSTPlugin: Library "C:\x.dll" ChunkData "QUJD")";
  REQUIRE(apo::VstPluginLine(plugin) == expected);
  auto state = apo::ParseEditorState(apo::SerializeEditorState(plugin));
  REQUIRE(state);
  REQUIRE(*state == plugin);
  REQUIRE(apo::DisplayName(apo::VstPlugin{"D:\\a\\Reverb.dll"}) == "Reverb");
}

TEST_CASE("Profiles keep plugins and only emit enabled ones") {
  apo::Profile profile;
  profile.plugins.push_back({"C:\\a.dll", "A", "QUJD", {}, true});
  profile.plugins.push_back({"C:\\b.dll", "B", "", {{"Drive", 0.25}}, false});
  auto parsed = apo::ParseProfile(apo::SerializeProfile(profile));
  REQUIRE(parsed);
  REQUIRE(parsed->plugins == profile.plugins);
  std::string text = apo::SerializeConfig(apo::ToApoConfig(profile));
  REQUIRE(text.find("C:\\a.dll") != std::string::npos);
  REQUIRE(text.find("C:\\b.dll") == std::string::npos);
  REQUIRE(apo::EqualizerOnly(profile).plugins.empty());
}
