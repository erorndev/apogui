#pragma once

#include <windows.h>

#include <shellapi.h>

#include <string>

namespace apo
{

  class TrayIcon
  {
  public:
    static constexpr UINT kMessage = WM_APP + 1;

    void Add(HWND hwnd, HICON icon, const std::wstring &tip);
    void Update(const std::wstring &tip);
    void Remove();

  private:
    NOTIFYICONDATAW data_{};
    bool added_ = false;
  };

}
