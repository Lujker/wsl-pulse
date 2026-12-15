#pragma once
#include <windows.h>
#include <array>
#include <algorithm>

namespace pulse {
enum Action { Tasks=1, Widget, Controls, Open, Refresh, Exit, Language, Settings,
              StartProfile, SaveMemory, RestartProfile, StopProfile, Status };
constexpr std::array choices{Tasks,Refresh,Settings,Widget,Controls,StartProfile,SaveMemory,RestartProfile,StopProfile};
constexpr std::array lengths{72,96,76,84,110,110,102};
constexpr wchar_t key[]=L"Software\\WSL Pulse";
inline DWORD setting(const wchar_t* name,DWORD fallback) {
    DWORD v{},n=sizeof(v);
    return RegGetValueW(HKEY_CURRENT_USER,key,name,RRF_RT_REG_DWORD,nullptr,&v,&n)==ERROR_SUCCESS?v:fallback;
}
inline void remember(const wchar_t* name,DWORD n) {
    RegSetKeyValueW(HKEY_CURRENT_USER,key,name,REG_DWORD,&n,sizeof(n));
}
struct Preferences {
    DWORD mask=3;
    bool preview=true;
    std::array<int,7> order{0,1,2,3,4,5,6};
    std::array<Action,3> buttons{Tasks,Refresh,Settings};
    void restore(DWORD visible,DWORD arrangement) {
        mask=visible&127;
        if(!mask) mask=3;
        auto candidate=order;
        DWORD seen=0;
        for(auto& i:candidate) {
            i=arrangement&15;
            if(i>=int(order.size()) || (seen&(1u<<i))) return;
            seen|=1u<<i;
            arrangement>>=4;
        }
        order=candidate;
    }
    DWORD packed() const {
        DWORD n=0;
        for(int i=int(order.size())-1;i>=0;--i) n=(n<<4)|order[i];
        return n;
    }
    int length() const {
        int n=-4;
        for(auto i:order) if(mask&(1u<<i)) n+=lengths[i]+4;
        return n;
    }
    void toggle(int i) {
        if(mask!=(1u<<i)) mask^=1u<<i;
    }
    void read(bool controls,bool profile) {
        restore(setting(L"Metrics",3),setting(L"Order",packed()));
        preview=setting(L"Preview",1)!=0;
        if(controls) buttons[1]=Controls;
        DWORD saved=setting(L"Buttons",0);
        for(auto& a:buttons) {
            auto id=Action(saved&15);
            if(std::find(choices.begin(),choices.end(),id)!=choices.end() &&
               (id!=Controls||controls) && (id<StartProfile||profile)) a=id;
            saved>>=4;
        }
    }
    void save() const {
        remember(L"Metrics",mask);
        remember(L"Order",packed());
        remember(L"Preview",preview);
        remember(L"Buttons",buttons[0]|(buttons[1]<<4)|(buttons[2]<<8));
    }
};
}
