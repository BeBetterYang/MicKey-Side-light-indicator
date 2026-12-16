#pragma once
#include "platform.h"

constexpr UINT audioMsg=WM_APP+10;
struct Listener final : IMMNotificationClient, IAudioEndpointVolumeCallback {
    LONG refs=1;
    volatile LONG queued=0,rebind=0,prev=-1;
    HWND window;
    static void* operator new(size_t n) noexcept {return HeapAlloc(GetProcessHeap(),0,n);}
    static void operator delete(void* p) noexcept {HeapFree(GetProcessHeap(),0,p);}
    explicit Listener(HWND w):window(w){}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** result) override {
        if(!result)return E_POINTER;
        *result=nullptr;
        if(iid==__uuidof(IUnknown)||iid==__uuidof(IMMNotificationClient))*result=static_cast<IMMNotificationClient*>(this);
        else if(iid==__uuidof(IAudioEndpointVolumeCallback))*result=static_cast<IAudioEndpointVolumeCallback*>(this);
        else return E_NOINTERFACE;
        AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return InterlockedIncrement(&refs);}
    ULONG STDMETHODCALLTYPE Release() override{
        LONG n=InterlockedDecrement(&refs);if(!n)delete this;return n;
    }
    void queue(bool again){
        if(again)InterlockedExchange(&rebind,1);
        if(!InterlockedExchange(&queued,1)&&!PostMessageW(window,audioMsg,0,0)) InterlockedExchange(&queued,0);
    }
    HRESULT STDMETHODCALLTYPE OnNotify(PAUDIO_VOLUME_NOTIFICATION_DATA v) override{
        if(v && InterlockedExchange(&prev,!!v->bMuted)!=!!v->bMuted)queue(false);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow f,ERole r,LPCWSTR) override{
        if(f==eCapture&&r==eCommunications)queue(true);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override{queue(true);return S_OK;}
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override{queue(true);return S_OK;}
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR,DWORD) override{queue(true);return S_OK;}
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR,const PROPERTYKEY) override{return S_OK;}
};
struct Mic {
    IMMDeviceEnumerator* devices{};
    IAudioEndpointVolume* volume{};
    Listener* sink{};
    unsigned reads=0;
    void drop(){
        if(volume){volume->UnregisterControlChangeNotify(sink);volume->Release();volume=nullptr;}
    }
    void clear(){
        drop();
        if(devices){devices->UnregisterEndpointNotificationCallback(sink);devices->Release();devices=nullptr;}
    }
    void close(){clear();if(sink){sink->Release();sink=nullptr;}}
    bool bind(){
        if(volume)return true;
        if(!devices){
            if(FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&devices))))return false;
            if(FAILED(devices->RegisterEndpointNotificationCallback(sink))){devices->Release();devices=nullptr;return false;}
        }
        IMMDevice* d=nullptr;
        if(FAILED(devices->GetDefaultAudioEndpoint(eCapture,eCommunications,&d)))return false;
        HRESULT h=d->Activate(__uuidof(IAudioEndpointVolume),CLSCTX_ALL,nullptr,(void**)&volume);
        d->Release();
        if(FAILED(h))return false;
        if(FAILED(volume->RegisterControlChangeNotify(sink))){volume->Release();volume=nullptr;return false;}
        return true;
    }
    int read(bool toggle=false){
        ++reads;
        BOOL muted=FALSE;
        if(!bind()||FAILED(volume->GetMute(&muted))) {clear();return -1;}
        if(toggle && (FAILED(volume->SetMute(!muted,nullptr))||FAILED(volume->GetMute(&muted)))){clear();return -1;}
        InterlockedExchange(&sink->prev,!!muted);
        return !!muted;
    }
};
