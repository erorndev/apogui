#include "ui/VstHost.h"
#include "core/Utf8.h"

#include "core/TextFile.h"
#include "core/VstPlugin.h"

#include <windows.h>

#include <wincrypt.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace apo
{
  namespace
  {

    struct AEffect;
    using HostCallback = intptr_t(__cdecl *)(AEffect *, int32_t, int32_t,
                                             intptr_t, void *, float);
    using Dispatcher = intptr_t(__cdecl *)(AEffect *, int32_t, int32_t,
                                           intptr_t, void *, float);
    using SetParameter = void(__cdecl *)(AEffect *, int32_t, float);
    using GetParameter = float(__cdecl *)(AEffect *, int32_t);
    using Process = void(__cdecl *)(AEffect *, float **, float **, int32_t);
    using EntryPoint = AEffect *(__cdecl *)(HostCallback);

    struct AEffect {
      int32_t magic;
      Dispatcher dispatcher;
      Process process;
      SetParameter setParameter;
      GetParameter getParameter;
      int32_t numPrograms;
      int32_t numParams;
      int32_t numInputs;
      int32_t numOutputs;
      int32_t flags;
      intptr_t reserved1;
      intptr_t reserved2;
      int32_t initialDelay;
      int32_t realQualities;
      int32_t offQualities;
      float ioRatio;
      void *object;
      void *user;
      int32_t uniqueId;
      int32_t version;
      Process processReplacing;
    };

    struct ERect {
      int16_t top, left, bottom, right;
    };

    constexpr int32_t kMagic = 'VstP';
    constexpr int32_t kFlagHasEditor = 1;
    constexpr int32_t kFlagProgramChunks = 1 << 5;

    enum : int32_t {
      effOpen = 0,
      effClose = 1,
      effGetParamName = 8,
      effSetSampleRate = 10,
      effSetBlockSize = 11,
      effMainsChanged = 12,
      effEditGetRect = 13,
      effEditOpen = 14,
      effEditClose = 15,
      effEditIdle = 19,
      effGetChunk = 23,
      effSetChunk = 24,
      effGetEffectName = 45,
      effGetProductString = 48,
    };

    enum : int32_t {
      audioMasterVersion = 1,
      audioMasterSizeWindow = 15,
      audioMasterGetSampleRate = 16,
      audioMasterGetBlockSize = 17,
      audioMasterGetVendorString = 32,
      audioMasterGetProductString = 33,
      audioMasterGetVendorVersion = 34,
      audioMasterCanDo = 37,
    };

    HWND g_window = nullptr;
    constexpr UINT_PTR kIdleTimer = 1;

    intptr_t __cdecl HostCallbackImpl(AEffect *, int32_t opcode, int32_t index,
                                      intptr_t value, void *ptr, float)
    {
      switch (opcode) {
      case audioMasterVersion:
        return 2400;
      case audioMasterGetSampleRate:
        return 48000;
      case audioMasterGetBlockSize:
        return 512;
      case audioMasterGetVendorString:
        if (ptr)
          strcpy_s(static_cast<char *>(ptr), 64, "ApoGUI");
        return 1;
      case audioMasterGetProductString:
        if (ptr)
          strcpy_s(static_cast<char *>(ptr), 64, "ApoGUI");
        return 1;
      case audioMasterGetVendorVersion:
        return 1;
      case audioMasterSizeWindow:
        if (g_window) {
          RECT rect{0, 0, index, static_cast<LONG>(value)};
          AdjustWindowRectEx(&rect, GetWindowLongW(g_window, GWL_STYLE), FALSE,
                             GetWindowLongW(g_window, GWL_EXSTYLE));
          SetWindowPos(g_window, nullptr, 0, 0, rect.right - rect.left,
                       rect.bottom - rect.top, SWP_NOMOVE | SWP_NOZORDER);
          return 1;
        }
        return 0;
      default:
        return 0;
      }
    }

    std::string AnsiText(const char *buffer)
    {
      return ToUtf8(FromAnsi(buffer));
    }

    std::string CleanName(std::string name)
    {
      for (char &c : name) {
        if (c == '\n' || c == '\r')
          c = ' ';
      }
      return name;
    }

    std::vector<unsigned char> DecodeBase64(const std::string &text)
    {
      std::wstring wide = FromUtf8(text);
      DWORD size = 0;
      if (!CryptStringToBinaryW(wide.c_str(), 0, CRYPT_STRING_BASE64, nullptr,
                                &size, nullptr, nullptr))
        return {};
      std::vector<unsigned char> out(size);
      if (!CryptStringToBinaryW(wide.c_str(), 0, CRYPT_STRING_BASE64,
                                out.data(), &size, nullptr, nullptr))
        return {};
      out.resize(size);
      return out;
    }

    std::string EncodeBase64(const void *data, DWORD size)
    {
      DWORD length = 0;
      const auto *bytes = static_cast<const BYTE *>(data);
      DWORD flags = CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF;
      if (!CryptBinaryToStringW(bytes, size, flags, nullptr, &length))
        return {};
      std::wstring out(length, L'\0');
      if (!CryptBinaryToStringW(bytes, size, flags, out.data(), &length))
        return {};
      out.resize(length);
      return ToUtf8(out);
    }

    std::string ParamName(AEffect *effect, int32_t index)
    {
      char buffer[256]{};
      effect->dispatcher(effect, effGetParamName, index, 0, buffer, 0.0f);
      buffer[sizeof(buffer) - 1] = '\0';
      return buffer;
    }

    void ApplyState(AEffect *effect, const VstPlugin &plugin)
    {
      if (effect->flags & kFlagProgramChunks) {
        if (plugin.chunk.empty())
          return;
        std::vector<unsigned char> data = DecodeBase64(plugin.chunk);
        if (!data.empty())
          effect->dispatcher(effect, effSetChunk, 1,
                             static_cast<intptr_t>(data.size()), data.data(),
                             0.0f);
        return;
      }
      for (int32_t i = 0; i < effect->numParams; ++i) {
        std::string name = ParamName(effect, i);
        for (const auto &[key, value] : plugin.params) {
          if (key == name) {
            effect->setParameter(effect, i, static_cast<float>(value));
            break;
          }
        }
      }
    }

    void ReadState(AEffect *effect, VstPlugin &plugin)
    {
      plugin.chunk.clear();
      plugin.params.clear();
      if (effect->flags & kFlagProgramChunks) {
        void *data = nullptr;
        intptr_t size =
            effect->dispatcher(effect, effGetChunk, 1, 0, &data, 0.0f);
        if (data && size > 0)
          plugin.chunk = EncodeBase64(data, static_cast<DWORD>(size));
        return;
      }
      for (int32_t i = 0; i < effect->numParams; ++i)
        plugin.params.emplace_back(ParamName(effect, i),
                                   effect->getParameter(effect, i));
    }

    std::string EffectName(AEffect *effect)
    {
      char buffer[256]{};
      if (!effect->dispatcher(effect, effGetEffectName, 0, 0, buffer, 0.0f) ||
          !buffer[0])
        effect->dispatcher(effect, effGetProductString, 0, 0, buffer, 0.0f);
      return CleanName(AnsiText(buffer));
    }

    void FitToContent(HWND hwnd);

    LRESULT CALLBACK EditorProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
    {
      auto *effect =
          reinterpret_cast<AEffect *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
      switch (msg) {
      case WM_TIMER:
        if (effect)
          effect->dispatcher(effect, effEditIdle, 0, 0, nullptr, 0.0f);
        FitToContent(hwnd);
        return 0;
      case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
      case WM_DESTROY:
        KillTimer(hwnd, kIdleTimer);
        if (effect)
          effect->dispatcher(effect, effEditClose, 0, 0, nullptr, 0.0f);
        PostQuitMessage(0);
        return 0;
      }
      return DefWindowProcW(hwnd, msg, wp, lp);
    }

    void FitToContent(HWND hwnd)
    {
      RECT client{}, wanted{};
      GetClientRect(hwnd, &client);
      for (HWND child = GetWindow(hwnd, GW_CHILD); child;
           child = GetWindow(child, GW_HWNDNEXT)) {
        RECT rect{};
        GetWindowRect(child, &rect);
        MapWindowPoints(nullptr, hwnd, reinterpret_cast<POINT *>(&rect), 2);
        wanted.right = std::max(wanted.right, rect.right);
        wanted.bottom = std::max(wanted.bottom, rect.bottom);
      }
      if (wanted.right <= 0 || wanted.bottom <= 0 ||
          (wanted.right == client.right && wanted.bottom == client.bottom))
        return;
      AdjustWindowRectEx(&wanted, GetWindowLongW(hwnd, GWL_STYLE), FALSE,
                         GetWindowLongW(hwnd, GWL_EXSTYLE));
      SetWindowPos(hwnd, nullptr, 0, 0, wanted.right - wanted.left,
                   wanted.bottom - wanted.top, SWP_NOMOVE | SWP_NOZORDER);
    }

    int ShowEditor(AEffect *effect, const std::wstring &title)
    {
      WNDCLASSW wc{};
      wc.lpfnWndProc = EditorProc;
      wc.hInstance = GetModuleHandleW(nullptr);
      wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
      wc.hIcon = LoadIconW(wc.hInstance, MAKEINTRESOURCEW(1));
      wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
      wc.lpszClassName = L"ApoGUI.PluginEditor";
      RegisterClassW(&wc);

      DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
      g_window = CreateWindowExW(0, wc.lpszClassName, title.c_str(), style,
                                 CW_USEDEFAULT, CW_USEDEFAULT, 400, 300,
                                 nullptr, nullptr, wc.hInstance, nullptr);
      if (!g_window)
        return kVstEditorNoWindow;
      SetWindowLongPtrW(g_window, GWLP_USERDATA,
                        reinterpret_cast<LONG_PTR>(effect));

      ERect *rect = nullptr;
      effect->dispatcher(effect, effEditGetRect, 0, 0, &rect, 0.0f);
      effect->dispatcher(effect, effEditOpen, 0, 0, g_window, 0.0f);
      if (!rect)
        effect->dispatcher(effect, effEditGetRect, 0, 0, &rect, 0.0f);
      if (rect) {
        RECT client{0, 0, rect->right - rect->left, rect->bottom - rect->top};
        AdjustWindowRectEx(&client, style, FALSE, 0);
        SetWindowPos(g_window, nullptr, 0, 0, client.right - client.left,
                     client.bottom - client.top, SWP_NOMOVE | SWP_NOZORDER);
      }
      FitToContent(g_window);
      SetTimer(g_window, kIdleTimer, 30, nullptr);
      ShowWindow(g_window, SW_SHOWNORMAL);
      SetForegroundWindow(g_window);

      MSG message;
      while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
      }
      g_window = nullptr;
      return kVstEditorOk;
    }

  }

  int RunVstEditor(const std::filesystem::path &stateFile)
  {
    auto text = ReadTextFile(stateFile);
    if (!text)
      return kVstEditorBadState;
    auto plugin = ParseEditorState(*text);
    if (!plugin)
      return kVstEditorBadState;

    HMODULE module = LoadLibraryExW(FromUtf8(plugin->library).c_str(), nullptr,
                                    LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!module)
      return GetLastError() == ERROR_BAD_EXE_FORMAT
                 ? kVstEditorWrongArchitecture
                 : kVstEditorLoadFailed;
    auto entry =
        reinterpret_cast<EntryPoint>(GetProcAddress(module, "VSTPluginMain"));
    if (!entry)
      entry = reinterpret_cast<EntryPoint>(GetProcAddress(module, "main"));
    if (!entry)
      return kVstEditorNotVst;
    AEffect *effect = entry(HostCallbackImpl);
    if (!effect || effect->magic != kMagic)
      return kVstEditorNotVst;

    effect->dispatcher(effect, effOpen, 0, 0, nullptr, 0.0f);
    effect->dispatcher(effect, effSetSampleRate, 0, 0, nullptr, 48000.0f);
    effect->dispatcher(effect, effSetBlockSize, 0, 512, nullptr, 0.0f);
    ApplyState(effect, *plugin);
    effect->dispatcher(effect, effMainsChanged, 0, 1, nullptr, 0.0f);

    if (plugin->name.empty())
      plugin->name = EffectName(effect);
    int result = kVstEditorOk;
    if (effect->flags & kFlagHasEditor)
      result = ShowEditor(effect, FromUtf8(DisplayName(*plugin)));
    else
      result = kVstEditorNoWindow;

    effect->dispatcher(effect, effMainsChanged, 0, 0, nullptr, 0.0f);
    ReadState(effect, *plugin);
    effect->dispatcher(effect, effClose, 0, 0, nullptr, 0.0f);
    if (!WriteTextFileAtomic(stateFile, SerializeEditorState(*plugin)))
      return kVstEditorBadState;
    return result;
  }

}
