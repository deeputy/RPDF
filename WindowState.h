#pragma once
#include <windows.h>

namespace windowState {
constexpr wchar_t key[]=LR"(Software\RyabovDevelopment\RPDF)";
constexpr wchar_t value[]=L"WindowStateV1";

// rcNormalPosition uses workspace coordinates. Always restore with SetWindowPlacement.
struct Saved {
    RECT normal;
    DWORD maximized;
};
inline bool valid(const Saved& state){
    const auto& r=state.normal;
    return state.maximized<=1 && r.left>=-1000000 && r.top>=-1000000 &&
        r.right<=1000000 && r.bottom<=1000000 &&
        r.right>r.left && r.bottom>r.top &&
        r.right-r.left<=65535 && r.bottom-r.top<=65535;
}

inline void save(HWND hwnd, const WINDOWPLACEMENT* beforeFullscreen, bool wasMaximized){
    WINDOWPLACEMENT p{sizeof(WINDOWPLACEMENT)};
    if(beforeFullscreen) p=*beforeFullscreen;
    else if(!GetWindowPlacement(hwnd,&p)) return;
    bool maximized=p.showCmd==SW_SHOWMAXIMIZED ||
        (p.showCmd==SW_SHOWMINIMIZED && wasMaximized);
    Saved s{p.rcNormalPosition,maximized?1u:0u};
    if(valid(s)) RegSetKeyValueW(HKEY_CURRENT_USER,key,value,REG_BINARY,&s,sizeof(s));
}

inline void show(HWND hwnd,int requested){
    Saved s{};
    DWORD size=sizeof(s);
    if(RegGetValueW(HKEY_CURRENT_USER,key,value,RRF_RT_REG_BINARY,nullptr,&s,&size)==ERROR_SUCCESS
        && size==sizeof(s) && valid(s)){
        WINDOWPLACEMENT p{sizeof(WINDOWPLACEMENT)};
        p.rcNormalPosition=s.normal;
        p.ptMinPosition={-1,-1};
        p.ptMaxPosition={-1,-1};
        p.showCmd=s.maximized?SW_SHOWMAXIMIZED:SW_SHOWNORMAL;
        if(requested==SW_SHOWMAXIMIZED) p.showCmd=SW_SHOWMAXIMIZED;
        if(requested==SW_SHOWMINIMIZED || requested==SW_SHOWMINNOACTIVE || requested==SW_HIDE){
            p.showCmd=requested;
            if(s.maximized && requested!=SW_HIDE) p.flags=WPF_RESTORETOMAXIMIZED;
        }
        if(SetWindowPlacement(hwnd,&p)) return;
    }
    ShowWindow(hwnd,requested);
}
}
