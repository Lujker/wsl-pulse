#pragma once
#include <windows.h>
#include <array>
#include <algorithm>
#include <string>

namespace pulse {
enum Action { Tasks=1, Widget, Controls, Open, Refresh, Exit, Language, Settings,
              StartProfile, SaveMemory, RestartProfile, StopProfile, Status, Resources, SystemMonitor, NetworkSettings, Empty, Machines, Startup };
constexpr std::array choices{Machines,Startup,Tasks,Resources,SystemMonitor,NetworkSettings,Refresh,Settings,Open,Widget,
    Controls,StartProfile,SaveMemory,RestartProfile,StopProfile,Empty};
using Buttons=std::array<Action,3>;
enum Block { LinuxList, MemoryInfo, WindowsGraphs, NetworkGraph, TopCpu, TopRam, Favorites, BlockCount };
struct Detail {
    int group=0;
    bool enabled=true;
    std::array<int,2> blocks{};
    Buttons buttons{};
    bool expanded=false;
};
inline bool allowed(Action a,bool controls,bool profile) {
    return std::find(choices.begin(),choices.end(),a)!=choices.end() &&
        (a!=Controls||controls) && (a<StartProfile||a>StopProfile||profile);
}
inline DWORD encode(Buttons b) {
    return b[0]|(b[1]<<5)|(b[2]<<10);
}
inline void decode(Buttons& b,DWORD bits,bool controls,bool profile,int shift=5) {
    for(auto& a:b) {
        auto id=Action(bits&((1u<<shift)-1));
        if(allowed(id,controls,profile)) a=id;
        bits>>=shift;
    }
}
constexpr std::array lengths{72,96,76,84,64,64,0};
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
    std::array<Detail,7> details{{
        {1,true,{LinuxList,MemoryInfo},{Machines,Resources,Settings}},
        {1,true,{MemoryInfo,LinuxList},{Resources,Tasks,Settings}},
        {2,true,{WindowsGraphs,TopCpu},{Resources,Tasks,SystemMonitor}},
        {2,true,{MemoryInfo,TopRam},{Resources,Tasks,SystemMonitor}},
        {3,true,{NetworkGraph,WindowsGraphs},{NetworkSettings,SystemMonitor,Settings}},
        {3,true,{NetworkGraph,MemoryInfo},{NetworkSettings,SystemMonitor,Settings}},
        {0,true,{MemoryInfo,TopRam},{Resources,Tasks,Settings}}
    }};
    void defaults(bool controls) {
        if(controls) {
            buttons[1]=Controls;
            details[0].buttons={Controls,Refresh,Settings};
            details[1].buttons[0]=Controls;
        }
    }
    void restore(DWORD visible,DWORD arrangement) {
        // Slot 6 was the standalone free-memory value in 0.4.
        mask=visible&63;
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
        std::rotate(std::find(order.begin(),order.end(),6),std::find(order.begin(),order.end(),6)+1,order.end());
    }
    DWORD packed() const {
        DWORD n=0;
        for(int i=int(order.size())-1;i>=0;--i) n=(n<<4)|order[i];
        return n;
    }
    // Group members follow the first visible member, in the chosen row order.
    std::array<int,7> layout() const {
        std::array<int,7> result{};
        result.fill(-1);
        int n=0;
        DWORD remaining=mask;
        for(int i:order) if(remaining&(1u<<i)) {
            int g=details[i].group;
            for(int j:order) if((remaining&(1u<<j)) && (i==j || (g && g==details[j].group))) {
                result[n++]=j;
                remaining&=~(1u<<j);
            }
        }
        return result;
    }
    bool together(int i,int j) const {
        return i>=0 && j>=0 && details[i].group && details[i].group==details[j].group;
    }
    void toggle(int i) {
        if(i<0 || i>=6) return;
        if(mask!=(1u<<i)) mask^=1u<<i;
    }
    void move(int from,int to) {
        if(from<0 || from>=6 || to<0 || to>=6 || from==to) return;
        auto first=order.begin();
        if(from<to) std::rotate(first+from,first+from+1,first+to+1);
        else std::rotate(first+to,first+from,first+from+1);
    }
    void read(bool controls,bool profile) {
        restore(setting(L"Metrics",3),setting(L"Order",packed()));
        preview=setting(L"Preview",1)!=0;
        defaults(controls);
        decode(buttons,setting(L"Buttons",0),controls,profile,4);
        decode(buttons,setting(L"Overview",0),controls,profile);
        for(int i=0;i<7;i++) {
            auto& d=details[i];
            DWORD cfg=setting((L"Hover"+std::to_wstring(i)).c_str(),0);
            if(!(cfg&(1u<<30))) continue;
            d.group=(cfg>>16)&3;
            d.enabled=(cfg&(1u<<18))!=0;
            d.expanded=(cfg&(1u<<25))!=0;
            int a=(cfg>>19)&7,b=(cfg>>22)&7;
            if(a<BlockCount && b<BlockCount && a!=b) d.blocks={a,b};
            decode(d.buttons,cfg,controls,profile);
        }
    }
    void save() const {
        remember(L"Metrics",mask);
        remember(L"Order",packed());
        remember(L"Preview",preview);
        remember(L"Overview",encode(buttons));
        for(int i=0;i<7;i++) {
            const auto& d=details[i];
            DWORD cfg=(1u<<30)|encode(d.buttons)|(d.group<<16)|(int(d.enabled)<<18)|
                (d.blocks[0]<<19)|(d.blocks[1]<<22)|(int(d.expanded)<<25);
            remember((L"Hover"+std::to_wstring(i)).c_str(),cfg);
        }
    }
};
}
