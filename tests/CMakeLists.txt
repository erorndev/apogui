add_executable(apo_core_tests
  ApoConfigTests.cpp
  AutoEqTests.cpp
  BandTests.cpp
  BiquadTests.cpp
  ConfigFileTests.cpp
  DeviceProfilesTests.cpp
  EqDocumentTests.cpp
  FirstRunTests.cpp
  PeaceImportTests.cpp
  PresetsTests.cpp
  SettingsTests.cpp
  ThemeRulesTests.cpp
  SpectrumTests.cpp
  TextFileTests.cpp
  ProfileTests.cpp
  ToneTests.cpp
  UpdateTests.cpp
  ValueParseTests.cpp
  VstPluginTests.cpp
)
target_link_libraries(apo_core_tests PRIVATE apo_core Catch2::Catch2WithMain)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../vendor/Catch2/extras")
include(CTest)
include(Catch)
catch_discover_tests(apo_core_tests)
