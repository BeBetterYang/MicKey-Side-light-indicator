#pragma once
#include "playback.h"
#include "dialogs.h"

// Exercise the actual Win32 control without displaying a window or changing
// the user's audio configuration. Re-open with the simulated saved values.
inline bool checkPicker(HINSTANCE module){
    RECT other{-1920,-60,0,1020};
    POINT pos=Dialogs::corner(other,400,180,16);
    if(pos.x!=-416||pos.y!=824)return false;
    RECT tiny{10,20,210,110};
    pos=Dialogs::corner(tiny,400,180,16);
    if(pos.x!=10||pos.y!=20||!Dialogs::initList())return false;
    static int writes;
    static bool saved[3];
    writes=0;saved[0]=saved[1]=true;saved[2]=false;
    wchar_t a[]=L"a",b[]=L"b",c[]=L"c";
    Playback::Output rows[]={{a,L"Monitor",true},{b,L"Speaker",true},{c,L"USB & HDMI",false}};
    Dialogs::Picker picker{rows,3,b,{0,0},[](LPCWSTR id,bool enable){
        if(*id==L'c')return false;
        ++writes;saved[*id-L'a']=enable;return true;
    }};
    auto open=[&](){
        picker.ready=false;
        return CreateDialogParamW(module,MAKEINTRESOURCEW(7),nullptr,Dialogs::Picker::proc,
                                  reinterpret_cast<LPARAM>(&picker));
    };
    HWND dlg=open();
    if(!dlg)return false;
    auto list=GetDlgItem(dlg,201);
    bool ok=picker.ready&&writes==0&&ListView_GetItemCount(list)==3;
    ListView_SetCheckState(list,0,FALSE);
    ListView_SetCheckState(list,1,FALSE);
    ok=ok&&writes==2&&!saved[0]&&!saved[1]&&IsWindow(dlg);
    ListView_SetCheckState(list,0,TRUE);
    ListView_SetCheckState(list,2,TRUE);
    ok=ok&&writes==3&&saved[0]&&!saved[1]&&!ListView_GetCheckState(list,2)&&IsWindow(dlg);
    DestroyWindow(dlg);
    for(int i=0;i<3;++i)rows[i].included=saved[i];
    dlg=open();
    if(!dlg)return false;
    list=GetDlgItem(dlg,201);
    ok=ok&&writes==3&&ListView_GetCheckState(list,0)&&!ListView_GetCheckState(list,1);
    DestroyWindow(dlg);
    return ok;
}

inline bool checkPlayback(){
    using namespace Playback;
    wchar_t a[]=L"a",b[]=L"b",c[]=L"c";
    Output list[]={{c,L"USB",true},{a,L"HDMI",true},{b,L"USB",false}};
    qsort(list,3,sizeof(Output),compare);
    if(!same(list[0].id,a)||!same(list[1].id,b)||!same(list[2].id,c))return false;
    if(next(list,3,a)!=2||next(list,3,b)!=2||next(list,3,c)!=0)return false;
    if(next(list,3,nullptr)!=0||next(list,3,L"offline")!=0||next(nullptr,0,a)!=-1)return false;
    list[0].included=false;
    if(next(list,3,c)!=2)return false;
    list[2].included=false;
    if(next(list,3,c)!=-1)return false;
    struct TestPolicy {
        LPCWSTR roles[3]={L"a",L"b",L"c"};
        int calls=0,fail=0;
        bool set(LPCWSTR id,ERole role){
            if(++calls==fail)return false;
            roles[role]=id;return true;
        }
    };
    for(int failure=0;failure<=2;++failure){
        TestPolicy io;io.fail=failure;
        if(Playback::select(io,a,b,L"d")!=(failure==0))return false;
        if(!same(io.roles[eConsole],failure?a:L"d")||!same(io.roles[eMultimedia],failure?b:L"d"))return false;
        if(!same(io.roles[eCommunications],c))return false;
    }
    TestPolicy io;
    return Playback::select(io,a,a,a)&&io.calls==0;
}
struct Mock {
    BYTE params[7]={0,3,4,8,255,255,255},last[65]{};
    int sets=0,n=0;
    bool reject=false,wrongId=false,wrongVersion=false,driver=false,stale=false;
    bool read(BYTE op,BYTE* out){
        ZeroMemory(out,65);out[1]=op;
        if(op==0x8f){out[2]=wrongId?0x55:0x54;out[3]=7;}
        else if(op==0x80){out[2]=wrongVersion?1:2;out[3]=1;}
        else if(op==0x88)memcpy(out+2,params,7);
        else return false;
        return true;
    }
    bool send(BYTE* msg,int length){
        ++sets;memcpy(last,msg,length);n=length;
        if(length==65&&!stale)memcpy(params,msg+2,7);
        return !reject;
    }
    bool busy(){return driver;}
    void delay(int){}
};
int checkProtocol(HINSTANCE module){
    if(!checkPicker(module))return 42;
    puts("PASS: multi-select, save, reopen, failed write, dialog placement");
    if(!checkPlayback())return 41;
    puts("PASS: playback order, wrap, exclusion, offline, single/empty list, roles, rollback");
    using namespace Lights;
    Mock a,f;
    if(!setFE(f,true)||f.n!=6||memcmp(f.last,"\x05\xa6\x01\x52\x4c\x01",6))return 21;
    if(!setFE(f,false)||memcmp(f.last,"\x05\xa6\x00\x52\x4c\x01",6))return 22;
    if(!setAL(a,true)||a.n!=65||memcmp(a.last,"\x00\x08\x01\x03\x04\x07\xff\x00\x00",9))return 23;
    BYTE sum=0;for(BYTE v:a.last)sum+=v;
    if(sum!=255)return 24;
    for(int i=0;i<100;i++)if(!setAL(a,true)||a.sets!=1)return 25;
    if(!setAL(a,false)||a.sets!=2||a.params[0]!=0)return 26;
    for(int i=0;i<6;i++){
        Mock io;
        io.wrongId=i==0;io.wrongVersion=i==1;io.driver=i==2;
        if(i==3)io.params[0]=0xff;
        io.reject=i==4;io.stale=i==5;
        if(setAL(io,true)||io.sets!=(i>=4?1:0))return 27;
    }
    HIDP_CAPS c{}; c.UsagePage=0xff00;c.FeatureReportByteLength=6;
    if(!matches(FE,c)||matches(AL,c))return 28;
    c.UsagePage=0xffff;c.FeatureReportByteLength=65;c.Usage=2;
    if(matches(FE,c)||!matches(AL,c))return 29;
    c.Usage=1;
    if(matches(AL,c))return 30;
    Device same{};same.add(al);same.add(al);
    if(apply(same,AL,true))return 31;
    Settings demo;
    demo.decode("{\"Hotkey\":\"Alt\\u002BShift\\u002BF8\",\"VoiceEnabled\":false}");
    if(demo.voice||demo.combo.vk!=VK_F8||demo.combo.mods!=(MOD_SHIFT|MOD_ALT))return 32;
    Combo parsed{};
    if(parse(L"Ins",parsed)||parse(L"Ctrl+Ins",parsed)||parse(L"Shift+Insert",parsed))return 70;
    demo.decode("{\"Hotkey\":\"Ctrl\\u002BIns\"}");
    if(demo.combo.vk!='Q'||demo.combo.mods!=MOD_CONTROL||demo.voice)return 71;
    for(UINT mods=0;mods<16;mods++){
        auto data=MAKELPARAM(mods,VK_INSERT);
        if(resolveHotkey({mods,VK_INSERT},micKeyId,data)!=HotkeyAction::None)return 72;
        if(resolveHotkey(demo.combo,outputKeyId,data)!=(mods?HotkeyAction::None:HotkeyAction::Playback))return 73;
    }
    auto ctrlQ=MAKELPARAM(MOD_CONTROL|MOD_NOREPEAT,'Q');
    if(resolveHotkey(demo.combo,micKeyId,ctrlQ)!=HotkeyAction::Microphone||
       resolveHotkey(demo.combo,outputKeyId,ctrlQ)!=HotkeyAction::None||
       resolveHotkey(demo.combo,micKeyId,MAKELPARAM(0,'Q'))!=HotkeyAction::None)return 74;
    if(!FindResourceW(module,MAKEINTRESOURCEW(6),RT_DIALOG))return 33;
    for(int i=1;i<=3;i++)if(!LoadIconW(module,MAKEINTRESOURCEW(i)))return 34;
    for(int i=4;i<=5;i++)if(!FindResourceW(module,MAKEINTRESOURCEW(i),L"WAVE"))return 35;
    Listener* listener=new Listener(nullptr);
    AUDIO_VOLUME_NOTIFICATION_DATA event{};
    listener->prev=0;
    listener->OnNotify(&event);
    if(listener->queued)return 36;
    event.bMuted=TRUE;listener->OnNotify(&event);
    if(!listener->queued||listener->prev!=1)return 37;
    listener->queued=0;listener->OnNotify(&event);
    if(listener->queued)return 38;
    listener->OnDefaultDeviceChanged(eCapture,eCommunications,L"test");
    if(!listener->rebind||!listener->queued)return 39;
    listener->Release();
    puts("PASS: AL75/FE75, readback, duplicate targets, error paths, settings, resources, callback filtering");
    return 0;
}
int probe(){
    Mic m; m.sink=new Listener(nullptr);
    int actual=m.read();
    Lights::Bus bus{};
    bool found=bus.discover();
    bool valid=found&&Lights::apply(bus.d[Lights::AL],Lights::AL,false,true);
    printf("CoreAudio mute=%d AL=%u FE=%u probeOk=%d\n",actual,bus.d[0].count,bus.d[1].count,valid);
    m.close();
    return actual<0||!valid?40:0;
}
