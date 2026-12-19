#pragma once
#include "platform.h"

struct Combo {UINT mods;UINT vk;};
constexpr int micKeyId=1,outputKeyId=2;
enum class HotkeyAction {None,Microphone,Playback};
constexpr HotkeyAction resolveHotkey(Combo mic,WPARAM id,LPARAM data){
    UINT vk=HIWORD(data),mods=LOWORD(data)&~MOD_NOREPEAT;
    if(vk==VK_INSERT)
        return id==outputKeyId&&!mods?HotkeyAction::Playback:HotkeyAction::None;
    return id==micKeyId&&vk&&vk==mic.vk&&mods==mic.mods?HotkeyAction::Microphone:HotkeyAction::None;
}
struct KeyName {UINT vk;const wchar_t* name;};
static constexpr KeyName names[]={
    {VK_DELETE,L"Delete"},{VK_HOME,L"Home"},{VK_END,L"End"},
    {VK_PRIOR,L"PageUp"},{VK_NEXT,L"PageDown"},{VK_LEFT,L"Left"},{VK_UP,L"Up"},
    {VK_DOWN,L"Down"},{VK_RIGHT,L"Right"},{VK_SPACE,L"Space"},{VK_PAUSE,L"Pause"},
    {VK_BACK,L"Back"},{VK_RETURN,L"Enter"},{VK_TAB,L"Tab"},{VK_SCROLL,L"Scroll"},
    {VK_OEM_3,L"\x60"},{VK_OEM_MINUS,L"-"},{VK_OEM_PLUS,L"="},{VK_OEM_4,L"["},
    {VK_OEM_6,L"]"},{VK_OEM_5,L"\\"},{VK_OEM_1,L";"},{VK_OEM_7,L"'"},
    {VK_OEM_COMMA,L","},{VK_OEM_PERIOD,L"."},{VK_OEM_2,L"/"},
    {VK_MULTIPLY,L"Multiply"},{VK_DIVIDE,L"Divide"},{VK_DECIMAL,L"Decimal"},
    {VK_SUBTRACT,L"Subtract"},{VK_ADD,L"Add"},{VK_CAPITAL,L"CapsLock"}
};
bool keyText(UINT k,wchar_t (&s)[24]){
    if(k>='A'&&k<='Z'){s[0]=(wchar_t)k;s[1]=0;}
    else if(k>='0'&&k<='9')StringCchPrintfW(s,24,L"D%c",k);
    else if(k>=VK_F1&&k<=VK_F24)StringCchPrintfW(s,24,L"F%u",k-VK_F1+1);
    else if(k>=VK_NUMPAD0&&k<=VK_NUMPAD9)StringCchPrintfW(s,24,L"NumPad%u",k-VK_NUMPAD0);
    else {for(auto p:names)if(p.vk==k){StringCchCopyW(s,24,p.name);return true;}return false;}
    return true;
}
void describe(Combo c,wchar_t (&buf)[80]){
    wchar_t key[24]{};keyText(c.vk,key);
    StringCchPrintfW(buf,80,L"%s%s%s%s%s",c.mods&MOD_CONTROL?L"Ctrl+":L"",c.mods&MOD_ALT?L"Alt+":L"",
        c.mods&MOD_SHIFT?L"Shift+":L"",c.mods&MOD_WIN?L"Win+":L"",key);
}
bool parse(const wchar_t* text,Combo& result){
    wchar_t line[90]{},name[24]{};
    if(FAILED(StringCchCopyW(line,90,text)))return false;
    wchar_t* p=line;UINT mods=0;
    while(auto next=wcschr(p,L'+')){
        *next=0;
        if(!_wcsicmp(p,L"Ctrl"))mods|=MOD_CONTROL;
        else if(!_wcsicmp(p,L"Alt"))mods|=MOD_ALT;
        else if(!_wcsicmp(p,L"Shift"))mods|=MOD_SHIFT;
        else if(!_wcsicmp(p,L"Win"))mods|=MOD_WIN;
        else return false;
        p=next+1;
    }
    for(UINT vk=1;vk<256;vk++)if(keyText(vk,name)&&!_wcsicmp(name,p)){
        result={mods,vk};return true;
    }
    return false;
}
struct Settings {
    Combo combo{MOD_CONTROL,'Q'};
    bool voice=true;
    wchar_t directory[MAX_PATH]{},path[MAX_PATH]{};
    void decode(const char* json){
        auto v=strstr(json,"\"VoiceEnabled\"");
        if(v && (v=strchr(v,':')))voice=strncmp(v+1+strspn(v+1," \r\n\t"),"false",5)!=0;
        auto k=strstr(json,"\"Hotkey\"");
        if(!k || !(k=strchr(k,':'))||!(k=strchr(k,'"')))return;
        wchar_t text[90]{};k++;
        for(int i=0;*k&&*k!='"'&&i<89;i++){
            if(*k=='\\'){
                ++k;
                if(*k=='u'&&strlen(k)>=5){
                    char code[5]{};memcpy(code,k+1,4);
                    text[i]=(wchar_t)strtol(code,nullptr,16);k+=5;continue;
                }
                if(!*k)return;
            }
            text[i]=(unsigned char)*k++;
        }
        if(!parse(text,combo))combo={MOD_CONTROL,'Q'};
    }
    void load(){
        DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",directory,MAX_PATH);
        if(!n||n>=MAX_PATH||FAILED(StringCchCatW(directory,MAX_PATH,L"\\MicScrollLockLed")))return;
        if(FAILED(StringCchPrintfW(path,MAX_PATH,L"%s\\settings.json",directory)))return;
        HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        if(file==INVALID_HANDLE_VALUE)return;
        char json[4096]{};DWORD read=0;
        if(ReadFile(file,json,sizeof(json)-1,&read,nullptr))decode(json);
        CloseHandle(file);
    }
    bool save(){
        if(!path[0])return false;
        CreateDirectoryW(directory,nullptr);
        wchar_t tmp[MAX_PATH]{},label[80]{};
        if(!GetTempFileNameW(directory,L"mic",0,tmp))return false;
        describe(combo,label);
        char key[164]{};int i=0;
        for(auto p=label;*p;p++){if(*p=='\\')key[i++]='\\';key[i++]=(char)*p;}
        char json[320]{};
        StringCchPrintfA(json,sizeof(json),"{\r\n  \"Hotkey\": \"%s\",\r\n  \"VoiceEnabled\": %s,\r\n  \"PollMilliseconds\": 500\r\n}\r\n",key,voice?"true":"false");
        HANDLE f=CreateFileW(tmp,GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(f!=INVALID_HANDLE_VALUE){
            DWORD n=0;
            bool ok=WriteFile(f,json,(DWORD)strlen(json),&n,nullptr)&&n==strlen(json);
            CloseHandle(f);
            if(ok&&MoveFileExW(tmp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return true;
        }
        DeleteFileW(tmp);return false;
    }
};
static constexpr auto runKey=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static constexpr auto runValue=L"MicScrollLockLed";
bool startup(bool change=false){
    wchar_t exe[MAX_PATH]{},command[MAX_PATH+4]{},current[MAX_PATH+4]{};
    GetModuleFileNameW(nullptr,exe,MAX_PATH);
    StringCchPrintfW(command,ARRAYSIZE(command),L"\"%s\"",exe);
    DWORD size=sizeof(current);
    bool set=RegGetValueW(HKEY_CURRENT_USER,runKey,runValue,RRF_RT_REG_SZ,nullptr,current,&size)==ERROR_SUCCESS&&
        (!_wcsicmp(current,command)||!_wcsicmp(current,exe));
    if(!change)return set;
    if(set)return RegDeleteKeyValueW(HKEY_CURRENT_USER,runKey,runValue)==ERROR_SUCCESS;
    return RegSetKeyValueW(HKEY_CURRENT_USER,runKey,runValue,REG_SZ,command,(DWORD)(wcslen(command)+1)*sizeof(wchar_t))==ERROR_SUCCESS;
}
