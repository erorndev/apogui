#include "ui/TrayIcon.h"

#include <shellapi.h>

#include <cwchar>

namespace apo
{

  void TrayIcon::Add(HWND hwnd, HICON icon, const std::wstring &tip)
  {
    data_ = {};
    data_.cbSize = sizeof(data_);
    data_.hWnd = hwnd;
    data_.uID = 1;
    data_.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
    data_.uCallbackMessage = kMessage;
    data_.hIcon = icon;
    wcsncpy_s(data_.szTip, tip.c_str(), _TRUNCATE);
    added_ = Shell_NotifyIconW(NIM_ADD, &data_) != FALSE;
    data_.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &data_);
  }

  void TrayIcon::Update(const std::wstring &tip)
  {
    if (!added_ || tip == data_.szTip)
      return;
    wcsncpy_s(data_.szTip, tip.c_str(), _TRUNCATE);
    data_.uFlags = NIF_TIP | NIF_SHOWTIP;
    Shell_NotifyIconW(NIM_MODIFY, &data_);
  }

  void TrayIcon::Remove()
  {
    if (added_)
      Shell_NotifyIconW(NIM_DELETE, &data_);
    added_ = false;
  }

}
