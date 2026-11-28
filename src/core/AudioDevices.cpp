#include "core/AudioDevices.h"

#include <windows.h>

#include <initguid.h>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#include <propvarutil.h>
#include <wrl/client.h>

#include <cctype>

using Microsoft::WRL::ComPtr;

namespace apo {
namespace {

std::wstring ReadString(IPropertyStore *store, const PROPERTYKEY &key) {
  PROPVARIANT value;
  PropVariantInit(&value);
  std::wstring out;
  if (SUCCEEDED(store->GetValue(key, &value)) && value.vt == VT_LPWSTR)
    out = value.pwszVal;
  PropVariantClear(&value);
  return out;
}

std::string ToUtf8(const std::wstring &s) {
  int size = WideCharToMultiByte(CP_UTF8, 0, s.data(),
                                 static_cast<int>(s.size()), nullptr, 0,
                                 nullptr, nullptr);
  std::string out(size, '\0');
  WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()),
                      out.data(), size, nullptr, nullptr);
  return out;
}

std::string Guid(const std::string &device) {
  size_t open = device.rfind('{');
  if (open == std::string::npos)
    return {};
  std::string guid = device.substr(open);
  for (char &c : guid)
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return guid;
}

}

std::vector<AudioDevice> ListOutputDevices() {
  std::vector<AudioDevice> devices;
  HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

  ComPtr<IMMDeviceEnumerator> enumerator;
  ComPtr<IMMDeviceCollection> collection;
  UINT count = 0;
  if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr,
                                 CLSCTX_ALL, IID_PPV_ARGS(&enumerator))) &&
      SUCCEEDED(enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE,
                                               &collection)) &&
      SUCCEEDED(collection->GetCount(&count))) {
    for (UINT i = 0; i < count; ++i) {
      ComPtr<IMMDevice> device;
      ComPtr<IPropertyStore> store;
      LPWSTR id = nullptr;
      if (FAILED(collection->Item(i, &device)) ||
          FAILED(device->OpenPropertyStore(STGM_READ, &store)) ||
          FAILED(device->GetId(&id)))
        continue;
      std::wstring endpoint = id;
      CoTaskMemFree(id);

      std::wstring connection = ReadString(store.Get(), PKEY_Device_DeviceDesc);
      std::wstring adapter =
          ReadString(store.Get(), PKEY_DeviceInterface_FriendlyName);
      std::wstring guid = endpoint.substr(endpoint.rfind(L'{'));

      AudioDevice entry;
      entry.name = adapter.empty() ? connection : connection + L" " + adapter;
      entry.apoName = ToUtf8(entry.name + L" " + guid);
      devices.push_back(std::move(entry));
    }
  }

  if (SUCCEEDED(init))
    CoUninitialize();
  return devices;
}

bool SameDevice(const std::string &a, const std::string &b) {
  std::string ga = Guid(a);
  return ga.empty() ? a == b : ga == Guid(b);
}

}
