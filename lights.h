#pragma once
#include "platform.h"

// One HID enumeration per topology change. Never open the ordinary keyboard interface.
namespace Lights {
enum Model { AL, FE, Other };
constexpr wchar_t al[]=LR"(\\?\hid#vid_3151&pid_4015&mi_02)";
constexpr wchar_t fe[]=LR"(\\?\hid#vid_258a&pid_00fc&)";
Model identify(const wchar_t* p,size_t n) {
    if(n>=ARRAYSIZE(al)-1 && !_wcsnicmp(p,al,ARRAYSIZE(al)-1)) return AL;
    if(n>=ARRAYSIZE(fe)-1 && !_wcsnicmp(p,fe,ARRAYSIZE(fe)-1)) return FE;
    return Other;
}
struct File {
    HANDLE h;
    File(const wchar_t* path,DWORD access=GENERIC_READ|GENERIC_WRITE):
        h(CreateFileW(path,access,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr)) {}
    ~File(){if(h!=INVALID_HANDLE_VALUE) CloseHandle(h);}
    File(const File&)=delete;
    bool valid() const {return h!=INVALID_HANDLE_VALUE;}
};
bool matches(Model m,const HIDP_CAPS& c){
    if(m==AL)return c.UsagePage==0xffff && c.Usage==2 && c.FeatureReportByteLength==65;
    return m==FE && c.UsagePage==0xff00 && c.FeatureReportByteLength==6;
}
struct Device {
    wchar_t path[1024]{};
    unsigned count=0;
    void add(const wchar_t* s) { if(++count==1) StringCchCopyW(path,ARRAYSIZE(path),s); }
};
struct Bus {
    Device d[2];
    bool discover(){
        d[AL]={}; d[FE]={};
        GUID hid; HidD_GetHidGuid(&hid);
        auto set=SetupDiGetClassDevsW(&hid,nullptr,nullptr,DIGCF_PRESENT|DIGCF_DEVICEINTERFACE);
        if(set==INVALID_HANDLE_VALUE)return false;
        bool ok=false;
        for(DWORD i=0;;++i){
            SP_DEVICE_INTERFACE_DATA info{};
            info.cbSize=sizeof(info);
            if(!SetupDiEnumDeviceInterfaces(set,nullptr,&hid,i,&info)){
                ok=GetLastError()==ERROR_NO_MORE_ITEMS; break;
            }
            alignas(SP_DEVICE_INTERFACE_DETAIL_DATA_W) BYTE buf[2048]{};
            auto detail=reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(buf);
            detail->cbSize=sizeof(*detail);
            if(!SetupDiGetDeviceInterfaceDetailW(set,&info,detail,sizeof(buf),nullptr,nullptr)) continue;
            const auto p=detail->DevicePath;
            auto m=identify(p,wcslen(p));
            if(m==Other)continue;
            File f(p,0);
            PHIDP_PREPARSED_DATA pd=nullptr;
            if(!f.valid()||!HidD_GetPreparsedData(f.h,&pd))continue;
            HIDP_CAPS caps{};
            auto status=HidP_GetCaps(pd,&caps);
            HidD_FreePreparsedData(pd);
            if(status==HIDP_STATUS_SUCCESS&&matches(m,caps))d[m].add(p);
        }
        SetupDiDestroyDeviceInfoList(set);
        if(!ok){d[AL]={}; d[FE]={};}
        return ok;
    }
};
bool conflict(){
    auto list=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(list==INVALID_HANDLE_VALUE)return true;
    PROCESSENTRY32W p{}; p.dwSize=sizeof(p);
    bool found=false;
    if(Process32FirstW(list,&p)) do{
        if(!_wcsicmp(p.szExeFile,L"YUNZII Driver.exe")||!_wcsicmp(p.szExeFile,L"royuan_tool.exe")){found=true;break;}
    }while(Process32NextW(list,&p));
    CloseHandle(list);
    return found;
}
struct Lock {
    HANDLE h=CreateMutexW(nullptr,FALSE,L"Local\\AL75ProLogoControlV1");
    DWORD result=h?WaitForSingleObject(h,3000):WAIT_FAILED;
    bool ok(){return result==WAIT_OBJECT_0||result==WAIT_ABANDONED;}
    ~Lock(){if(ok()) ReleaseMutex(h); if(h) CloseHandle(h);}
};
struct RealIO {
    File file;
    explicit RealIO(const wchar_t* path):file(path){}
    bool send(BYTE* b,int n){return !!HidD_SetFeature(file.h,b,n);}
    bool read(BYTE op,BYTE* out){
        if(op!=0x8f&&op!=0x80&&op!=0x88)return false;
        for(int attempt=0;attempt<3;attempt++){
            BYTE q[65]{}; q[1]=op; q[8]=255-op;
            if(attempt)Sleep(attempt==1?350:900);
            if(!send(q,65)){if(GetLastError()!=31)return false;continue;}
            for(int poll=1;poll<=3;poll++){
                Sleep(8*poll);
                ZeroMemory(out,65);
                if(!HidD_GetFeature(file.h,out,65)){if(GetLastError()!=31)return false;break;}
                if(out[0]==0&&out[1]==op)return true;
            }
        }
        return false;
    }
    bool busy(){return conflict();}
    void delay(int ms){Sleep(ms);}
};
bool paramsOK(const BYTE* v){
    return (v[0]<=5||v[0]==16||v[0]==17||v[0]==18||v[0]==20||v[0]==21||v[0]==22)
        &&v[1]<=4&&v[2]<=4;
}
template<class IO> bool setFE(IO& io,bool mute){
    BYTE msg[]={5,0xa6,BYTE(mute),0x52,0x4c,1};
    return io.send(msg,sizeof(msg));
}
template<class IO> bool setAL(IO& io,bool mute,bool probe=false){
    BYTE rx[65]{},msg[65]{};
    if(!io.read(0x8f,rx)||memcmp(rx+2,"\x54\x07\x00\x00",4))return false;
    if(!io.read(0x80,rx)||rx[2]!=2||rx[3]!=1)return false;
    if(!io.read(0x88,rx)||!paramsOK(rx+2))return false;
    if(probe)return true;
    msg[1]=8;
    memcpy(msg+2,rx+2,7);
    msg[2]=mute?1:0;
    if(mute){msg[4]=4; msg[5]=(msg[5]&0xf0)|7; msg[6]=255; msg[7]=msg[8]=0;}
    if(!memcmp(rx+2,msg+2,7))return true;
    msg[9]=255;
    for(int i=1;i<=8;++i)msg[9]-=msg[i];
    if(io.busy()||!io.send(msg,65))return false;
    // Retain V102 compatibility. Never repeat a failed setting write.
    for(int i=0;i<2;i++){
        io.delay(i?500:800);
        if(io.read(0x88,rx)&&!memcmp(rx+2,msg+2,7))return true;
    }
    return false;
}
bool apply(const Device& d,Model model,bool mute,bool probe=false){
    if(d.count!=1)return d.count==0;
    if(model==FE){
        if(probe)return true;
        RealIO io(d.path);
        return io.file.valid()&&setFE(io,mute);
    }
    Lock guard;
    if(!guard.ok())return false;
    RealIO io(d.path);
    return io.file.valid()&&setAL(io,mute,probe);
}
constexpr UINT resultMsg=WM_APP+12;
constexpr LONG dark=0,red=1,refresh=2,stop=4,unknown=8;
struct Worker {
    HWND window{};
    HANDLE wake{},thread{};
    volatile LONG pending=-1;
    volatile LONG discovery=1;
    volatile LONG scans=0,updates=0;
    bool begin(HWND w){
        window=w;wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        if(wake)thread=CreateThread(nullptr,0,run,this,0,nullptr);
        return thread!=nullptr;
    }
    void submit(LONG mode){
        if(mode&refresh)InterlockedExchange(&discovery,1);
        InterlockedExchange(&pending,mode);
        SetEvent(wake);
    }
    static DWORD WINAPI run(void* ctx){
        auto w=static_cast<Worker*>(ctx);
        Bus bus{};
        for(;;){
            WaitForSingleObject(w->wake,INFINITE);
            LONG mode=InterlockedExchange(&w->pending,-1);
            if(mode<0)continue;
            bool rescan=InterlockedExchange(&w->discovery,0)!=0;
            unsigned failures=0;
            if(rescan){InterlockedIncrement(&w->scans);if(!bus.discover())failures=4;}
            if(!(mode&unknown)){
                InterlockedIncrement(&w->updates);
                if(!apply(bus.d[FE],FE,mode&red))failures|=2;
                if(!apply(bus.d[AL],AL,mode&red))failures|=1;
            }
            if(mode&stop)break;
            if(failures)InterlockedExchange(&w->discovery,1);
            PostMessageW(w->window,resultMsg,failures,(bus.d[AL].count==1?1:0)|(bus.d[FE].count==1?2:0));
        }
        return 0;
    }
    void finish(){
        if(thread){
            submit(stop);
            if(WaitForSingleObject(thread,6000)!=WAIT_OBJECT_0)return;
            CloseHandle(thread);
        }
        if(wake)CloseHandle(wake);
    }
};
}
