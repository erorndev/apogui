#include "core/Http.h"

#include <windows.h>
#include <winhttp.h>

#include <memory>
#include <vector>

namespace apo {
namespace {

struct HandleCloser {
  void operator()(HINTERNET handle) const { WinHttpCloseHandle(handle); }
};
using Handle = std::unique_ptr<void, HandleCloser>;

std::wstring Widen(const std::string &s) {
  int size = MultiByteToWideChar(CP_UTF8, 0, s.data(),
                                 static_cast<int>(s.size()), nullptr, 0);
  std::wstring out(size, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()),
                      out.data(), size);
  return out;
}

}

std::optional<std::string> HttpGet(const std::string &url, size_t maxBytes) {
  std::wstring wide = Widen(url);
  URL_COMPONENTS parts{sizeof(parts)};
  wchar_t host[256]{};
  std::vector<wchar_t> path(wide.size() + 1);
  parts.lpszHostName = host;
  parts.dwHostNameLength = 256;
  parts.lpszUrlPath = path.data();
  parts.dwUrlPathLength = static_cast<DWORD>(path.size());
  if (!WinHttpCrackUrl(wide.c_str(), 0, 0, &parts))
    return std::nullopt;

  Handle session(WinHttpOpen(L"ApoGUI", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                             WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
  if (!session)
    return std::nullopt;
  WinHttpSetTimeouts(session.get(), 5000, 5000, 10000, 15000);
  Handle connection(WinHttpConnect(session.get(), host, parts.nPort, 0));
  if (!connection)
    return std::nullopt;
  DWORD flags = parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
  Handle request(WinHttpOpenRequest(connection.get(), L"GET", path.data(),
                                    nullptr, WINHTTP_NO_REFERER,
                                    WINHTTP_DEFAULT_ACCEPT_TYPES, flags));
  if (!request ||
      !WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                          WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
      !WinHttpReceiveResponse(request.get(), nullptr))
    return std::nullopt;

  DWORD status = 0, size = sizeof(status);
  WinHttpQueryHeaders(request.get(),
                      WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                      WINHTTP_HEADER_NAME_BY_INDEX, &status, &size,
                      WINHTTP_NO_HEADER_INDEX);
  if (status != 200)
    return std::nullopt;

  std::string body;
  for (;;) {
    DWORD available = 0;
    if (!WinHttpQueryDataAvailable(request.get(), &available))
      return std::nullopt;
    if (available == 0)
      break;
    if (body.size() + available > maxBytes)
      return std::nullopt;
    size_t offset = body.size();
    body.resize(offset + available);
    DWORD read = 0;
    if (!WinHttpReadData(request.get(), body.data() + offset, available, &read))
      return std::nullopt;
    body.resize(offset + read);
  }
  return body;
}

}
