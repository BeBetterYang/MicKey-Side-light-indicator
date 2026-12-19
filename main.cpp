#include "audio.h"
#include "lights.h"
#include "settings.h"
#include "playback.h"
#include "output_tip.h"
#include "dialogs.h"
#include "checks.h"

namespace {
constexpr UINT trayMsg=WM_APP+1,keyMsg=WM_APP+2;
enum Timer:UINT_PTR{Coalesce=1,Hotplug,Recover,EndTest};
enum Action:UINT {Toggle=1,Shortcut,Sync,Voice,Startup,Quit,NextOutput,ChooseOutputs};
HWND window{},editor{};
HINSTANCE inst{};
HHOOK keys{};
HDEVNOTIFY hidEvents{};
UINT taskbarRestart{};
Settings cfg;
Combo candidate{};
Mic mic;
Lights::Worker lamps;
NOTIFYICONDATAW icon{};
HICON green{},redIcon{},neutral{};
int state=-2;
LPARAM attached=0;
bool registered=false,outputRegistered=false,pressedMain=false,closing=false,forceNext=false;
bool swallowInsert=false,insertWithModifier=false;
bool testRun=false;
ULONGLONG previous=0;

void balloon(const wchar_t* text){
    if(testRun||closing)return;
    icon.uFlags=NIF_INFO;
    icon.dwInfoFlags=NIIF_WARNING;
    StringCchCopyW(icon.szInfoTitle,ARRAYSIZE(icon.szInfoTitle),L"MicKey");
    StringCchCopyW(icon.szInfo,ARRAYSIZE(icon.szInfo),text);
    Shell_NotifyIconW(NIM_MODIFY,&icon);
}
void refreshIcon(bool add){
    icon.uFlags=NIF_ICON|NIF_TIP|NIF_MESSAGE;
    icon.hIcon=state<0?neutral:(state?redIcon:green);
    StringCchCopyW(icon.szTip,ARRAYSIZE(icon.szTip),state<0?L"MicKey · 默认通信麦克风不可用":state?L"MicKey · 麦克风已静音":L"MicKey · 麦克风已开启");
    Shell_NotifyIconW(add?NIM_ADD:NIM_MODIFY,&icon);
}
void update(bool force=false,bool toggle=false){
    if(closing)return;
    int actual=mic.read(toggle);
    if(actual<0){
        SetTimer(window,Recover,5000,nullptr);
        if(state!=-1)balloon(L"未能读取默认通信麦克风，将自动重试。");
    }else KillTimer(window,Recover);
    if(toggle && actual>=0 && cfg.voice)
        PlaySoundW(MAKEINTRESOURCEW(actual?5:4),inst,SND_RESOURCE|SND_ASYNC|SND_NODEFAULT);
    forceNext|=force;
    if(actual!=state||force){
        state=actual;
        refreshIcon(false);
        SetTimer(window,Coalesce,35,nullptr);
    }
}
UINT modifiers(){
    return ((GetAsyncKeyState(VK_CONTROL)&0x8000)?MOD_CONTROL:0)|
           ((GetAsyncKeyState(VK_MENU)&0x8000)?MOD_ALT:0)|
           ((GetAsyncKeyState(VK_SHIFT)&0x8000)?MOD_SHIFT:0)|
           (((GetAsyncKeyState(VK_LWIN)|GetAsyncKeyState(VK_RWIN))&0x8000)?MOD_WIN:0);
}
LRESULT CALLBACK onKey(int code,WPARAM event,LPARAM data){
    if(code==HC_ACTION&&!closing){
        auto key=reinterpret_cast<KBDLLHOOKSTRUCT*>(data);
        UINT vk=key->vkCode;
        if(!(key->flags&LLKHF_INJECTED)){
            bool up=!!(key->flags&LLKHF_UP);
            if(vk==VK_INSERT&&swallowInsert){
                if(up)swallowInsert=false;
                return 1;
            }
            if(vk==VK_INSERT&&up)insertWithModifier=false;
            if(editor){
                if(!up&&GetForegroundWindow()==editor&&vk!=VK_ESCAPE)
                    PostMessageW(editor,keyMsg,vk,modifiers());
            }else if(vk==VK_INSERT){
                if(!up&&!outputRegistered&&!insertWithModifier){
                    if(!modifiers()){
                        swallowInsert=true;
                        PostMessageW(window,keyMsg,outputKeyId,MAKELPARAM(0,vk));
                        return 1;
                    }
                    insertWithModifier=true;
                }
            }else if(vk==cfg.combo.vk){
                if(up)pressedMain=false;
                else if(!pressedMain&&cfg.combo.mods==modifiers()){
                    pressedMain=true;
                    PostMessageW(window,keyMsg,micKeyId,MAKELPARAM(cfg.combo.mods,vk));
                }
            }
        }
    }
    return CallNextHookEx(keys,code,event,data);
}
void hotkey(bool enable){
    if(registered){UnregisterHotKey(window,micKeyId);registered=false;}
    if(outputRegistered){UnregisterHotKey(window,outputKeyId);outputRegistered=false;}
    if(enable){
        registered=cfg.combo.vk!=VK_INSERT&&RegisterHotKey(window,micKeyId,cfg.combo.mods|MOD_NOREPEAT,cfg.combo.vk)!=FALSE;
        outputRegistered=RegisterHotKey(window,outputKeyId,MOD_NOREPEAT,VK_INSERT)!=FALSE;
        if(!registered&&!keys)balloon(L"快捷键注册失败，请重新设置。");
        else if(!outputRegistered&&!keys)balloon(L"Insert 注册失败，请从托盘切换播放设备。");
    }
    insertWithModifier=pressedMain=false;
}
INT_PTR CALLBACK edit(HWND dlg,UINT msg,WPARAM wp,LPARAM lp){
    wchar_t label[80]{};
    switch(msg){
    case WM_INITDIALOG:
        editor=dlg;candidate=cfg.combo;
        Dialogs::place(dlg,*reinterpret_cast<const POINT*>(lp));
        describe(candidate,label);
        SetDlgItemTextW(dlg,101,label);
        SetWindowTextW(dlg,L"MicKey · 设置快捷键");
        return TRUE;
    case keyMsg:{
        wchar_t name[24]{};
        if(wp==VK_INSERT){
            SetDlgItemTextW(dlg,101,L"Ins 已保留用于切换播放设备");
            EnableWindow(GetDlgItem(dlg,IDOK),FALSE);
        }else if((lp&(MOD_CONTROL|MOD_ALT|MOD_SHIFT))&&keyText((UINT)wp,name)){
            candidate={(UINT)lp,(UINT)wp};describe(candidate,label);
            SetDlgItemTextW(dlg,101,label);
            EnableWindow(GetDlgItem(dlg,IDOK),TRUE);
        }
        return TRUE;}
    case WM_COMMAND:
        if(LOWORD(wp)==IDOK||LOWORD(wp)==IDCANCEL){EndDialog(dlg,LOWORD(wp));return TRUE;}
        break;
    case WM_CLOSE: EndDialog(dlg,IDCANCEL);return TRUE;
    }
    return FALSE;
}
void switchOutput(){
    if(editor||closing)return;
    wchar_t label[320]{};
    Playback::cycle(label);
    if(!OutputTip::show(inst,label))balloon(label);
}
void menu(){
    HMENU m=CreatePopupMenu();
    wchar_t label[80]{},entry[125]{};
    describe(cfg.combo,label);
    StringCchPrintfW(entry,125,L"设置快捷键…    %s",label);
    AppendMenuW(m,MF_GRAYED,0,attached==3?L"AL75 Pro + FE75 Pro":attached==1?L"AL75 Pro":attached==2?L"FE75 Pro":L"未检测到适配接口");
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    AppendMenuW(m,0,Toggle,state==1?L"开启麦克风":state==0?L"静音麦克风":L"切换麦克风");
    AppendMenuW(m,keys?0:MF_GRAYED,Shortcut,entry);
    AppendMenuW(m,0,NextOutput,L"切换播放设备\tIns");
    AppendMenuW(m,0,ChooseOutputs,L"参与循环的播放设备…");
    AppendMenuW(m,0,Sync,L"重新同步侧灯");
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    AppendMenuW(m,cfg.voice?MF_CHECKED:0,Voice,L"声音提示");
    AppendMenuW(m,startup()?MF_CHECKED:0,Startup,L"开机自启动");
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    AppendMenuW(m,0,Quit,L"退出");
    POINT pt;GetCursorPos(&pt);
    SetForegroundWindow(window);
    UINT cmd=(UINT)TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,0,window,nullptr);
    DestroyMenu(m);
    PostMessageW(window,WM_NULL,0,0);
    switch(cmd){
    case ChooseOutputs:{
        Playback::List outputs;
        if(!outputs.load()){balloon(L"无法读取播放设备。");break;}
        Dialogs::Picker picker{outputs.items,outputs.count,outputs.current(),pt};
        if(!Dialogs::initList()||DialogBoxParamW(inst,MAKEINTRESOURCEW(7),window,
                Dialogs::Picker::proc,reinterpret_cast<LPARAM>(&picker))==-1)
            balloon(L"无法打开播放设备选择窗口。");
        break;}
    case NextOutput:switchOutput();break;
    case Toggle:update(false,true);break;
    case Shortcut:{
        hotkey(false);
        auto r=DialogBoxParamW(inst,MAKEINTRESOURCEW(6),window,edit,reinterpret_cast<LPARAM>(&pt));
        editor=nullptr;
        if(r==IDOK){cfg.combo=candidate;if(!cfg.save())balloon(L"快捷键设置保存失败。");}
        if(r==-1)balloon(L"无法打开快捷键设置。");
        hotkey(true);break;}
    case Sync:mic.clear();update(true);break;
    case Voice:cfg.voice=!cfg.voice;if(!cfg.save())balloon(L"声音设置保存失败。");break;
    case Startup:if(!startup(true))balloon(L"开机自启动设置失败。");break;
    case Quit:PostMessageW(window,WM_CLOSE,0,0);break;
    }
}
bool isTarget(WPARAM event,LPARAM data){
    if(!hidEvents&&event==DBT_DEVNODES_CHANGED)return true;
    if(!data||(event!=DBT_DEVICEARRIVAL&&event!=DBT_DEVICEREMOVECOMPLETE))return false;
    auto info=(DEV_BROADCAST_DEVICEINTERFACE_W*)data;
    auto offset=offsetof(DEV_BROADCAST_DEVICEINTERFACE_W,dbcc_name);
    return info->dbcc_devicetype==DBT_DEVTYP_DEVICEINTERFACE && info->dbcc_size>offset &&
        Lights::identify(info->dbcc_name,(info->dbcc_size-offset)/sizeof(wchar_t))!=Lights::Other;
}
LRESULT CALLBACK handler(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    if(!closing && msg==taskbarRestart&&taskbarRestart){refreshIcon(true);return 0;}
    switch(msg){
    case WM_DEVICECHANGE:case WM_POWERBROADCAST:
        if((msg==WM_DEVICECHANGE&&isTarget(wp,lp))||(msg==WM_POWERBROADCAST&&wp==PBT_APMRESUMEAUTOMATIC)){
            insertWithModifier=swallowInsert=pressedMain=false;
            SetTimer(h,Hotplug,600,nullptr);
        }
        return TRUE;
    case audioMsg:
        if(mic.sink&&!closing){
            InterlockedExchange(&mic.sink->queued,0);
            if(InterlockedExchange(&mic.sink->rebind,0))mic.drop();
            update();
        }
        return 0;
    case WM_HOTKEY:
    case keyMsg:{
        auto action=resolveHotkey(cfg.combo,wp,lp);
        if(action==HotkeyAction::Playback){switchOutput();return 0;}
        if(action!=HotkeyAction::Microphone)return 0;
        auto now=GetTickCount64();
        if(!editor&&now-previous>=350){previous=now;update(false,true);}
        return 0;}
    case WM_TIMER:
        KillTimer(h,wp);
        if(wp==Hotplug){mic.clear();update(true);}
        if(wp==Recover)update();
        if(wp==Coalesce){
            lamps.submit((forceNext?Lights::refresh:0)|(state<0?Lights::unknown:state));
            forceNext=false;
        }
        if(wp==EndTest&&testRun)PostMessageW(h,WM_CLOSE,0,0);
        return 0;
    case Lights::resultMsg:
        attached=lp;
        if(wp)balloon(wp==1?L"AL75 侧灯未同步，请检查驱动占用、型号或连接。":wp==2?L"FE75 灯条未同步，请检查接收器或连接。":L"键盘接口异常，请重新同步侧灯。");
        return 0;
    case trayMsg:
        if(editor){SetForegroundWindow(editor);return 0;}
        if(lp==WM_LBUTTONDBLCLK)update(false,true);
        if(lp==WM_RBUTTONUP||lp==WM_CONTEXTMENU)menu();
        return 0;
    case WM_ENDSESSION:if(!wp)return 0;[[fallthrough]];
    case WM_CLOSE:
        if(!closing){closing=true;PostQuitMessage(0);}
        return 0;
    }
    return DefWindowProcW(h,msg,wp,lp);
}
}
int WINAPI wWinMain(HINSTANCE module,HINSTANCE,PWSTR args,int){
    inst=module;
    if(!wcscmp(args,L"--self-test"))return checkProtocol(inst);
    if(FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)))return 10;
    if(!wcscmp(args,L"--probe")){int r=probe();CoUninitialize();return r;}
    testRun=!wcscmp(args,L"--idle-test");
    if(*args&&!testRun)return 11;
    HANDLE single=CreateMutexW(nullptr,TRUE,L"Local\\MicScrollLockLed");
    if(!single||GetLastError()==ERROR_ALREADY_EXISTS){
        if(!testRun)MessageBoxW(nullptr,L"工具已经运行，请查看系统托盘。",L"MicKey",MB_OK|MB_ICONINFORMATION);
        return 12;
    }
    cfg.load();
    WNDCLASSW wc{};wc.hInstance=module;wc.lpszClassName=L"MicKey.Native.Tray";wc.lpfnWndProc=handler;
    if(!RegisterClassW(&wc))return 13;
    window=CreateWindowExW(WS_EX_TOOLWINDOW,wc.lpszClassName,L"MicKey",WS_POPUP,0,0,0,0,nullptr,nullptr,module,nullptr);
    if(!window||!lamps.begin(window))return 14;
    mic.sink=new Listener(window);
    if(!mic.sink)return 15;
    taskbarRestart=RegisterWindowMessageW(L"TaskbarCreated");
    DEV_BROADCAST_DEVICEINTERFACE_W filter{};
    filter.dbcc_size=sizeof(filter);filter.dbcc_devicetype=DBT_DEVTYP_DEVICEINTERFACE;
    HidD_GetHidGuid(&filter.dbcc_classguid);
    hidEvents=RegisterDeviceNotificationW(window,&filter,DEVICE_NOTIFY_WINDOW_HANDLE);
    green=LoadIconW(inst,MAKEINTRESOURCEW(2));redIcon=LoadIconW(inst,MAKEINTRESOURCEW(3));neutral=LoadIconW(inst,MAKEINTRESOURCEW(1));
    icon.cbSize=sizeof(icon);icon.hWnd=window;icon.uID=1;icon.uCallbackMessage=trayMsg;
    refreshIcon(true);
    keys=SetWindowsHookExW(WH_KEYBOARD_LL,onKey,inst,0);
    hotkey(true);
    update(true);
    if(testRun)SetTimer(window,EndTest,40000,nullptr);
    MSG msg;
    while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
    if(testRun)printf("reads=%u discovery=%ld updates=%ld connected=%lld hook=%d hotkey=%d insert=%d\n",mic.reads,lamps.scans,lamps.updates,(long long)attached,!!keys,registered,outputRegistered);
    if(OutputTip::popup)DestroyWindow(OutputTip::popup);
    hotkey(false);
    if(keys)UnhookWindowsHookEx(keys);
    if(hidEvents)UnregisterDeviceNotification(hidEvents);
    Shell_NotifyIconW(NIM_DELETE,&icon);
    mic.close();
    lamps.finish();
    DestroyWindow(window);
    CoUninitialize();
    ReleaseMutex(single);CloseHandle(single);
    return 0;
}
