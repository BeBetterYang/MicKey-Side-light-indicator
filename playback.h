#pragma once
#include "platform.h"
#include <propsys.h>
#include <stdlib.h>

// Only render endpoints are ever passed to PolicyConfig. Keep all COM objects
// local to one menu opening or key press; no playback listener or timer.
namespace Playback {
constexpr wchar_t skippedKey[]=L"Software\\MicScrollLockLed\\PlaybackSkipped";
constexpr UINT firstItem=1000;
constexpr PROPERTYKEY friendlyName={{0xa45c254e,0xdf1c,0x4efd,{0x80,0x20,0x67,0xd1,0x46,0xa8,0x50,0xe0}},14};
constexpr GUID policyClass={0x870af99c,0x171d,0x4f9e,{0xaf,0x0d,0xe6,0x3d,0xf4,0x0c,0x2b,0xc9}};
constexpr GUID policyId={0xf8679f50,0x850a,0x41cf,{0x9c,0x72,0x43,0x0f,0x29,0x02,0x90,0xc8}};

// Undocumented x64 Windows COM ABI. Ten unused slots precede SetDefaultEndpoint.
// Never invoke those slots. If this interface isn't present, show an error.
struct Policy : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE unused0()=0;
    virtual HRESULT STDMETHODCALLTYPE unused1()=0;
    virtual HRESULT STDMETHODCALLTYPE unused2()=0;
    virtual HRESULT STDMETHODCALLTYPE unused3()=0;
    virtual HRESULT STDMETHODCALLTYPE unused4()=0;
    virtual HRESULT STDMETHODCALLTYPE unused5()=0;
    virtual HRESULT STDMETHODCALLTYPE unused6()=0;
    virtual HRESULT STDMETHODCALLTYPE unused7()=0;
    virtual HRESULT STDMETHODCALLTYPE unused8()=0;
    virtual HRESULT STDMETHODCALLTYPE unused9()=0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(LPCWSTR,ERole)=0;
};

struct Output {
    LPWSTR id;
    wchar_t name[256];
    bool included;
};
inline bool same(LPCWSTR a,LPCWSTR b){return a&&b&&_wcsicmp(a,b)==0;}
inline int compare(const void* left,const void* right){
    auto a=static_cast<const Output*>(left), b=static_cast<const Output*>(right);
    int order=CompareStringOrdinal(a->name,-1,b->name,-1,TRUE);
    return order==CSTR_EQUAL?_wcsicmp(a->id,b->id):order-CSTR_EQUAL;
}
inline int next(const Output* items,int count,LPCWSTR current){
    if(!count)return -1;
    int start=0;
    for(int i=0;i<count;++i)if(same(items[i].id,current)){start=i+1;break;}
    for(int i=0;i<count;++i){
        int pos=(start+i)%count;
        if(items[pos].included)return pos;
    }
    return -1;
}
inline bool included(LPCWSTR id){
    DWORD value=0,n=sizeof(value);
    return RegGetValueW(HKEY_CURRENT_USER,skippedKey,id,RRF_RT_REG_DWORD,nullptr,&value,&n)!=ERROR_SUCCESS||!value;
}
inline bool toggle(const Output& d){
    if(!d.included){
        auto err=RegDeleteKeyValueW(HKEY_CURRENT_USER,skippedKey,d.id);
        return err==ERROR_SUCCESS||err==ERROR_FILE_NOT_FOUND;
    }
    DWORD skip=1;
    return RegSetKeyValueW(HKEY_CURRENT_USER,skippedKey,d.id,REG_DWORD,&skip,sizeof(skip))==ERROR_SUCCESS;
}
inline LPWSTR defaultId(IMMDeviceEnumerator* devices,ERole role){
    IMMDevice* d=nullptr;
    LPWSTR id=nullptr;
    if(devices&&SUCCEEDED(devices->GetDefaultAudioEndpoint(eRender,role,&d))){
        d->GetId(&id);
        d->Release();
    }
    return id;
}
struct List {
    IMMDeviceEnumerator* devices=nullptr;
    Output* items=nullptr;
    int count=0;
    LPWSTR multimedia=nullptr,console=nullptr;
    List()=default;
    List(const List&)=delete;
    List& operator=(const List&)=delete;
    ~List(){
        for(int i=0;i<count;++i)CoTaskMemFree(items[i].id);
        if(items)HeapFree(GetProcessHeap(),0,items);
        CoTaskMemFree(multimedia);
        CoTaskMemFree(console);
        if(devices)devices->Release();
    }
    void add(IMMDevice* d){
        auto& dest=items[count];
        if(FAILED(d->GetId(&dest.id))||!dest.id)return;
        IPropertyStore* props=nullptr;
        if(SUCCEEDED(d->OpenPropertyStore(STGM_READ,&props))){
            PROPVARIANT value{};
            if(SUCCEEDED(props->GetValue(friendlyName,&value))&&value.vt==VT_LPWSTR&&value.pwszVal)
                StringCchCopyW(dest.name,ARRAYSIZE(dest.name),value.pwszVal);
            PropVariantClear(&value);
            props->Release();
        }
        if(!dest.name[0])StringCchCopyW(dest.name,ARRAYSIZE(dest.name),dest.id);
        dest.included=included(dest.id);
        ++count;
    }
    bool load(){
        if(devices||FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&devices))))return false;
        IMMDeviceCollection* list=nullptr;
        if(FAILED(devices->EnumAudioEndpoints(eRender,DEVICE_STATE_ACTIVE,&list)))return false;
        UINT n=0;
        bool ok=SUCCEEDED(list->GetCount(&n))&&n<65536-firstItem;
        if(ok&&n){
            items=(Output*)HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,n*sizeof(Output));
            ok=items!=nullptr;
            for(UINT i=0;ok&&i<n;++i){
                IMMDevice* d=nullptr;
                if(SUCCEEDED(list->Item(i,&d))){add(d);d->Release();}
            }
        }
        list->Release();
        if(count>1)qsort(items,count,sizeof(Output),compare);
        multimedia=defaultId(devices,eMultimedia);
        console=defaultId(devices,eConsole);
        return ok;
    }
    LPCWSTR current() const {return multimedia?multimedia:console;}
    void menu(HMENU sub) const {
        if(!count)AppendMenuW(sub,MF_GRAYED,0,L"未找到可用播放设备");
        for(int i=0;i<count;i++){
            const auto& d=items[i];
            wchar_t title[550]{};size_t j=0;
            for(auto p=d.name;*p;++p){
                if(*p=='&')title[j++]='&';
                title[j++]=*p;
            }
            if(same(d.id,current()))StringCchCatW(title,ARRAYSIZE(title),L"  （当前）");
            AppendMenuW(sub,d.included?MF_CHECKED:0,firstItem+i,title);
        }
    }
};

// If the second role fails, restore any role we already changed.
template<class Setter> bool select(Setter& setter,LPCWSTR beforeConsole,LPCWSTR beforeMedia,LPCWSTR target){
    if(!target)return false;
    bool changeConsole=!same(beforeConsole,target);
    bool changeMedia=!same(beforeMedia,target);
    if(changeConsole&&!setter.set(target,eConsole))return false;
    if(changeMedia&&!setter.set(target,eMultimedia)){
        if(changeConsole&&beforeConsole)setter.set(beforeConsole,eConsole);
        return false;
    }
    return true;
}
struct System {
    Policy* policy;
    bool set(LPCWSTR id,ERole role){
        return SUCCEEDED(policy->SetDefaultEndpoint(id,role));
    }
};
inline bool cycle(wchar_t (&label)[320]){
    List list;
    if(!list.load()){StringCchCopyW(label,320,L"无法读取播放设备");return false;}
    int index=next(list.items,list.count,list.current());
    if(index<0){
        StringCchCopyW(label,320,list.count?L"请在托盘菜单中勾选播放设备":L"没有可用的播放设备");
        return false;
    }
    const Output& target=list.items[index];
    if(same(list.console,target.id)&&same(list.multimedia,target.id)){
        StringCchPrintfW(label,320,L"仅有一个可选设备 · %s",target.name);
        return true;
    }
    System audio{};
    if(FAILED(CoCreateInstance(policyClass,nullptr,CLSCTX_ALL,policyId,(void**)&audio.policy))){
        StringCchCopyW(label,320,L"当前系统不支持切换播放设备");
        return false;
    }
    bool ok=select(audio,list.console,list.multimedia,target.id);
    audio.policy->Release();
    if(!ok){StringCchCopyW(label,320,L"切换失败，请检查 Windows 声音设置");return false;}
    StringCchCopyW(label,320,target.name);
    return true;
}
}
