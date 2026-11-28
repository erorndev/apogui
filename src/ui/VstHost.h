#pragma once

#include <filesystem>

namespace apo
{

  enum VstEditorExit : int {
    kVstEditorOk = 0,
    kVstEditorBadState = 2,
    kVstEditorLoadFailed = 3,
    kVstEditorWrongArchitecture = 4,
    kVstEditorNotVst = 5,
    kVstEditorNoWindow = 6,
  };

  int RunVstEditor(const std::filesystem::path &stateFile);

}
