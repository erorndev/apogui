#include "core/Utf8.h"

#include <windows.h>

namespace apo
{
  namespace
  {

    std::wstring Decode(UINT codePage, std::string_view text)
    {
      if (text.empty())
        return {};
      int size = MultiByteToWideChar(codePage, 0, text.data(),
                                     static_cast<int>(text.size()), nullptr, 0);
      std::wstring out(size, L'\0');
      MultiByteToWideChar(codePage, 0, text.data(),
                          static_cast<int>(text.size()), out.data(), size);
      return out;
    }

  }

  std::wstring FromUtf8(std::string_view text) { return Decode(CP_UTF8, text); }

  std::wstring FromAnsi(std::string_view text) { return Decode(CP_ACP, text); }

  std::string ToUtf8(std::wstring_view text)
  {
    if (text.empty())
      return {};
    int size = WideCharToMultiByte(CP_UTF8, 0, text.data(),
                                   static_cast<int>(text.size()), nullptr, 0,
                                   nullptr, nullptr);
    std::string out(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                        out.data(), size, nullptr, nullptr);
    return out;
  }

}
