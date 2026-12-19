#pragma once
#include "playback.h"
#include <commctrl.h>

namespace Dialogs {
inline POINT corner(const RECT& area,LONG width,LONG height,LONG gap){
    LONG x=area.right-width-gap,y=area.bottom-height-gap;
    return {x<area.left?area.left:x,y<area.top?area.top:y};
}
inline void place(HWND dlg,POINT tray){
    MONITORINFO info{};
    info.cbSize=sizeof(info);
    RECT r{};
    if(!GetMonitorInfoW(MonitorFromPoint(tray,MONITOR_DEFAULTTONEAREST),&info)
        ||!GetWindowRect(dlg,&r))return;
    const auto p=corner(info.rcWork,r.right-r.left,r.bottom-r.top,16);
    SetWindowPos(dlg,nullptr,p.x,p.y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
}
inline bool initList(){
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_LISTVIEW_CLASSES};
    return InitCommonControlsEx(&controls)!=FALSE;
}

struct Picker {
    Playback::Output* items;
    int count;
    LPCWSTR current;
    POINT tray;
    bool (*persist)(LPCWSTR,bool)=Playback::setIncluded;
    bool ready=false;

    void status(HWND dlg){
        int selected=0;
        for(int i=0;i<count;++i)if(items[i].included)++selected;
        wchar_t text[96]{};
        if(!count)StringCchCopyW(text,96,L"没有在线设备，请连接后重新打开。");
        else if(!selected)StringCchCopyW(text,96,L"未选择设备，Ins 暂停切换。");
        else StringCchPrintfW(text,96,L"已选 %d / %d 台",selected,count);
        SetDlgItemTextW(dlg,202,text);
    }
    void compact(HWND dlg,HWND list){
        // Shrink for a short list. Keep a scroll bar for longer lists.
        RECT bounds{},row{},outer{};
        GetWindowRect(list,&bounds);
        GetWindowRect(dlg,&outer);
        int h=bounds.bottom-bounds.top;
        if(count&&!ListView_GetItemRect(list,0,&row,LVIR_BOUNDS))return;
        int line=count?row.bottom-row.top:24;
        int needed=(count>1?count:2)*line+6;
        if(needed>=h)return;
        int delta=h-needed;
        SetWindowPos(list,nullptr,0,0,bounds.right-bounds.left,needed,SWP_NOMOVE|SWP_NOZORDER);
        int ids[]={202,IDOK};
        for(int id:ids){
            HWND child=GetDlgItem(dlg,id);
            RECT r{};GetWindowRect(child,&r);
            POINT p{r.left,r.top};ScreenToClient(dlg,&p);
            SetWindowPos(child,nullptr,p.x,p.y-delta,0,0,SWP_NOSIZE|SWP_NOZORDER);
        }
        SetWindowPos(dlg,nullptr,0,0,outer.right-outer.left,outer.bottom-outer.top-delta,SWP_NOMOVE|SWP_NOZORDER);
    }
    bool init(HWND dlg){
        HWND list=GetDlgItem(dlg,201);
        if(!list)return false;
        ListView_SetExtendedListViewStyle(list,LVS_EX_CHECKBOXES|LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER);
        LVCOLUMNW column{};column.mask=LVCF_WIDTH;column.cx=100;
        if(ListView_InsertColumn(list,0,&column)<0)return false;
        for(int i=0;i<count;i++){
            wchar_t label[288]{};
            StringCchPrintfW(label,ARRAYSIZE(label),L"%s%s",items[i].name,
                Playback::same(items[i].id,current)?L"  （当前）":L"");
            LVITEMW entry{};
            entry.mask=LVIF_TEXT;entry.pszText=label;entry.iItem=i;
            if(ListView_InsertItem(list,&entry)!=i)return false;
            ListView_SetCheckState(list,i,items[i].included);
        }
        compact(dlg,list);
        RECT rc{};GetClientRect(list,&rc);
        ListView_SetColumnWidth(list,0,rc.right-1);
        if(count)ListView_SetItemState(list,0,LVIS_FOCUSED,LVIS_FOCUSED);
        status(dlg);
        place(dlg,tray);
        ready=true;
        return true;
    }
    void changed(HWND dlg,const NMLISTVIEW& change){
        int i=change.iItem;
        if(i<0||i>=count||!(change.uChanged&LVIF_STATE)||
            !((change.uNewState^change.uOldState)&LVIS_STATEIMAGEMASK))return;
        bool checked=(change.uNewState&LVIS_STATEIMAGEMASK)==INDEXTOSTATEIMAGEMASK(2);
        auto& item=items[i];
        if(item.included==checked)return;
        if(persist(item.id,checked)){
            item.included=checked;
            status(dlg);
        }else{
            ready=false;
            ListView_SetCheckState(change.hdr.hwndFrom,i,item.included);
            ready=true;
            SetDlgItemTextW(dlg,202,L"保存失败，已撤销本次修改。");
        }
    }
    static INT_PTR CALLBACK proc(HWND dlg,UINT msg,WPARAM wp,LPARAM lp){
        auto self=reinterpret_cast<Picker*>(GetWindowLongPtrW(dlg,DWLP_USER));
        if(msg==WM_INITDIALOG){
            SetWindowLongPtrW(dlg,DWLP_USER,lp);
            self=reinterpret_cast<Picker*>(lp);
            if(!self->init(dlg))EndDialog(dlg,-1);
            return TRUE;
        }
        if(!self||!self->ready)return FALSE;
        if(msg==WM_NOTIFY){
            auto hdr=reinterpret_cast<NMHDR*>(lp);
            if(hdr->idFrom!=201)return FALSE;
            if(hdr->code==LVN_ITEMCHANGED)self->changed(dlg,*reinterpret_cast<NMLISTVIEW*>(lp));
            if(hdr->code==NM_CLICK){
                LVHITTESTINFO hit{};hit.pt=reinterpret_cast<NMITEMACTIVATE*>(lp)->ptAction;
                int i=ListView_SubItemHitTest(hdr->hwndFrom,&hit);
                // The native checkbox already processed its own click.
                if(i>=0&&i<self->count&&!(hit.flags&LVHT_ONITEMSTATEICON))
                    ListView_SetCheckState(hdr->hwndFrom,i,!self->items[i].included);
            }
        }
        if(msg==WM_CLOSE||(msg==WM_COMMAND&&(LOWORD(wp)==IDOK||LOWORD(wp)==IDCANCEL))||
           (msg==WM_ACTIVATE&&LOWORD(wp)==WA_INACTIVE&&IsWindowVisible(dlg))){
            self->ready=false;
            EndDialog(dlg,IDOK);
            return TRUE;
        }
        return FALSE;
    }
};
}
