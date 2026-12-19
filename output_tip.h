#pragma once
#include "platform.h"

namespace OutputTip {
// Created only after a switch. Never activates, takes focus or accepts clicks.
inline HWND popup=nullptr;
inline LRESULT CALLBACK paint(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==WM_NCHITTEST)return HTTRANSPARENT;
    if(m==WM_TIMER){DestroyWindow(h);return 0;}
    if(m==WM_DESTROY){popup=nullptr;return 0;}
    if(m!=WM_PAINT)return DefWindowProcW(h,m,w,l);
    PAINTSTRUCT ps{};
    HDC dc=BeginPaint(h,&ps);
    RECT r{};GetClientRect(h,&r);
    SetDCBrushColor(dc,RGB(30,34,43));
    FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,RGB(245,248,252));
    HFONT font=CreateFontW(-17,0,0,0,FW_MEDIUM,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
    HGDIOBJ old=font?SelectObject(dc,font):nullptr;
    wchar_t label[320]{};GetWindowTextW(h,label,ARRAYSIZE(label));
    r.left+=16;r.right-=16;
    DrawTextW(dc,label,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);
    if(font){SelectObject(dc,old);DeleteObject(font);}
    EndPaint(h,&ps);
    return 0;
}
inline bool show(HINSTANCE inst,LPCWSTR label){
    if(!popup){
        WNDCLASSW wc{};wc.lpszClassName=L"MicKey.OutputTip";wc.lpfnWndProc=paint;wc.hInstance=inst;
        if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
        popup=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_TOPMOST|WS_EX_TRANSPARENT,
            wc.lpszClassName,L"",WS_POPUP,0,0,0,0,nullptr,nullptr,inst,nullptr);
        if(!popup)return false;
    }
    MONITORINFO info{};info.cbSize=sizeof(info);
    GetMonitorInfoW(MonitorFromWindow(GetForegroundWindow(),MONITOR_DEFAULTTOPRIMARY),&info);
    auto area=info.rcWork;
    int width=area.right-area.left;
    int size=width>=540?492:width-24;
    SetWindowTextW(popup,label);
    HRGN corners=CreateRoundRectRgn(0,0,size+1,53,18,18);
    if(corners&&!SetWindowRgn(popup,corners,FALSE))DeleteObject(corners);
    SetWindowPos(popup,HWND_TOPMOST,area.left+(width-size)/2,area.top+44,size,52,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    InvalidateRect(popup,nullptr,FALSE);
    if(!SetTimer(popup,1,1500,nullptr)){DestroyWindow(popup);return false;}
    return true;
}
}
