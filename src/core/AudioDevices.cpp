#include "core/AudioDevices.h"

#include "core/DeviceProfiles.h"
#include "core/StringUtil.h"
#include "core/Utf8.h"

#include <windows.h>

#include <initguid.h>
#include <mmdeviceapi.h>

#include <functiondiscoverykeys_devpkey.h>
#include <propvarutil.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace apo
{
  namespace
  {

    std::wstring ReadString(IPropertyStore *store, const PROPERTYKEY &key)
    {
      PROPVARIANT value;
      PropVariantInit(&value);
      std::wstring out;
      if (SUCCEEDED(store->GetValue(key, &value)) && value.vt == VT_LPWSTR)
        out = value.pwszVal;
      PropVariantClear(&value);
      return out;
    }

    std::string Guid(const std::string &device)
    {
      std::string key = DeviceKey(device);
      return key.empty() ? std::string() : "{" + key + "}";
    }

    class ComApartment
    {
    public:
      ComApartment()
          : result_(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))
      {
      }
      ~ComApartment()
      {
        if (SUCCEEDED(result_))
          CoUninitialize();
      }
      ComApartment(const ComApartment &) = delete;
      ComApartment &operator=(const ComApartment &) = delete;

    private:
      HRESULT result_;
    };

    ComPtr<IMMDeviceEnumerator> CreateEnumerator()
    {
      ComPtr<IMMDeviceEnumerator> enumerator;
      if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr,
                                  CLSCTX_ALL, IID_PPV_ARGS(&enumerator))))
        return nullptr;
      return enumerator;
    }

    std::optional<AudioDevice> Describe(IMMDevice *device)
    {
      ComPtr<IPropertyStore> store;
      LPWSTR id = nullptr;
      if (FAILED(device->OpenPropertyStore(STGM_READ, &store)) ||
          FAILED(device->GetId(&id)))
        return std::nullopt;
      std::wstring endpoint = id;
      CoTaskMemFree(id);
      size_t brace = endpoint.rfind(L'{');
      if (brace == std::wstring::npos)
        return std::nullopt;
      std::wstring connection = ReadString(store.Get(), PKEY_Device_DeviceDesc);
      std::wstring adapter =
          ReadString(store.Get(), PKEY_DeviceInterface_FriendlyName);
      AudioDevice entry;
      entry.name = adapter.empty() ? connection : connection + L" " + adapter;
      entry.apoName = ToUtf8(entry.name + L" " + endpoint.substr(brace));
      return entry;
    }

    std::wstring ReadDefaultValue(HKEY root, const std::wstring &path)
    {
      wchar_t buffer[MAX_PATH * 2] = {};
      DWORD size = sizeof(buffer);
      if (RegGetValueW(root, path.c_str(), nullptr, RRF_RT_REG_SZ, nullptr,
                       buffer, &size) != ERROR_SUCCESS)
        return {};
      return buffer;
    }

    bool EndsWithInsensitive(const std::wstring &text, std::wstring_view suffix)
    {
      if (text.size() < suffix.size())
        return false;
      return _wcsicmp(text.c_str() + text.size() - suffix.size(),
                      std::wstring(suffix).c_str()) == 0;
    }

  }

  std::optional<AudioDevice> DefaultOutputDevice()
  {
    ComApartment apartment;
    ComPtr<IMMDeviceEnumerator> enumerator = CreateEnumerator();
    ComPtr<IMMDevice> device;
    if (!enumerator ||
        FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device)))
      return std::nullopt;
    return Describe(device.Get());
  }

  bool ApoInstalledOn(const std::string &apoName)
  {
    std::string guid = Guid(apoName);
    if (guid.empty())
      return false;
    std::wstring path =
        L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\MMDevices\\Audio\\"
        L"Render\\" +
        std::wstring(guid.begin(), guid.end()) + L"\\FxProperties";
    HKEY key;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, path.c_str(), 0,
                      KEY_READ | KEY_WOW64_64KEY, &key) != ERROR_SUCCESS)
      return false;
    bool found = false;
    for (DWORD i = 0; !found; ++i) {
      wchar_t name[256];
      DWORD nameSize = 256;
      wchar_t value[128]{};
      DWORD valueSize = sizeof(value) - sizeof(wchar_t);
      DWORD type = 0;
      LONG status = RegEnumValueW(key, i, name, &nameSize, nullptr, &type,
                                  reinterpret_cast<BYTE *>(value), &valueSize);
      if (status == ERROR_NO_MORE_ITEMS)
        break;
      if (status != ERROR_SUCCESS || type != REG_SZ || value[0] != L'{')
        continue;
      std::wstring server =
          ReadDefaultValue(HKEY_CLASSES_ROOT, L"CLSID\\" + std::wstring(value) +
                                                  L"\\InprocServer32");
      found = EndsWithInsensitive(server, L"EqualizerAPO.dll");
    }
    RegCloseKey(key);
    return found;
  }

  std::wstring DeviceDisplayName(const std::string &apoName)
  {
    std::string name = apoName;
    size_t guid = name.rfind(" {");
    if (guid != std::string::npos)
      name.resize(guid);
    return FromUtf8(name);
  }

  std::vector<AudioDevice> ListOutputDevices()
  {
    ComApartment apartment;
    std::vector<AudioDevice> devices;
    ComPtr<IMMDeviceEnumerator> enumerator = CreateEnumerator();
    ComPtr<IMMDeviceCollection> collection;
    UINT count = 0;
    if (!enumerator ||
        FAILED(enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE,
                                              &collection)) ||
        FAILED(collection->GetCount(&count)))
      return devices;
    for (UINT i = 0; i < count; ++i) {
      ComPtr<IMMDevice> device;
      if (FAILED(collection->Item(i, &device)))
        continue;
      if (auto entry = Describe(device.Get()))
        devices.push_back(std::move(*entry));
    }
    return devices;
  }

  bool SameDevice(const std::string &a, const std::string &b)
  {
    std::string ga = Guid(a);
    return ga.empty() ? a == b : ga == Guid(b);
  }

}
