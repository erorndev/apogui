cmake_minimum_required(VERSION 3.24)
project(ApoGUI VERSION 0.7.1 LANGUAGES CXX)

if(NOT WIN32)
  message(FATAL_ERROR "ApoGUI targets Windows only (Direct2D, DirectWrite, D3D11).")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_compile_options($<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

set(RYML_DEFAULT_CALLBACK_USES_EXCEPTIONS ON CACHE BOOL "" FORCE)
set(RYML_INSTALL OFF CACHE BOOL "" FORCE)
add_compile_options(/EHsc)
add_subdirectory(vendor/rapidyaml)
target_compile_options(ryml PRIVATE /FIstdexcept)

set(KISSFFT_TEST OFF CACHE BOOL "" FORCE)
set(KISSFFT_TOOLS OFF CACHE BOOL "" FORCE)
set(KISSFFT_STATIC ON CACHE BOOL "" FORCE)
add_subdirectory(vendor/kissfft)

set(YOGA_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(vendor/yoga/yoga)

add_library(apo_core
  src/core/ApoConfig.cpp
  src/core/ApoConfig.h
  src/core/ApoInstall.cpp
  src/core/ApoInstall.h
  src/core/AutoEq.cpp
  src/core/AutoEq.h
  src/core/AudioDevices.cpp
  src/core/AudioDevices.h
  src/core/Band.cpp
  src/core/Band.h
  src/core/ConfigFile.cpp
  src/core/ConfigFile.h
  src/core/EqDocument.cpp
  src/core/EqDocument.h
  src/core/DeviceProfiles.cpp
  src/core/DeviceProfiles.h
  src/core/Http.cpp
  src/core/Http.h
  src/core/FirstRun.cpp
  src/core/FirstRun.h
  src/core/Profile.cpp
  src/core/PeaceImport.cpp
  src/core/PeaceImport.h
  src/core/Presets.cpp
  src/core/Presets.h
  src/core/Profile.h
  src/core/Settings.cpp
  src/core/StringUtil.cpp
  src/core/StringUtil.h
  src/core/Settings.h
  src/core/ThemeRules.cpp
  src/core/ThemeRules.h
  src/core/Tone.cpp
  src/core/Tone.h
  src/core/TextFile.cpp
  src/core/TextFile.h
  src/core/Utf8.cpp
  src/core/Utf8.h
  src/core/Update.cpp
  src/core/Update.h
  src/core/VstPlugin.cpp
  src/core/VstPlugin.h
  src/core/ValueParse.cpp
  src/core/YamlUtil.cpp
  src/core/YamlUtil.h
  src/core/ValueParse.h
  src/dsp/Biquad.cpp
  src/dsp/Biquad.h
  src/dsp/Response.cpp
  src/dsp/Response.h
  src/dsp/Spectrum.cpp
  src/dsp/Spectrum.h
)
target_include_directories(apo_core PUBLIC src)
target_link_libraries(apo_core PUBLIC ryml::ryml kissfft::kissfft ole32 propsys winhttp)
target_compile_definitions(apo_core PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)

add_executable(ApoGUI WIN32
  src/ApoGUI.rc
  src/Main.cpp
  src/app/AboutWindow.cpp
  src/app/SettingsWindow.cpp
  src/app/App.cpp
  src/app/App.h
  src/app/ColorPicker.cpp
  src/app/DeviceWatcher.cpp
  src/app/HeadphonePicker.cpp
  src/app/Menus.cpp
  src/app/PluginEditing.cpp
  src/app/Preferences.cpp
  src/app/Updater.cpp
  src/ui/Appearance.cpp
  src/ui/Appearance.h
  src/ui/Brushes.cpp
  src/ui/Brushes.h
  src/ui/Gdi.cpp
  src/ui/Gdi.h
  src/ui/Layout.cpp
  src/ui/Layout.h
  src/ui/LoopbackCapture.cpp
  src/ui/LoopbackCapture.h
  src/ui/Channels.h
  src/ui/MainView.cpp
  src/ui/MainView.h
  src/ui/MainViewDraw.cpp
  src/ui/MainViewEditor.cpp
  src/ui/MainViewInput.cpp
  src/ui/MainViewShared.h
  src/ui/PopupMenu.cpp
  src/ui/PopupMenu.h
  src/ui/Renderer.cpp
  src/ui/Renderer.h
  src/ui/ResponseCurve.cpp
  src/ui/ResponseCurve.h
  src/ui/TitleBar.cpp
  src/ui/TitleBar.h
  src/ui/AppIcon.cpp
  src/ui/AppIcon.h
  src/ui/TrayIcon.cpp
  src/ui/TrayIcon.h
  src/ui/Text.cpp
  src/ui/Text.h
  src/ui/Theme.h
  src/ui/VstHost.cpp
  src/ui/VstHost.h
)
target_link_libraries(ApoGUI PRIVATE
  apo_core
  yogacore
  d3d11 dxgi d2d1 dwrite dwmapi uxtheme comctl32 crypt32 bcrypt
)
target_compile_definitions(ApoGUI PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN
  APOGUI_VERSION_W=L"${PROJECT_VERSION}")

set(CATCH_INSTALL_DOCS OFF CACHE BOOL "" FORCE)
set(CATCH_INSTALL_EXTRAS OFF CACHE BOOL "" FORCE)
add_subdirectory(vendor/Catch2)

enable_testing()
add_subdirectory(tests)
