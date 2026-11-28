#include "app/App.h"

namespace
{

  class DeviceWatcher : public IMMNotificationClient
  {
  public:
    explicit DeviceWatcher(HWND hwnd) : hwnd_(hwnd) {}
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override
    {
      ULONG refs = --refs_;
      if (refs == 0)
        delete this;
      return refs;
    }
    void Stop() { hwnd_ = nullptr; }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **out) override
    {
      if (iid == __uuidof(IUnknown) || iid == __uuidof(IMMNotificationClient)) {
        *out = static_cast<IMMNotificationClient *>(this);
        AddRef();
        return S_OK;
      }
      *out = nullptr;
      return E_NOINTERFACE;
    }
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole role,
                                                     LPCWSTR) override
    {
      if (flow == eRender && role == eConsole)
        Post();
      return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override
    {
      Post();
      return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR,
                                                     const PROPERTYKEY) override
    {
      return S_OK;
    }

  private:
    void Post()
    {
      if (HWND hwnd = hwnd_)
        PostMessageW(hwnd, kDevicesChanged, 0, 0);
    }
    std::atomic<HWND> hwnd_;
    std::atomic<ULONG> refs_{1};
  };

  Microsoft::WRL::ComPtr<IMMDeviceEnumerator> g_deviceEnumerator;
  DeviceWatcher *g_deviceWatcher = nullptr;

}

void WatchDevices(HWND hwnd)
{
  if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                              IID_PPV_ARGS(&g_deviceEnumerator))))
    return;
  g_deviceWatcher = new DeviceWatcher(hwnd);
  g_deviceEnumerator->RegisterEndpointNotificationCallback(g_deviceWatcher);
}

void StopWatchingDevices()
{
  if (g_deviceWatcher) {
    g_deviceWatcher->Stop();
    if (g_deviceEnumerator)
      g_deviceEnumerator->UnregisterEndpointNotificationCallback(
          g_deviceWatcher);
    g_deviceWatcher->Release();
    g_deviceWatcher = nullptr;
  }
  g_deviceEnumerator.Reset();
}
