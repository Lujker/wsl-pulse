#include "notifications.hpp"
#include "metrics.hpp"
#include "capsules.hpp"
#include "runtime.hpp"
#include <cwctype>
#include <shellapi.h>
#include <shlobj.h>
#include <cmath>
#include <deque>
#include <thread>
#include <condition_variable>
#include <future>
#include <format>
#include "rules.hpp"
#include "process_control.hpp"
#include "management.hpp"
#include <WebView2.h>
#include <wrl/event.h>
#include <dwmapi.h>
#include <commdlg.h>
#include <fstream>
#include <bcrypt.h>
#include <wininet.h>
#include <wtsapi32.h>
#include <powrprof.h>
#include <aclapi.h>
#include <wbemidl.h>
#include <winevt.h>
#pragma comment(lib,"wevtapi.lib")
#include <dxgi1_2.h>
#include "graph_ring.hpp"
#pragma comment(lib,"wbemuuid.lib")
#pragma comment(lib,"dxgi.lib")
#pragma comment(lib,"powrprof.lib")
#pragma comment(lib,"wtsapi32.lib")
#pragma comment(lib,"bcrypt.lib")
#pragma comment(lib,"wininet.lib")

namespace {
using namespace pulse;
using std::wstring;
using std::to_wstring;

constexpr wchar_t panelClass[]=L"WslPulseDashboard", bandClass[]=L"WslPulseStrip";
constexpr UINT trayCallback=WM_APP+10, showPanel=WM_APP+11;
constexpr COLORREF navy=RGB(32,32,32), paper=RGB(29,29,29), white=RGB(247,247,247),
    muted=RGB(178,178,178), blue=RGB(96,201,235), mint=RGB(79,211,162), teal=RGB(179,154,245),
    orange=RGB(249,183,102), faint=RGB(49,49,49), card=RGB(39,39,39);
constexpr int miniW=367,miniH=289;
constexpr int width=444, height=534;
constexpr int rows=4;
HWND panel{}, strip{},mini{};
Preferences prefs;
bool compact=true;
bool limited=false, profile=false;
wstring adapter;
int page=Open,editing=-1,current=0,offset=0;
bool grouped=true,sortCpu=false,paused=false;
Processes processes;
bool briefMode(int index) {return compact && !prefs.details[index].expanded;}
bool wantsProcesses() {
    if(page==Resources && IsWindowVisible(panel)) return !paused;
    auto b=prefs.details[current].blocks;
    return IsWindowVisible(mini) && (b[0]==TopCpu || b[0]==TopRam || (!briefMode(current) && (b[1]==TopCpu || b[1]==TopRam)));
}
void prime() {
    if(wantsProcesses() && processes.items.empty()) resident(&processes);
}
std::future<Output> operation;
std::vector<wstring> report;
int reportOffset=0;
bool reloadProfile=false;
UINT taskbarCreated{};
NOTIFYICONDATAW tray{};
Monitor monitor;
Sample sample;
Inventory inventory;
std::future<Inventory> scanning;
std::deque<Sample> history;
bool russian=false;
bool widget=false, checked=false;
int scroll=0;
int dpi=96;
ULONGLONG nextScan=0;
wstring controllerPath;

const wchar_t* tr(const wchar_t* en, const wchar_t* ru) { return russian ? ru : en; }
wstring percent(int n) { return n<0? L"—" : to_wstring(n)+L"%"; }
wstring gb(Number n) { return std::format(L"{:.1f}",double(n)/1073741824.)+tr(L" GiB",L" ГиБ"); }
wstring speed(Number n) {
    if (n<1024) return to_wstring(n)+tr(L" B/s",L" Б/с");
    if (n<1048576) return to_wstring(n/1024)+tr(L" KiB/s",L" КиБ/с");
    return std::format(L"{:.1f}",double(n)/1048576.)+tr(L" MiB/s",L" МиБ/с");
}
wstring state() {
    if (!checked) return L"WSL  …";
    if (!inventory.known) return L"WSL  ?";
    return L"WSL  "+to_wstring(inventory.count())+L"/"+to_wstring(inventory.entries.size());
}
wstring vmText() {
    return sample.vm ? gb(*sample.vm) : L"—";
}

struct Canvas {
    HDC dc;
    int scale;
    int p(int n) const { return MulDiv(n,scale,96); }
    void box(int x,int y,int w,int h,COLORREF color,int radius=0) const {
        auto brush=CreateSolidBrush(color);
        auto old=SelectObject(dc,brush);
        auto pen=SelectObject(dc,GetStockObject(NULL_PEN));
        if (radius) RoundRect(dc,p(x),p(y),p(x+w)+1,p(y+h)+1,p(radius*2),p(radius*2));
        else Rectangle(dc,p(x),p(y),p(x+w)+1,p(y+h)+1);
        SelectObject(dc,old); SelectObject(dc,pen); DeleteObject(brush);
    }
    void text(int x,int y,int w,int h,const wstring& str,int size,COLORREF color,
              bool bold=false,UINT align=DT_LEFT) const {
        auto font=CreateFontW(-p(size),0,0,0,bold?600:400,0,0,0,DEFAULT_CHARSET,0,0,
                             CLEARTYPE_QUALITY,0,L"Segoe UI");
        auto old=SelectObject(dc,font);
        SetTextColor(dc,color); SetBkMode(dc,TRANSPARENT);
        RECT r{p(x),p(y),p(x+w),p(y+h)};
        DrawTextW(dc,str.c_str(),-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS|align);
        SelectObject(dc,old); DeleteObject(font);
    }
    void graph(int x,int y,int w,int h,bool cpu,COLORREF color) const {
        box(x,y+h,w,1,faint);
        auto pen=CreatePen(PS_SOLID,p(2),color);
        auto old=SelectObject(dc,pen);
        int i=60-int(history.size());
        bool connected=false;
        for (auto& s:history) {
            int v=cpu?s.cpu:s.memory;
            int a=p(x+w*i++/59),b=p(y+h-h*v/100);
            if (v<0) {connected=false;continue;}
            if (connected) LineTo(dc,a,b); else MoveToEx(dc,a,b,nullptr);
            connected=true;
        }
        SelectObject(dc,old); DeleteObject(pen);
    }
};

bool hasController() {
    return profile || (!controllerPath.empty() && GetFileAttributesW(controllerPath.c_str())!=INVALID_FILE_ATTRIBUTES);
}
wstring label(int id) {
    switch (id) {
    case Startup: return tr(L"Startup",L"Запуск");
    case Machines: return L"WSL";
    case Resources: return tr(L"Resources",L"Ресурсы");
    case SystemMonitor: return tr(L"Resmon",L"Монитор ОС");
    case NetworkSettings: return tr(L"Network",L"Сеть Windows");
    case Empty: return tr(L"No button",L"Без кнопки");
    case Tasks: return tr(L"Task Manager",L"Диспетчер");
    case Refresh: return tr(L"Refresh WSL",L"Обновить WSL");
    case Settings: return tr(L"Settings",L"Настройки");
    case Controls: return tr(L"Profile",L"Профиль");
    case Widget: return widget?tr(L"Hide widget",L"Скрыть виджет"):tr(L"Show widget",L"Виджет");
    case StartProfile: return tr(L"Start / Normal",L"Вкл. / Обычный");
    case SaveMemory: return tr(L"Eco",L"Экономный");
    case RestartProfile: return tr(L"Restart",L"Перезапуск");
    case StopProfile: return tr(L"Stop",L"Выключить");
    case Status: return tr(L"Check",L"Проверить");
    default: return tr(L"Overview",L"Обзор");
    }
}
enum { Close=20, Preview, Reset, Toggle=30, Drag=40, Next=70,
       Edit=80, Group=90, ForwardBlock=102, Enabled=104, ResetOne,
       Grouped, SortCpu, SortRam, Pause, SelectMachine, AutoRead, ReadNow, Cancel, ClearSearch,
       Filter=120, Pin=130, Distro=140, Pick=150 };
struct Region { RECT area; int id; };
struct Surface {
    int hot=-1;
    std::vector<Region> regions;
    int hit(LPARAM pos) const {
        POINT p{short(LOWORD(pos)),short(HIWORD(pos))};
        for(auto& r:regions) if(PtInRect(&r.area,p)) return r.id;
        return -1;
    }
    void button(const Canvas& c,int x,int y,int w,int h,int id,const wstring& text,
                bool active=false,int size=13) {
        regions.push_back({{c.p(x),c.p(y),c.p(x+w),c.p(y+h)},id});
        c.box(x,y,w,h,hot==id?RGB(76,76,76):active?RGB(62,62,62):faint,6);
        c.text(x+3,y,w-6,h,text,size,active||hot==id?white:RGB(218,218,218),true,DT_CENTER);
    }
    void actions(const Canvas& c,int x,int y,int step,const Buttons& buttons) {
        for(int i=0;i<3;i++) if(buttons[i]!=Empty)
            button(c,x+step*i,y,step-6,34,buttons[i],label(buttons[i]),false,step<130?12:13);
    }
} mainUI,miniUI;

wstring metricName(int i) {
    return std::array{tr(L"WSL running / total",L"WSL запущено / всего"),tr(L"VM memory",L"Память ВМ"),
        L"CPU",tr(L"RAM used",L"Загрузка ОЗУ"),tr(L"Download",L"Приём"),tr(L"Upload",L"Передача"),
        tr(L"Available memory",L"Свободно ОЗУ")}[i];
}
wstring metricValue(int i) {
    switch(i) {
    case 0: return !checked?L"…":!inventory.known?L"?":
        to_wstring(inventory.count())+L"/"+to_wstring(inventory.entries.size());
    case 1: return vmText();
    case 2: return percent(sample.cpu);
    case 3: return percent(sample.memory);
    case 4: return sample.network?speed(sample.network->down):L"—";
    case 5: return sample.network?speed(sample.network->up):L"—";
    default: return sample.total?gb(sample.available):L"—";
    }
}
wstring blockName(int i) {
    return std::array{tr(L"Distributions",L"Дистрибутивы"),tr(L"Memory and VM",L"Память и ВМ"),
        tr(L"CPU and RAM graphs",L"Графики CPU и ОЗУ"),tr(L"Network and peaks",L"Сеть и пики"),
        tr(L"Top CPU apps",L"Лидеры по CPU"),tr(L"Top memory apps",L"Лидеры по ОЗУ"),tr(L"Pinned services",L"Избранные службы")}[i];
}
int picker=0,dragFrom=-1,dragTo=-1,dragY=0;
void switches(const Canvas& c,int x,int y,int id,bool on) {
    mainUI.regions.push_back({{c.p(x-6),c.p(y-8),c.p(x+40),c.p(y+26)},id});
    c.box(x,y,34,18,on?mint:RGB(91,91,91),9);
    c.box(x+(on?18:2),y+2,14,14,on?paper:white,7);
}
bool unitBusy();
enum { Support=270, General=300, WidgetPage, MonitorPage, ToggleCompact, HoverDelay, ScanRate, FullHide, ShowActions, Topmost,
       ShowAdvice, ToolMenu, SigninOptions, ExpandIndicator, StartupMenu, AccountInfo };
constexpr std::array<DWORD,4> hoverTimes{150,300,500,800};
constexpr std::array<DWORD,4> scanTimes{15,30,60,120};
DWORD option(const wchar_t* name,DWORD def) {
    auto value=setting(name,def);
    return value<4?value:def;
}
struct Display {
    DWORD hover=option(L"HoverDelay",1),scan=option(L"InventoryInterval",1);
    bool top=setting(L"OnTop",1)!=0,fullscreen=setting(L"HideFullscreen",1)!=0,
        actions=setting(L"DashboardButtons",0)!=0,advice=setting(L"Advice",1)!=0;
} display;
// Included inside the dashboard's private namespace.
enum { Wizard=400, PickMachine, PickMode, NextSetup, BackSetup, SkipSetup, SaveSetup, Configure,
       KeepOn, RepairOn, StartOn, DelayTime, RuntimeNow, RuntimePause, Schedule, ImportTask,
       History, TestConfig, UnitScan, UnitPrev, UnitNext, ScenarioCopy, StageLink, StageTray, StageWidget,
       ServiceBoot, ConvertProfile, LogPrev, LogNext, UnitCheck=460 };
std::map<wstring,Runtime> runtimes;
std::vector<Scheduled> schedules;
std::future<std::optional<std::vector<Scheduled>>> searching;
std::future<bool> microsoft;
std::future<Catalog> probing;
std::shared_ptr<Lease> previewLease;
bool schedulesKnown=false,signInSession=false,initialized=false;
bool silent=true;
std::optional<LoginLink> loginLink;
struct Setup {
    int step=0,mode=3,first=0;
    bool link=false,tray=true,band=true,transfer=false;
    Policy draft;
    Catalog scan;
    std::vector<wstring> history;
} setup;
wstring selected;
Runtime* activeRuntime() {
    auto it=runtimes.find(selected);
    return it==runtimes.end()?nullptr:&it->second;
}
bool busyRuntime() {
    for(auto& [name,r]:runtimes) if(r.pending.valid()) return true;
    return false;
}
bool hasBoot(const wstring& machine) {
    for(auto& t:schedules) if(t.ours && t.target==machine) return true;
    return false;
}
bool originalDisabled(const wstring& machine) {
    if(machine!=stored(L"ManagedDistribution")) return true;
    auto task=stored(L"ManagedTask");
    for(auto& t:schedules) if(t.path==task || t.path==L"\\"+task) return !t.enabled;
    return !task.empty() && stored(L"Takeover/"+machine)==task && stored(L"Retired/"+machine)==task;
}
bool conflicts(const wstring& machine) {
    if(!originalDisabled(machine)) return true;
    for(auto& t:schedules) if(!t.ours && t.enabled && !_wcsicmp(t.target.c_str(),machine.c_str())) return true;
    return false;
}
void scanScheduler() {
    if(!searching.valid()) searching=std::async(std::launch::async,findSchedules);
}
wstring runtimeText(Run state) {
    switch(state) {
    case Run::Running:return tr(L"Running",L"Работает");
    case Run::Starting:return tr(L"Starting…",L"Запуск…");
    case Run::Pending:return tr(L"Waiting",L"Ожидание");
    case Run::Paused:return tr(L"Pulse auto-start on hold",L"Автозапуск Pulse приостановлен");
    case Run::Stopped:return tr(L"Stopped",L"Остановлен");
    case Run::Failed:return tr(L"Launch failed",L"Ошибка запуска");
    case Run::Unhealthy:return tr(L"Check services",L"Проверьте службы");
    case Run::Conflict:return tr(L"Check startup tasks",L"Проверьте задачи");
    case Run::Stopping:return tr(L"Stopping…",L"Остановка…");
    default:return tr(L"Idle",L"Ожидание");
    }
}
namespace desk {
    namespace emergency {void scheduleBoot(const wstring&,bool);extern std::set<wstring> stopping;}
    bool autoMachine(const Policy&);
    std::set<wstring> omitted(const Policy&);
    namespace awake {extern HMENU root;void menuItems(HMENU);void picked(int);}
    void modeMenu(HMENU);
    void chooseMode(int);
    void registerModes();
    bool needsRanking();
    void historyTick();
}
void registerRuntimes() {
    if(!inventory.known) return;
    if(!selected.empty() && std::none_of(inventory.entries.begin(),inventory.entries.end(),
        [&](auto& entry){return entry.name==selected;}) && !setup.step) selected.clear();
    for(auto& d:inventory.entries) {
        if(!eligible(d.name)) continue;
        auto& r=runtimes[d.name];
        if(!r.config.name.empty()) continue;
        r.config=Policy::read(d.name);
        r.arm(signInSession && !initialized,GetTickCount64());
        if(selected.empty() || (d.name==stored(L"ManagedDistribution") && !initialized)) selected=d.name;
    }
    initialized=true;
    if(setup.step && setup.draft.name.empty() && activeRuntime()) setup.draft=activeRuntime()->config;
}
namespace desk {bool approve(const wstring&);void information(const wstring&);void requestControl(int);}
void info(const wstring& text) {desk::information(text);}
bool confirm(const wstring& text) {return desk::approve(text);}
namespace desk {bool working();}
void updateLogin() {
    if(microsoft.valid() && microsoft.wait_for(std::chrono::milliseconds(0))==std::future_status::ready) {
        auto ok=microsoft.get();
        if(!ok) info(tr(L"Could not download, verify or open Microsoft Autologon. No sign-in change was requested by Pulse.",
            L"Не удалось загрузить, проверить или открыть Microsoft Autologon. Pulse не изменял вход в Windows."));
        InvalidateRect(panel,nullptr,FALSE);
    }
    if(probing.valid() && probing.wait_for(std::chrono::milliseconds(0))==std::future_status::ready) {
        auto found=probing.get();
        if(found.machine==selected && setup.step==3) {
            setup.scan=std::move(found);setup.first=0;
            if(!setup.scan.userOk) info(tr(L"User systemd is unavailable. Check systemd and the default Linux user.",
                L"Нет доступа к systemd пользователя. Проверьте systemd и пользователя Linux."));
        }
        nextScan=0;InvalidateRect(panel,nullptr,FALSE);
    }
    if(searching.valid() && searching.wait_for(std::chrono::milliseconds(0))==std::future_status::ready) {
        auto found=searching.get();schedulesKnown=found.has_value();
        if(found) schedules=std::move(*found);
        InvalidateRect(panel,nullptr,FALSE);
    }
    auto now=GetTickCount64();
    for(auto& [name,r]:runtimes) {
        if(r.pending.valid()) {
            if(r.pending.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready) continue;
            auto result=r.pending.get();
            if(r.superseded){
                r.superseded=false;r.lease.reset();r.state=Run::Paused;r.armed=false;r.relaunch=false;nextScan=0;continue;
            }
            if(r.state==Run::Stopping&&!r.relaunch&&stored(L"Hold/"+name)==L"manual")blockGuest(name,true);
            if(result.lease) r.lease=result.lease;
            if(r.state!=result.state || !result.detail.empty())
                recordEvent(name,runtimeText(result.state)+L" "+result.detail);
            r.state=result.state;nextScan=0;
            if(r.state==Run::Running) r.failures=0;
            if(!r.config.keep || r.state==Run::Conflict ||
               ((r.state==Run::Failed || r.state==Run::Stopped) && !r.config.recover)) r.armed=false;
            r.due=now+1000*(r.state==Run::Running?45:Runtime::retrySeconds(r.failures++));
            if(!r.armed) r.lease.reset();
            if(r.relaunch) {
                r.relaunch=false;
                if(result.state==Run::Paused) r.resume();
            }
            if(page==Controls && name==stored(L"ManagedDistribution")) reloadProfile=true;
            InvalidateRect(panel,nullptr,FALSE);
        }
        if(!r.lease&&!desk::autoMachine(r.config)&&r.due!=0)continue;
        if(!desk::working() && now>=r.due && r.state==Run::Paused){r.checkExpiry();if(!r.armed)r.due=now+3000;}
        if(!r.armed || now<r.due || operation.valid() || unitBusy() || searching.valid() || probing.valid() || desk::working()) continue;
        if(!schedulesKnown || conflicts(name) || !r.config.link.empty()) {
            r.state=Run::Conflict;r.armed=false;r.lease.reset();recordEvent(name,runtimeText(r.state));continue;
        }
        bool check=r.lease && r.lease->alive();
        if(!check && r.lease) {
            r.lease.reset();r.state=Run::Stopped;
            recordEvent(name,runtimeText(r.state));
            if(!r.config.recover) r.armed=false;
            else if(stored(L"ExternalStop/"+name)==L"pause"){r.suspend(false);recordEvent(name,runtimeText(r.state));}
            r.due=now+15000;continue;
        }
        if(!check) {
            r.state=Run::Starting;
            recordEvent(name,runtimeText(r.state));
        }
        r.pending=std::async(std::launch::async,startRuntime,r.config,check,desk::omitted(r.config));
    }
}
void beginSetup(int step) {
    previewLease.reset();setup={};setup.step=step;
    loginLink.emplace();setup.link=loginLink->state==LinkState::Owned;
    setup.tray=silent;setup.band=widget;
    if(auto r=activeRuntime()) setup.draft=r->config;

}
void rowOption(const Canvas& c,int y,int id,const wstring& text,const wstring& value=L"",int checkedState=-1) {
    bool hot=mainUI.hot==id && id;
    c.box(16,y,412,39,hot?faint:card,6);
    if(id) mainUI.regions.push_back({{c.p(16),c.p(y),c.p(428),c.p(y+39)},id});
    c.text(28,y,value.empty()?335:204,39,text,13,id?white:muted,true);
    if(checkedState>=0) switches(c,380,y+10,id,checkedState!=0);
    else c.text(231,y,184,39,value.empty()?L"›":value,value.empty()?19:13,hot?white:muted,false,DT_RIGHT);
}
void sectionTitle(const Canvas& c,int y,const wstring& text) {
    c.text(18,y,404,24,text,12,muted,true);
}
void settingsHome(const Canvas& c) {
    sectionTitle(c,98,tr(L"SETTINGS",L"НАСТРОЙКИ"));
    rowOption(c,128,WidgetPage,tr(L"Taskbar and quick actions",L"Панель задач и быстрые действия"));
    rowOption(c,171,MonitorPage,tr(L"Monitoring and display",L"Мониторинг и отображение"));
    rowOption(c,214,Startup,tr(L"Startup and automation",L"Запуск и автоматизация"));
    rowOption(c,257,Language,tr(L"Language",L"Язык"),russian?L"Русский":L"English");
    if(hasController()) rowOption(c,300,Controls,tr(L"Local service profile",L"Локальный профиль служб"));
    sectionTitle(c,359,tr(L"PROJECT",L"ПРОЕКТ"));
    rowOption(c,389,Support,tr(L"Support via Tribute",L"Поддержать через Tribute"),L"↗");
    c.text(19,483,402,26,L"WSL Pulse    0.7.0",12,muted);
}
void monitorSettings(const Canvas& c) {
    sectionTitle(c,92,tr(L"PREVIEW",L"СВОДКА"));
    rowOption(c,118,ToggleCompact,tr(L"Compact preview",L"Компактная сводка"),L"",compact);
    rowOption(c,161,HoverDelay,tr(L"Hover delay",L"Задержка появления"),to_wstring(hoverTimes[display.hover])+tr(L" ms",L" мс"));
    rowOption(c,204,FullHide,tr(L"Hide in full screen",L"Скрывать в полноэкранном режиме"),L"",display.fullscreen);
    sectionTitle(c,249,tr(L"MONITOR",L"МОНИТОР"));
    rowOption(c,275,ScanRate,tr(L"Refresh WSL list",L"Обновление WSL"),to_wstring(scanTimes[display.scan])+tr(L" s",L" с"));
    rowOption(c,318,ShowActions,tr(L"Overview shortcuts",L"Кнопки обзора"),L"",display.actions);
    rowOption(c,361,ShowAdvice,tr(L"Load advice",L"Советы о нагрузке"),L"",display.advice);
    rowOption(c,404,Topmost,tr(L"Keep dashboard on top",L"Окно поверх других"),L"",display.top);
    mainUI.button(c,16,480,412,34,Settings,tr(L"Done",L"Готово"));
}
wstring autoLoginSetting() {
    wchar_t flag[12]{};DWORD bytes=sizeof(flag);
    auto rc=RegGetValueW(HKEY_LOCAL_MACHINE,L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon",
        L"AutoAdminLogon",RRF_RT_REG_SZ,nullptr,flag,&bytes);
    if(rc==ERROR_FILE_NOT_FOUND) return tr(L"Off",L"Выкл.");
    if(rc!=ERROR_SUCCESS) return L"—";
    return !wcscmp(flag,L"1")?tr(L"On",L"Вкл."):tr(L"Off",L"Выкл.");
}
void startupPage(const Canvas& c) {
    auto r=activeRuntime();
    auto& p=setup.draft;
    auto& ui=mainUI;
    auto note=[&](int y,const wstring& text,COLORREF color=muted){c.text(19,y,406,26,text,13,color);};
    auto title=[&](const wstring& name){
        c.text(18,96,350,30,name,17,white,true);
        c.text(366,96,60,30,to_wstring(setup.step)+L" / 4",13,mint,true,DT_RIGHT);
        for(int i=0;i<4;i++) c.box(18+103*i,132,97,2,i<setup.step?mint:faint,1);
    };
    auto nav=[&]{
        ui.button(c,16,480,116,38,setup.step==1?SkipSetup:BackSetup,setup.step==1?tr(L"Skip",L"Пропустить"):tr(L"Back",L"Назад"));
        ui.button(c,140,480,142,38,TestConfig,tr(L"Check",L"Проверить"));
        ui.button(c,290,480,138,38,setup.step==4?SaveSetup:NextSetup,setup.step==4?tr(L"Apply",L"Применить"):tr(L"Continue",L"Далее"),true);
    };
    if(setup.step==1) {
        title(tr(L"Welcome to WSL Pulse",L"Добро пожаловать в WSL Pulse"));
        note(147,tr(L"Choose a starting point for one distribution.",L"Выберите режим для одного дистрибутива."));
        auto names=std::array{tr(L"Monitor only",L"Наблюдение"),tr(L"Personal",L"Личный"),tr(L"Server",L"Сервер"),tr(L"Custom",L"Свой режим")};
        auto desc=std::array{tr(L"Leave Linux startup off",L"Без автозапуска Linux"),tr(L"Start once after sign-in",L"Запуск после входа"),
            tr(L"Keep running and recover after a stop",L"Поддерживать работу и восстанавливать"),
            tr(L"Edit the saved settings",L"Изменить текущие настройки")};
        for(int i=0;i<4;++i) {
            int y=184+64*i,id=PickMode+i+100;
            c.box(16,y,412,57,mainUI.hot==id?faint:card,7);
            ui.regions.push_back({{c.p(16),c.p(y),c.p(428),c.p(y+57)},id});
            c.box(30,y+22,13,13,setup.mode==i?mint:muted,7);
            if(setup.mode!=i)c.box(32,y+24,9,9,card,5);
            c.text(56,y+3,354,24,names[i],14,white,true);
            c.text(56,y+26,358,24,desc[i],13,muted);
        }
        note(442,tr(L"Existing boot tasks stay in place.",L"Существующие задачи сохранятся."));
        nav();return;
    }
    if(setup.step==2) {
        title(tr(L"Distribution",L"Дистрибутив"));
        rowOption(c,151,PickMachine,tr(L"Distribution",L"Дистрибутив"),selected.empty()?tr(L"Choose…",L"Выбрать…"):selected);
        if(!p.link.empty()) {
            rowOption(c,202,ImportTask,tr(L"Linked task",L"Связанная задача"),p.link);
            note(254,tr(L"The linked task manages this distribution.",L"Запуском управляет связанная задача."),mint);
            note(282,tr(L"Pulse will not start a second copy.",L"Pulse не запустит второй экземпляр."));
            if(hasController() && selected==stored(L"ManagedDistribution")) {
                rowOption(c,325,Controls,tr(L"Service profile",L"Профиль служб"));
                rowOption(c,372,ConvertProfile,tr(L"Prepare migration",L"Подготовить перенос"));
            }
        } else {
            rowOption(c,196,StartOn,tr(L"Start at sign-in",L"Запуск при входе"),L"",p.login);
            rowOption(c,241,DelayTime,tr(L"Delay",L"Задержка"),to_wstring(p.delay)+tr(L" s",L" с"));
            rowOption(c,286,KeepOn,tr(L"Keep running while Pulse is open",L"Поддерживать при открытом Pulse"),L"",p.keep);
            rowOption(c,331,RepairOn,tr(L"Recover WSL and selected services",L"Восстанавливать WSL и службы"),L"",p.recover);
            rowOption(c,376,ImportTask,tr(L"Link existing task",L"Подключить задачу"),searching.valid()?L"…":to_wstring(schedules.size()));
            note(427,p.keep?tr(L"Use Pause before manually stopping WSL.",L"Перед остановкой WSL нажмите «Пауза»."):
                tr(L"Set up pre-sign-in boot separately in Startup.",L"Запуск до входа настраивается в разделе «Запуск»."));
        }
        nav();return;
    }
    if(setup.step==3) {
        title(tr(L"Services and timers",L"Службы и таймеры"));
        note(140,selected+L"   ·   "+to_wstring(p.services.size())+L" / 32");
        ui.button(c,16,173,201,34,UnitScan,probing.valid()?tr(L"Reading…",L"Чтение…"):tr(L"Discover units",L"Найти юниты"));
        ui.button(c,225,173,203,34,ScenarioCopy,tr(L"Load scenario",L"Из сценария"));
        auto& list=setup.scan.units;
        if(list.empty()) {
            note(231,tr(L"Select user or system units to start and monitor.",L"Выберите службы или таймеры."));
            note(258,tr(L"System units use Linux root. Eco skips optional units.",L"Системные юниты требуют root в Linux."));

        }
        for(int i=0;i<5 && setup.first+i<int(list.size());++i) {
            auto& u=list[setup.first+i];
            auto item=std::find_if(p.services.begin(),p.services.end(),[&](auto& step){return step.unit.id()==u.id();});
            auto tag=item==p.services.end()?L"  ":item->optional?L"◇ ":L"✓ ";
            rowOption(c,215+42*i,UnitCheck+i,tag+u.id(),L"",item!=p.services.end());
        }
        if(!list.empty()) {
            ui.button(c,16,430,105,30,UnitPrev,tr(L"Previous",L"Назад"));
            c.text(125,430,190,30,to_wstring(setup.first/5+1)+L" / "+to_wstring((list.size()+4)/5),13,muted,false,DT_CENTER);
            ui.button(c,323,430,105,30,UnitNext,tr(L"Next",L"Далее"));
        }
        nav();return;
    }
    if(setup.step==4) {
        title(tr(L"Windows and taskbar",L"Windows и панель задач"));
        rowOption(c,148,StageLink,tr(L"Launch Pulse at sign-in",L"Запускать Pulse при входе"),L"",setup.link);
        rowOption(c,192,StageTray,tr(L"Start minimized to tray",L"Запускать в трее"),L"",setup.tray);
        rowOption(c,236,StageWidget,tr(L"Show taskbar widget",L"Виджет на панели задач"),L"",setup.band);
        rowOption(c,280,AccountInfo,tr(L"Automatic sign-in",L"Автоматический вход"),microsoft.valid()?L"…":autoLoginSetting());
        note(324,tr(L"Microsoft Autologon opens separately.",L"Microsoft Autologon откроется отдельно."));
        sectionTitle(c,361,tr(L"REVIEW",L"ПРОВЕРКА"));
        note(386,p.name+L"   ·   "+(!p.link.empty()?tr(L"External task",L"Внешняя задача"):p.keep?tr(L"Keep running",L"Поддержание"):p.login?tr(L"Sign-in",L"Вход"):tr(L"Monitor only",L"Наблюдение")),mint);
        note(416,to_wstring(p.delay)+tr(L" s delay  ·  Units  ",L" с задержки  ·  Юниты  ")+to_wstring(p.services.size()));
        nav();return;
    }
    if(setup.step==5) {
        sectionTitle(c,100,tr(L"STARTUP HISTORY  /  LOCAL ONLY",L"ЖУРНАЛ ЗАПУСКА  /  ЛОКАЛЬНО"));
        if(setup.history.empty()) note(150,tr(L"No events yet.",L"Событий пока нет."));
        for(int i=0;i<10 && setup.first+i<int(setup.history.size());++i) note(137+32*i,setup.history[setup.first+i]);
        ui.button(c,16,480,126,37,BackSetup,tr(L"Close",L"Закрыть"));
        ui.button(c,150,480,135,37,LogPrev,tr(L"Newer",L"Новее"));
        ui.button(c,293,480,135,37,LogNext,tr(L"Older",L"Старее"));return;
    }
    bool linked=r && !r->config.link.empty();
    sectionTitle(c,95,tr(L"STARTUP AND AUTOMATION",L"ЗАПУСК И АВТОМАТИЗАЦИЯ"));
    rowOption(c,122,PickMachine,tr(L"Distribution",L"Дистрибутив"),selected.empty()?L"—":selected);
    c.box(16,168,412,89,card,7);
    note(172,linked?r->config.link:r?runtimeText(r->state):tr(L"No distribution selected",L"Нет дистрибутива"),mint);
    if(linked) {
        bool local=hasController() && selected==stored(L"ManagedDistribution");
        ui.button(c,24,208,195,39,local?Controls:ImportTask,local?tr(L"Service profile",L"Профиль служб"):tr(L"Linked task",L"Связь"));
        bool ready=local && !stored(L"Import/"+selected).empty();
        ui.button(c,227,208,193,39,ready?ConvertProfile:StartupMenu,ready?tr(L"Migrate…",L"Перенести…"):tr(L"Task Scheduler",L"Планировщик"));
    } else {
        ui.button(c,24,208,195,39,RuntimeNow,r && r->paused()?tr(L"Resume",L"Продолжить"):tr(L"Start now",L"Запустить"));
        ui.button(c,227,208,193,39,RuntimePause,tr(L"Pause…",L"Пауза…"));
    }
    rowOption(c,265,Configure,tr(L"Distribution settings",L"Настройки запуска"),linked?tr(L"Linked",L"Подключено"):r && r->config.keep?tr(L"Keep running",L"Поддержание"):r && r->config.login?tr(L"At sign-in",L"При входе"):tr(L"Manual",L"Вручную"));
    rowOption(c,308,Schedule,tr(L"Before Windows sign-in",L"До входа в Windows"),linked?tr(L"External task",L"Внешняя задача"):hasBoot(selected)?tr(L"Boot task",L"Загрузка"):tr(L"Off",L"Выкл."));
    rowOption(c,351,StageLink,tr(L"Launch Pulse at sign-in",L"Запускать Pulse при входе"),L"",loginLink && loginLink->state==LinkState::Owned);
    rowOption(c,394,AccountInfo,tr(L"Automatic sign-in",L"Автоматический вход"),microsoft.valid()?L"…":autoLoginSetting());
    ui.button(c,16,450,132,38,Wizard,tr(L"Setup wizard",L"Мастер"));
    ui.button(c,156,450,132,38,History,tr(L"History",L"Журнал"));
    ui.button(c,296,450,132,38,TestConfig,tr(L"Check",L"Проверка"));
    note(495,searching.valid()?tr(L"Looking for tasks…",L"Поиск задач…"):schedulesKnown?
        tr(L"Each distribution has its own settings.",L"Настройки сохраняются отдельно для каждой ОС."):
        tr(L"Task Scheduler unavailable",L"Планировщик недоступен"));
}
int chooseMenu(const std::vector<wstring>& options,int picked) {
    auto m=CreatePopupMenu();
    for(int i=0;i<int(options.size());i++) {
        wstring caption;
        for(auto ch:options[i]) {if(ch==L'&') caption+=L'&';caption+=ch;}
        AppendMenuW(m,MF_STRING|(i==picked?MF_CHECKED:0),i+1,caption.c_str());
    }
    POINT pt{};GetCursorPos(&pt);
    int result=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,0,panel,nullptr);
    DestroyMenu(m);return result-1;
}
void shortcuts(const Canvas& c,int y,const Buttons& buttons) {
    for(int i=0;i<3;i++) {
        int x=16+i*140;
        mainUI.button(c,x,y,132,52,Next+i,L"");
        c.text(x+4,y+2,124,19,tr(L"Action ",L"Действие ")+to_wstring(i+1),11,muted,false,DT_CENTER);
        c.text(x+4,y+20,124,27,label(buttons[i]),13,white,true,DT_CENTER);
    }
}
void selector(const Canvas& c) {
    bool blocks=picker>=ForwardBlock;
    c.text(18,100,405,34,blocks?tr(L"Preview content",L"Содержимое сводки"):tr(L"Select an action",L"Выберите действие"),17,white,true);
    int n=0;
    for(int i=0;i<(blocks?int(BlockCount):int(choices.size()));i++) {
        if(!blocks && !allowed(choices[i],hasController(),profile)) continue;
        auto& d=prefs.details[std::max(0,editing)];
        bool active=blocks?d.blocks[picker-ForwardBlock]==i:
            (editing>=0?d.buttons:prefs.buttons)[picker-Next]==choices[i];
        mainUI.button(c,16+210*(n%2),148+40*(n/2),202,34,Pick+i,
            (active?wstring(L"✓   "):L"")+(blocks?blockName(i):label(choices[i])),active);
        ++n;
    }
    mainUI.button(c,16,484,412,34,Cancel,tr(L"Cancel",L"Отмена"));
}
void editDetail(const Canvas& c) {
    auto& d=prefs.details[editing];
    c.text(18,100,270,36,metricName(editing),18,white,true);
    c.text(269,104,103,28,tr(L"Preview",L"Сводка"),13,muted,true,DT_RIGHT);
    switches(c,388,109,Enabled,d.enabled);
    c.text(18,149,400,21,tr(L"CAPSULE",L"ГРУППИРОВКА"),12,muted,true);
    for(int i=0;i<4;i++) mainUI.button(c,16+i*105,177,97,32,Group+i,
        i?tr(L"Group ",L"Группа ")+to_wstring(i):tr(L"Separate",L"Отдельно"),i==d.group);
    if(compact) rowOption(c,227,ExpandIndicator,tr(L"Detailed preview",L"Подробная сводка"),L"",d.expanded);
    if(briefMode(editing)) {
        rowOption(c,280,ForwardBlock,tr(L"Content",L"Содержимое"),blockName(d.blocks[0]));
        rowOption(c,324,Next,tr(L"Quick action",L"Быстрое действие"),label(d.buttons[0]));
        c.text(19,376,410,26,tr(L"Full layout and other actions are saved.",L"Полная раскладка и остальные действия сохранены."),12,muted);
    } else {
        for(int row=0;row<2;row++) {
            int x=16+row*210;
            mainUI.button(c,x,278,202,59,ForwardBlock+row,L"");
            c.text(x+9,282,184,20,row?tr(L"Bottom",L"Снизу"):tr(L"Top",L"Сверху"),12,muted,false,DT_CENTER);
            c.text(x+5,302,192,28,blockName(d.blocks[row]),14,white,true,DT_CENTER);
        }
        sectionTitle(c,345,tr(L"QUICK ACTIONS",L"БЫСТРЫЕ ДЕЙСТВИЯ"));
        shortcuts(c,373,d.buttons);
    }
    mainUI.button(c,16,478,170,36,ResetOne,tr(L"Reset indicator",L"Сбросить индикатор"));
    mainUI.button(c,196,478,232,36,WidgetPage,tr(L"Done",L"Готово"),true);
}
Catalog catalog;
Watch watch;
std::future<Catalog> discovery;
int filter=0,unitScroll=0,menuScroll=0;
ULONGLONG nextDiscovery=0,lastRead=0;
bool pendingRead=false;
wstring search;
std::vector<Unit> visibleUnits;
std::vector<wstring> machineMenu;
bool isUp(const wstring& machine) {
    for(auto& d:inventory.entries) if(d.name==machine) return inventory.known && d.running;
    return false;
}
void clearDetails();
void selectMachine(wstring name) {
    if(name!=watch.machine) {
        clearDetails();watch.select(name);catalog={};unitScroll=0;search.clear();filter=0;lastRead=0;pendingRead=false;
    }
}
void readServices() {
    if(unitBusy() || discovery.valid() || !isUp(watch.machine) || operation.valid()) {
        pendingRead=true;
        return;
    }
    pendingRead=false;
    nextDiscovery=GetTickCount64()+20000;
    discovery=std::async(std::launch::async,discover,watch.machine);
}
void discoveryTick() {
    if(discovery.valid() && discovery.wait_for(std::chrono::milliseconds(0))==std::future_status::ready) {
        auto result=discovery.get();
        if(result.machine==watch.machine) {
            catalog=std::move(result);
            lastRead=GetTickCount64();
            nextDiscovery=lastRead+20000;
        }
        InvalidateRect(panel,nullptr,FALSE);
        InvalidateRect(mini,nullptr,FALSE);
    }
    if(page==Machines && IsWindowVisible(panel) && !discovery.valid() && !operation.valid() &&
        isUp(watch.machine) && (pendingRead || (watch.live && GetTickCount64()>=nextDiscovery))) readServices();
}
wstring unitState(const Unit& u) {
    if(u.active==L"active") return u.sub==L"running"?tr(L"Running",L"Работает"):u.sub;
    if(u.active==L"failed") return tr(L"Failed",L"Ошибка");
    if(u.active==L"inactive") return tr(L"Inactive",L"Остановлена");
    if(!u.active.empty()) return u.active;
    return u.startup.empty()?L"—":u.startup;
}
COLORREF unitColor(const Unit& u) {
    return u.active==L"active"?mint:u.active==L"failed"?orange:muted;
}
enum { Inspect=200, ReturnList=210, Logs, Stats, Scenarios, RunPlan, ReadDetail, StartOne=220,
       ScenarioSlot=230, AddStep=240, RemoveStep=250 };
enum class View { List, Details, Journal, Plans };
View view=View::List;
int slot=0,logScroll=0;
Plan plan;
Unit chosen;
Reading reading;
std::vector<wstring> logLines;
std::future<Reading> sampling;
std::future<Outcome> executing;
bool unitBusy() {return executing.valid();}
bool readingLogs=false,reload=false;
ULONGLONG nextSample=0;
wstring submittedMachine;
void clearDetails() {
    view=View::List;reading={};chosen={};logLines.clear();logScroll=0;reload=false;plan.clear();
}
void loadPlan() {
    plan=parsePlan(stored(planKey(watch.machine,slot)));
}
void serviceRead() {
    if((view!=View::Details && view!=View::Journal) || !isUp(watch.machine) ||
       executing.valid() || operation.valid() || !addressable(chosen)) return;
    if(sampling.valid()) {reload=true;return;}
    readingLogs=view==View::Journal;
    reload=false;
    sampling=std::async(std::launch::async,sampleUnit,watch.machine,chosen,readingLogs);
}
void pollOperations() {
    if(sampling.valid() && sampling.wait_for(std::chrono::milliseconds(0))==std::future_status::ready) {
        auto result=sampling.get();
        if(result.machine==watch.machine && result.id==chosen.id() && !executing.valid() && !reload) {
            if(view==View::Journal && readingLogs) {
                logLines.clear();logScroll=0;
                if(!result.journal) logLines.push_back(tr(L"Journal unavailable",L"Журнал недоступен"));
                else if(result.journal->empty()) logLines.push_back(tr(L"No visible errors",L"Доступных ошибок нет"));
                else for(auto& line:*result.journal) {
                    for(size_t p=0;p<line.size() && logLines.size()<1000;p+=43)
                        logLines.push_back(line.substr(p,43));
                }
            } else if(view==View::Details && !readingLogs) {
                result.compare(reading);
                reading=std::move(result);
                nextSample=GetTickCount64()+4000;
            }
        }
        InvalidateRect(panel,nullptr,FALSE);
    }
    if(executing.valid() && executing.wait_for(std::chrono::milliseconds(0))==std::future_status::ready) {
        auto result=executing.get();
        if(submittedMachine==watch.machine) {
            reading={};nextSample=0;pendingRead=true;
        }
        auto msg=submittedMachine+tr(L"\nCompleted steps: ",L"\nВыполнено шагов: ")+to_wstring(result.done);
        if(!result.failed.empty()) msg+=tr(L"\nCheck the state of ",L"\nПроверьте состояние ")+result.failed+
            tr(L"\nRemaining steps skipped. A timed-out job may still finish.",
               L"\nОстальные шаги пропущены. После тайм-аута служба ещё может завершить операцию.");
        MessageBoxW(panel,msg.c_str(),L"WSL Pulse",MB_OK|(result.failed.empty()?MB_ICONINFORMATION:MB_ICONWARNING));
        InvalidateRect(panel,nullptr,FALSE);
    }
    if(page==Machines && IsWindowVisible(panel) && !sampling.valid() &&
        (reload || (view==View::Details && GetTickCount64()>=nextSample))) serviceRead();
}
wstring actionTitle(int i) {
    return std::array{tr(L"Start",L"Запустить"),tr(L"Stop",L"Остановить"),tr(L"Restart",L"Перезапуск")}[i];
}
void confirmPlan(Plan steps) {
    if(steps.empty() || busyRuntime() || operation.valid() || executing.valid()) return;
    wstring machine=watch.machine;
    wstring msg=machine+L"\n";
    bool system=false;
    for(auto& step:steps) {
        if(!isUp(machine) || catalog.machine!=machine || !listed(catalog,step.unit)) {
            MessageBoxW(panel,tr(L"Refresh the service list first.",L"Проверьте список служб и обновите его."),
                L"WSL Pulse",MB_OK|MB_ICONWARNING);
            return;
        }
        system|=!step.unit.user;
        msg+=L"\n"+actionTitle(int(step.action))+L"    "+step.unit.id();
    }
    if(system) msg+=tr(L"\n\nSystem services will run commands as Linux root.",
        L"\n\nКоманды системных служб будут выполнены от root в Linux.");
    msg+=tr(L"\n\nWork may be interrupted. Completed steps are not rolled back. Continue?",
        L"\n\nРабота приложений может прерваться. Выполненные шаги не откатываются. Продолжить?");
    if(MessageBoxW(panel,msg.c_str(),L"WSL Pulse",MB_OKCANCEL|MB_DEFBUTTON2|MB_ICONWARNING)!=IDOK) return;
    submittedMachine=machine;
    executing=std::async(std::launch::async,executePlan,machine,std::move(steps));
}
void serviceAction(int id) {
    if(id>=Inspect && id<Inspect+7 && unitScroll+id-Inspect<int(visibleUnits.size())) {
        clearDetails();chosen=visibleUnits[unitScroll+id-Inspect];
        view=View::Details;serviceRead();
    }
    if(id==ReturnList) {clearDetails();if(pendingRead) readServices();}
    if(id==Logs || id==Stats) {
        view=id==Logs?View::Journal:View::Details;
        logScroll=0;logLines.clear();serviceRead();
    }
    if(id==ReadDetail) serviceRead();
    if(id==Scenarios) {view=View::Plans;loadPlan();}
    if(id>=ScenarioSlot && id<ScenarioSlot+3) {slot=id-ScenarioSlot;loadPlan();}
    if(id>=RemoveStep && id<RemoveStep+int(plan.size())) {
        plan.erase(plan.begin()+(id-RemoveStep));
        storeText(planKey(watch.machine,slot),serialize(plan));
    }
    if(id>=AddStep && id<AddStep+3 && addressable(chosen)) {
        auto it=std::find_if(plan.begin(),plan.end(),[](auto& step){return step.unit.id()==chosen.id();});
        if(it!=plan.end()) it->action=Change(id-AddStep);
        else if(plan.size()<8) plan.push_back({chosen,Change(id-AddStep)});
        else MessageBoxW(panel,tr(L"Maximum eight steps",L"Максимум восемь шагов"),L"WSL Pulse",MB_OK);
        storeText(planKey(watch.machine,slot),serialize(plan));
    }
    if(id==RunPlan) confirmPlan(plan);
    if(id>=StartOne && id<StartOne+3) confirmPlan({{chosen,Change(id-StartOne)}});
    InvalidateRect(panel,nullptr,FALSE);
}
void scenarioPage(const Canvas& c) {
    mainUI.button(c,16,99,98,31,ReturnList,tr(L"Services",L"К списку"));
    c.text(125,99,302,31,watch.machine,15,white,true,DT_RIGHT);
    for(int i=0;i<3;i++) mainUI.button(c,16+i*140,139,132,31,ScenarioSlot+i,
        tr(L"Scenario ",L"Сценарий ")+to_wstring(i+1),i==slot);
    c.box(16,180,412,205,card,7);
    for(int i=0;i<int(plan.size());i++) {
        int y=184+25*i;
        c.text(25,y,252,22,plan[i].unit.id(),12,white);
        c.text(277,y,109,22,actionTitle(int(plan[i].action)),12,muted,true,DT_RIGHT);
        mainUI.button(c,394,y,26,21,RemoveStep+i,L"×");
    }
    if(plan.empty()) c.text(22,231,400,80,tr(L"Open a service to add its action here",
        L"Откройте службу, чтобы добавить действие"),14,muted,false,DT_CENTER);
    if(!chosen.name.empty()) {
        c.text(18,390,409,27,tr(L"Add or change   ",L"Добавить или изменить   ")+chosen.name,12,muted);
        for(int i=0;i<3;i++) mainUI.button(c,16+140*i,419,132,32,AddStep+i,L"+ "+actionTitle(i),false,12);
    } else c.text(18,395,410,50,tr(L"Runs in order • Stops on the first error",L"Шаги идут по порядку до первой ошибки"),13,muted);
    if(!plan.empty() && !executing.valid())
        mainUI.button(c,16,470,412,42,RunPlan,tr(L"Review and run",L"Проверить и выполнить"),true);
    else if(executing.valid()) c.text(16,470,410,40,tr(L"Running…",L"Выполняется…"),14,mint,true,DT_CENTER);
}
void detailPage(const Canvas& c) {
    mainUI.button(c,16,98,89,32,ReturnList,tr(L"Services",L"К списку"));
    c.text(115,98,312,32,watch.machine+L"    ·    "+(chosen.user?tr(L"User",L"Личная"):tr(L"System",L"Системная")),13,muted,false,DT_RIGHT);
    c.text(18,136,410,33,chosen.name,17,white,true);
    bool logs=view==View::Journal;
    mainUI.button(c,16,178,132,31,Stats,tr(L"Status",L"Состояние"),!logs);
    mainUI.button(c,156,178,132,31,Logs,tr(L"Errors",L"Ошибки"),logs);
    mainUI.button(c,296,178,132,31,ReadDetail,sampling.valid()?L"…":tr(L"Refresh",L"Обновить"));
    if(!addressable(chosen) || !isUp(watch.machine)) {
        c.text(17,290,410,55,isUp(watch.machine)?tr(L"Unsupported unit or template",L"Шаблон или неподдерживаемое имя"):
            tr(L"Distribution is stopped",L"Дистрибутив остановлен"),14,muted,false,DT_CENTER);return;
    }
    if(logs) {
        c.box(16,222,412,249,card,8);
        logScroll=std::clamp(logScroll,0,std::max(0,int(logLines.size())-11));
        for(int i=0;i<11 && i+logScroll<int(logLines.size());i++)
            c.text(25,229+i*21,391,21,logLines[i+logScroll],12,white);
        c.text(18,478,408,32,tr(L"Last 20 errors • Scroll to read • May contain private data",
            L"До 20 ошибок • Прокрутка • Возможны личные данные"),12,muted);
        return;
    }
    c.box(16,221,412,84,card,8);
    auto& r=reading;
    wstring stateText=r.ok?r.state+L"   ·   "+r.sub:sampling.valid()?tr(L"Checking…",L"Проверка…"):tr(L"No status",L"Нет данных");
    c.text(28,228,237,33,stateText,15,r.state==L"active"?mint:r.state==L"failed"?orange:white,true);
    if(r.ok && !executing.valid() && (r.startup==L"enabled" || r.startup==L"disabled"))
        mainUI.button(c,285,229,130,30,ServiceBoot,r.startup+L"  ›");
    else c.text(270,228,145,33,r.startup,13,muted,false,DT_RIGHT);
    c.text(28,264,387,29,L"PID  "+(r.pid.empty()||r.pid==L"0"?L"—":r.pid)+
        tr(L"       Tasks  ",L"       Задач  ")+(counter(r.tasks)?r.tasks:L"—"),13,muted);
    for(int i=0;i<2;i++) {
        int x=16+i*210;
        c.box(x,314,202,72,card,7);
        c.text(x+12,321,182,21,i?L"RAM":tr(L"CPU   /   one core",L"CPU   /   одно ядро"),12,muted,true);
        auto val=i?(r.ram?std::format(L"{:.1f}",double(*r.ram)/1048576.)+tr(L" MiB",L" МиБ"):L"—"):
            r.load<0?L"—":std::format(L"{:.2f}%",r.load);
        c.text(x+12,343,180,34,val,20,i?teal:blue,true);
    }
    if(executing.valid()) c.text(16,397,410,40,tr(L"Running…",L"Выполняется…"),14,mint,true,DT_CENTER);
    else if(r.ok) for(int i=0;i<3;i++) mainUI.button(c,16+i*140,401,132,35,StartOne+i,actionTitle(i));
    else c.text(16,397,410,40,tr(L"Waiting for service data",L"Ожидание данных службы"),13,muted,false,DT_CENTER);
    mainUI.button(c,16,452,412,36,Scenarios,tr(L"Add to a scenario",L"Добавить в сценарий"));
    c.text(18,494,410,25,tr(L"Updates every 4 seconds • CPU requires two samples",
        L"Замер каждые 4 секунды • CPU появится со второго замера"),12,muted);
}
void unitList(const Canvas& c) {
    if(view==View::Plans) return scenarioPage(c);
    if(view!=View::List) return detailPage(c);
    bool up=isUp(watch.machine);
    bool ready=up && catalog.running && watch.machine==catalog.machine;
    if(picker==SelectMachine) {
        c.text(18,96,400,34,tr(L"Choose a distribution",L"Выберите дистрибутив"),16,white,true);
        menuScroll=std::clamp(menuScroll,0,std::max(0,int(machineMenu.size())-8));
        for(int i=0;i<8 && i+menuScroll<int(machineMenu.size());i++) {
            auto& name=machineMenu[i+menuScroll];
            mainUI.button(c,16,143+i*41,412,35,Pick+i,name+(isUp(name)?L"   •   ON":L"   •   OFF"),name==watch.machine);
        }
        mainUI.button(c,16,481,412,34,Cancel,tr(L"Cancel",L"Отмена"));
        return;
    }
    mainUI.button(c,16,100,206,34,SelectMachine,watch.machine.empty()?tr(L"Choose WSL",L"Выбрать WSL"):watch.machine);
    mainUI.button(c,228,100,97,34,AutoRead,tr(L"Live 20s",L"Авто 20 с"),watch.live);
    mainUI.button(c,331,100,97,34,ReadNow,discovery.valid()?L"…":tr(L"Refresh",L"Обновить"));
    for(int i=0;i<4;i++) {
        auto title=std::array{tr(L"All",L"Все"),tr(L"User",L"Личные"),tr(L"System",L"Система"),tr(L"★ Pinned",L"★ Избранное")}[i];
        mainUI.button(c,16+105*i,143,97,30,Filter+i,title,filter==i,12);
    }
    c.box(16,182,412,31,card,6);
    c.text(27,182,350,31,search.empty()?tr(L"Type to filter services…",L"Начните вводить имя службы…"):search,13,search.empty()?muted:white);
    if(!search.empty()) mainUI.button(c,396,182,32,31,ClearSearch,L"×");
    visibleUnits.clear();
    if(ready) for(auto& u:catalog.units) {
        if(filter==1 && !u.user) continue;
        if(filter==2 && u.user) continue;
        if(filter==3 && !watch.stars.contains(u.id())) continue;
        if(!search.empty() && std::search(u.name.begin(),u.name.end(),search.begin(),search.end(),
           [](wchar_t a,wchar_t b){return towlower(a)==towlower(b);})==u.name.end()) continue;
        visibleUnits.push_back(u);
    }
    if(filter==3) for(auto& id:watch.stars) {
        if(ready && std::any_of(catalog.units.begin(),catalog.units.end(),[&](auto& u){return u.id()==id;})) continue;
        auto name=id.substr(id.find(L'/')+1);
        if(search.empty() || name.find(search)!=wstring::npos)
            visibleUnits.push_back({name,L"",L"",L"",id.starts_with(L"user/")});
    }
    auto count=int(visibleUnits.size());
    unitScroll=std::clamp(unitScroll,0,std::max(0,count-7));
    c.box(16,222,412,240,card,8);
    for(int i=0;i<7 && i+unitScroll<count;i++) {
        const auto& u=visibleUnits[i+unitScroll];
        bool pinned=watch.stars.contains(u.id());
        int y=226+33*i;
        mainUI.button(c,21,y,31,28,Pin+i,pinned?L"★":L"☆",pinned,16);
        mainUI.regions.push_back({{c.p(55),c.p(y),c.p(417),c.p(y+28)},Inspect+i});
        if(mainUI.hot==Inspect+i) c.box(55,y,362,28,faint,4);
        c.text(59,y,235,28,u.name.substr(0,u.name.size()-8),13,white);
        c.text(292,y,21,28,u.user?L"U":L"S",11,muted,true,DT_CENTER);
        c.text(314,y,100,28,unitState(u),12,unitColor(u),true,DT_RIGHT);
    }
    if(count>7) c.box(420,232+198*unitScroll/(count-7),3,18,muted,2);
    if(!count) {
        wstring msg=!inventory.known?tr(L"WSL status unavailable",L"Нет данных о WSL"):
            watch.machine.empty()?tr(L"No distributions",L"Нет дистрибутивов"):
            !up?tr(L"Stopped • No service queries",L"Остановлен • службы не опрашиваются"):
            discovery.valid()?tr(L"Reading systemd…",L"Чтение systemd…"):
            !validMachine(watch.machine)?tr(L"Unsupported distribution name",L"Имя дистрибутива не поддерживается"):
            !ready?tr(L"Refresh to inspect systemd",L"Нажмите «Обновить» для проверки systemd"):
            !catalog.userOk && !catalog.systemOk?tr(L"systemd unavailable",L"Нет доступа к systemd"):
            filter==3?tr(L"Use ☆ to pin a service",L"Нажмите ☆ рядом с нужной службой"):
            tr(L"No matches",L"Нет совпадений");
        c.text(23,308,397,56,msg,14,muted,false,DT_CENTER);
    }
    auto status=ready?to_wstring(count)+tr(L" entries  ·  ",L" записей  ·  ")+to_wstring((GetTickCount64()-lastRead)/1000)+tr(L"s ago",L" с назад"):
        tr(L"Only running distributions",L"Только работающие дистрибутивы");
    if(ready && catalog.partial) status+=tr(L"  ·  Partial data",L"  ·  Данные неполные");
    c.text(18,465,410,26,status,12,ready && catalog.partial?orange:muted);
    c.text(18,493,263,29,tr(L"Click a service for details",L"Нажмите имя для управления"),12,muted);
    if(!watch.machine.empty()) mainUI.button(c,285,492,143,30,Scenarios,tr(L"Scenarios",L"Сценарии"));
}
wstring appTitle(const App& a,bool byName) {
    if(!byName) return a.name+L"   #"+to_wstring(a.pid);
    return a.name+(a.count>1?L"  ×"+to_wstring(a.count):L"");
}
wstring appCpu(const App& a) {return a.cpu<0?L"—":std::format(L"{:.1f}%",a.cpu);}
wstring appRam(const App& a) {
    return a.ram>=(1ull<<30)?gb(a.ram):to_wstring(a.ram>>20)+tr(L" MiB",L" МиБ");
}
void resources(const Canvas& c) {
    mainUI.button(c,16,100,148,32,Grouped,grouped?tr(L"By app",L"По приложениям"):tr(L"By PID",L"По процессам"),grouped);
    mainUI.button(c,171,100,78,32,SortCpu,L"CPU ↓",sortCpu);
    mainUI.button(c,256,100,78,32,SortRam,L"RAM ↓",!sortCpu);
    mainUI.button(c,341,100,87,32,Pause,paused?tr(L"Resume",L"Далее"):tr(L"Pause",L"Пауза"),paused);
    auto list=processes.ranked(grouped,sortCpu);
    int end=std::max(0,int(list.size())-10);
    offset=std::clamp(offset,0,end);
    c.box(16,144,412,313,card,9);
    c.text(28,148,210,26,L"Windows    ·    "+to_wstring(list.size()),13,muted);
    c.text(229,148,79,26,L"CPU",12,muted,true,DT_RIGHT);
    c.text(317,148,92,26,L"RAM",12,muted,true,DT_RIGHT);
    for(int i=0;i<10 && i+offset<int(list.size());i++) {
        const auto& a=list[i+offset];
        int y=174+i*28;
        c.text(28,y,202,26,appTitle(a,grouped),13,white);
        c.text(231,y,77,26,appCpu(a),13,blue,true,DT_RIGHT);
        c.text(315,y,94,26,appRam(a),13,teal,true,DT_RIGHT);
    }
    if(end) c.box(420,175+244*offset/end,3,28,muted,2);
    c.text(17,458,410,28,tr(L"Working sets can include shared pages. Scroll for more.",
        L"Общие страницы могут учитываться несколько раз."),12,muted);
    mainUI.button(c,16,489,412,31,ToolMenu,tr(L"Windows tools",L"Инструменты Windows"));
}
void preferences(const Canvas& c) {
    if(picker) return selector(c);
    if(editing>=0) return editDetail(c);
    for(int i=0;i<2;++i) {
        int x=16+i*210;
        c.box(x,98,202,39,card,7);
        c.text(x+10,98,143,39,i?tr(L"On hover",L"При наведении"):tr(L"Taskbar",L"Панель задач"),13,white,true);
        switches(c,x+156,108,i?Preview:Widget,i?prefs.preview:widget);
    }
    c.text(18,141,410,24,tr(L"Drag the dots to reorder • Click a name to edit",
        L"Тяните за точки для сортировки • Нажмите имя для настройки"),12,muted);
    auto row=[&](int pos,int y,bool moving) {
        int i=prefs.order[pos];
        bool on=(prefs.mask&(1u<<i))!=0;
        int g=prefs.details[i].group;
        c.box(16,y,412,35,moving?RGB(68,68,68):mainUI.hot==Edit+i?faint:card,6);
        for(int a=0;a<2;a++) for(int b=0;b<3;b++)
            c.box(29+a*5,y+11+b*5,2,2,muted,1);
        c.text(50,y,162,35,metricName(i),13,on?white:muted,true);
        c.text(207,y,98,35,metricValue(i),12,muted,false,DT_RIGHT);
        c.box(316,y+7,51,21,faint,6);
        c.text(316,y+7,51,21,g?tr(L"Grp ",L"Гр. ")+to_wstring(g):L"—",11,muted,true,DT_CENTER);
        mainUI.regions.push_back({{c.p(16),c.p(y),c.p(48),c.p(y+35)},Drag+pos});
        mainUI.regions.push_back({{c.p(48),c.p(y),c.p(374),c.p(y+35)},Edit+i});
        switches(c,382,y+8,Toggle+i,on);
    };
    for(int i=0;i<6;i++) {
        if(i==dragFrom) continue;
        int pos=i;
        if(dragFrom>=0) {
            if(i>dragFrom && i<=dragTo) --pos;
            if(i<dragFrom && i>=dragTo) ++pos;
        }
        row(i,169+pos*39,false);
    }
    if(dragFrom>=0) {
        c.box(16,169+dragTo*39,412,35,faint,6);
        row(dragFrom,std::clamp(dragY-17,169,364),true);
    }
    c.text(18,405,410,23,tr(L"OVERVIEW SHORTCUTS",L"КНОПКИ ОБЗОРА"),12,muted,true);
    shortcuts(c,430,prefs.buttons);
    mainUI.button(c,16,493,103,28,Reset,tr(L"Defaults",L"Сбросить"));
    c.text(125,492,301,30,limited?tr(L"Some indicators do not fit",L"Часть показателей не помещается"):
        tr(L"Group members stay together",L"Участники группы остаются рядом"),12,muted,false,DT_RIGHT);
}
void services(const Canvas& c) {
    c.box(16,104,412,298,card,9);
    bool busy=operation.valid();
    c.text(30,112,276,32,busy?tr(L"Working…",L"Выполняется…"):report.empty()?L"—":report.front(),
        15,white,true);
    if(!busy) mainUI.button(c,306,113,108,30,Status,label(Status));
    int perColumn=report.size()>15?9:7;
    reportOffset=std::clamp(reportOffset,0,std::max(0,int(report.size())-1-2*perColumn));
    for(int i=0;i<2*perColumn && i+1+reportOffset<int(report.size());++i) {
        auto& line=report[i+1+reportOffset];
        if(line.empty()) continue;
        int x=28+(i/perColumn)*200,y=154+(i%perColumn)*(238/perColumn);
        c.box(x,y+9,7,7,line[0]=='+'?mint:line[0]=='-'?orange:muted,4);
        auto name=line.substr(1);
        bool sys=name.starts_with(L"system/");
        if(sys || name.starts_with(L"user/")) name.erase(0,name.find(L'/')+1);
        if(name.ends_with(L".service")) name.resize(name.size()-8);
        c.text(x+13,y,176,25,name,13,sys?blue:white);
    }
    c.text(18,405,410,28,tr(L"Green: active    •    Amber: inactive    •    Gray: unknown",
        L"Зелёный — активна    •    Оранжевый — нет    •    Серый — нет данных"),12,muted);
    if(!busy) for(int i=0;i<4;i++) {
        int id=StartProfile+i;
        mainUI.button(c,16+i%2*210,439+i/2*42,202,35,id,label(id));
    }
}
void networkLine(const Canvas& c,int x,int y,bool down) {
    auto color=down?mint:orange;
    Number peak=0;
    for(auto& h:history) if(h.network) peak=std::max(peak,down?h.network->down:h.network->up);
    c.text(x,y,151,23,(down?L"↓  ":L"↑  ")+metricValue(down?4:5),13,color,true);
    c.text(x,y+47,151,20,tr(L"Peak  ",L"Пик  ")+(sample.network?speed(peak):L"—"),12,muted);
    auto pen=CreatePen(PS_SOLID,c.p(2),color);
    auto old=SelectObject(c.dc,pen);
    int index=60-int(history.size());
    bool connected=false;
    for(auto& h:history) {
        int a=c.p(x+149*index++/59);
        if(!h.network) {connected=false;continue;}
        auto n=down?h.network->down:h.network->up;
        int b=c.p(y+44-int(19*n/std::max(Number(1),peak)));
        if(connected) LineTo(c.dc,a,b); else MoveToEx(c.dc,a,b,nullptr);
        connected=true;
    }
    SelectObject(c.dc,old);DeleteObject(pen);
}
void section(const Canvas& c,int y,int block) {
    c.box(12,y,343,92,card,7);
    if(block==WindowsGraphs || block==NetworkGraph) {
        for(int i=0;i<2;++i) {
            int x=23+i*171;
            if(block==NetworkGraph) {networkLine(c,x,y+11,!i);continue;}
            c.text(x,y+6,76,28,i?L"RAM":L"CPU",13,muted,true);
            c.text(x+76,y+6,74,28,metricValue(i+2),16,white,true,DT_RIGHT);
            c.graph(x,y+40,148,37,!i,i?teal:blue);
        }
        return;
    }
    c.text(23,y+4,200,23,blockName(block),13,muted,true);
    if(block==Favorites) {
        c.text(236,y+4,105,23,watch.machine,12,muted,false,DT_RIGHT);
        if(watch.stars.empty()) c.text(23,y+34,310,25,tr(L"Pin services in WSL",L"Выберите службы во вкладке WSL"),13,muted);
        int i=0;
        for(auto& id:watch.stars) {
            if(i==3) break;
            auto item=std::find_if(catalog.units.begin(),catalog.units.end(),[&](auto& u){return u.id()==id;});
            bool available=isUp(watch.machine) && catalog.running && item!=catalog.units.end();
            int b=y+26+20*i++;
            c.text(23,b,200,20,id.substr(id.find(L'/')+1),12,white);
            c.text(227,b,116,20,available?unitState(*item):L"—",12,available?unitColor(*item):muted,true,DT_RIGHT);
        }
        if(lastRead && isUp(watch.machine)) c.text(164,y+4,68,23,to_wstring((GetTickCount64()-lastRead)/1000)+tr(L"s",L" с"),11,muted);
    } else if(block==MemoryInfo) {
        c.text(191,y+4,152,23,L"VM   "+vmText(),13,white,true,DT_RIGHT);
        c.text(23,y+28,319,25,metricValue(6)+tr(L" free of ",L" свободно из ")+(sample.total?gb(sample.total):L"—"),15,white,true);
        c.box(23,y+65,319,6,faint,3);
        if(sample.memory>0) c.box(23,y+65,319*sample.memory/100,6,teal,3);
    } else if(block==LinuxList) {
        c.text(192,y+4,151,23,state(),13,white,true,DT_RIGHT);
        if(inventory.entries.empty()) c.text(23,y+33,312,29,inventory.known?
            tr(L"No distributions",L"Нет дистрибутивов"):tr(L"Waiting for WSL",L"Нет данных WSL"),13,muted);
        for(int i=0;i<std::min(4,int(inventory.entries.size()));i++) {
            auto& d=inventory.entries[i];
            int x=23+i%2*164,b=y+30+i/2*26;
            c.box(x,b+9,6,6,d.running?mint:muted,3);
            c.text(x+13,b,143,24,d.name,13,d.running?white:muted);
        }
    } else {
        bool cpu=block==TopCpu;
        auto list=processes.ranked(true,cpu);
        if(list.empty() || (cpu && list.front().cpu<0)) {
            c.text(23,y+32,312,29,tr(L"Sampling…",L"Идёт замер…"),13,muted);
            return;
        }
        for(int i=0;i<std::min(3,int(list.size()));i++) {
            int b=y+26+i*20;
            auto& a=list[i];
            c.text(23,b,220,20,appTitle(a,true),13,white);
            c.text(246,b,97,20,cpu?appCpu(a):appRam(a),13,cpu?blue:teal,true,DT_RIGHT);
        }
    }
}
int miniWidth(int which=current) {return briefMode(which)?264:miniW;}
int miniHeight(int which=current) {return briefMode(which)?(prefs.details[which].buttons[0]==Empty?82:120):miniH;}
void compactPreview(const Canvas& c,const Detail& d,int tileIndex,Surface& target) {
    int block=d.blocks[0];
    auto title=blockName(block);
    if(block==NetworkGraph) title=metricName(tileIndex==5?5:4);
    if(block==WindowsGraphs) title=tileIndex==3?L"RAM":L"CPU";
    if(block==MemoryInfo) title=tileIndex==1?tr(L"Virtual machine",L"Виртуальная машина"):tr(L"Memory",L"Память");
    c.text(13,5,205,23,title,13,white,true);
    target.button(c,221,5,32,23,Edit+tileIndex,L"⚙",false,14);
    if(block==LinuxList) {
        if(!inventory.known || inventory.entries.empty())
            c.text(13,34,238,38,inventory.known?tr(L"No distributions",L"Нет дистрибутивов"):L"—",13,muted);
        for(int i=0;i<2 && i<int(inventory.entries.size());i++) {
            auto& item=inventory.entries[i];
            int y=32+21*i;
            c.box(14,y+7,6,6,item.running?mint:muted,3);
            c.text(27,y,135,20,item.name,12,white);
            c.text(161,y,89,20,item.running?tr(L"Running",L"Работает"):tr(L"Stopped",L"Остановлен"),
                12,item.running?mint:muted,false,DT_RIGHT);
        }
    } else if(block==MemoryInfo) {
        auto msg=sample.total?gb(sample.available)+tr(L" free of ",L" свободно из ")+gb(sample.total):L"—";
        if(tileIndex==1) msg=sample.total && sample.vm?
            percent(int(100.*double(*sample.vm)/double(sample.total)+0.5))+tr(L" of physical memory",L" физической памяти"):
            tr(L"No active VM reading",L"Нет данных о ВМ");
        c.text(13,31,238,22,msg,13,white);
        c.box(14,62,236,5,faint,2);
        if(sample.total) {
            int amount=tileIndex==1?int(std::min(1.,double(sample.vm.value_or(0))/double(sample.total))*236):
                236*std::clamp(sample.memory,0,100)/100;
            if(amount>0) c.box(14,62,amount,5,tileIndex==1?blue:teal,2);
        }
    } else if(block==WindowsGraphs) {
        bool cpu=tileIndex!=3;
        c.graph(14,35,142,33,cpu,cpu?blue:teal);
        int peak=-1;
        for(auto& h:history) peak=std::max(peak,cpu?h.cpu:h.memory);
        c.text(162,30,87,18,tr(L"Peak",L"Пик"),11,muted,false,DT_RIGHT);
        c.text(162,48,87,22,percent(peak),14,white,true,DT_RIGHT);
    } else if(block==NetworkGraph) {
        bool down=tileIndex!=5;
        Number peak=0;int index=60-int(history.size());
        for(auto& h:history) if(h.network) peak=std::max(peak,down?h.network->down:h.network->up);
        auto pen=CreatePen(PS_SOLID,c.p(2),down?mint:orange);
        auto old=SelectObject(c.dc,pen);
        bool connected=false;
        for(auto& h:history) {
            int x=c.p(14+125*index++/59);
            if(!h.network) {connected=false;continue;}
            int y=c.p(67-int(32*(down?h.network->down:h.network->up)/std::max(Number(1),peak)));
            if(connected) LineTo(c.dc,x,y);else MoveToEx(c.dc,x,y,nullptr);
            connected=true;
        }
        SelectObject(c.dc,old);DeleteObject(pen);
        c.text(145,30,104,18,tr(L"Peak",L"Пик"),11,muted,false,DT_RIGHT);
        c.text(142,48,107,22,sample.network?speed(peak):L"—",12,white,true,DT_RIGHT);
    } else if(block==Favorites) {
        if(watch.stars.empty()) c.text(13,35,236,24,tr(L"Pin services in WSL",L"Отметьте службы в WSL"),12,muted);
        int i=0;
        for(auto& id:watch.stars) {
            if(i==2) break;
            auto item=std::find_if(catalog.units.begin(),catalog.units.end(),[&](auto& u){return u.id()==id;});
            bool available=isUp(watch.machine) && catalog.running && item!=catalog.units.end();
            int y=32+21*i++;
            c.text(13,y,144,20,id.substr(id.find(L'/')+1),12,white);
            c.text(157,y,93,20,available?unitState(*item):L"—",12,available?unitColor(*item):muted,false,DT_RIGHT);
        }
    } else {
        bool cpu=block==TopCpu;
        auto list=processes.ranked(true,cpu);
        if(list.empty() || (cpu && list.front().cpu<0))
            c.text(13,35,236,24,tr(L"Sampling…",L"Идёт замер…"),13,muted);
        else for(int i=0;i<2 && i<int(list.size());i++) {
            int y=32+21*i;
            c.text(13,y,154,20,appTitle(list[i],true),12,white);
            c.text(166,y,84,20,cpu?appCpu(list[i]):appRam(list[i]),12,cpu?blue:teal,true,DT_RIGHT);
        }
    }
    if(d.buttons[0]!=Empty) c.box(13,78,237,1,faint);
    if(d.buttons[0]!=Empty) target.button(c,12,85,240,26,d.buttons[0],label(d.buttons[0]),false,12);
}
void paintMini(const Canvas& c,int tileIndex=current,Surface& target=miniUI) {
    target.regions.clear();
    auto& d=prefs.details[tileIndex];
    c.box(0,0,miniWidth(tileIndex),miniHeight(tileIndex),RGB(74,74,74));
    c.box(1,1,miniWidth(tileIndex)-2,miniHeight(tileIndex)-2,paper);
    if(briefMode(tileIndex)) return compactPreview(c,d,tileIndex,target);
    c.text(14,7,187,28,metricName(tileIndex),15,white,true);
    target.button(c,324,7,31,26,Edit+tileIndex,L"⚙",false,16);
    section(c,41,d.blocks[0]);
    section(c,141,d.blocks[1]);
    target.actions(c,12,243,117,d.buttons);
}
void paintPanel(const Canvas& c) {
    mainUI.regions.clear();
    c.box(0,0,width,height,RGB(70,70,70));
    c.box(1,1,width-2,height-2,paper);
    for(int i=0;i<5;i++){
        int h=std::array{8,14,24,16,9}[i];
        c.box(19+5*i,26-h/2,3,h,white,1);
    }
    c.text(54,5,170,41,L"WSL Pulse",19,white,true);
    c.text(207,6,132,40,state(),14,muted,true,DT_RIGHT);
    mainUI.button(c,355,10,32,31,Settings,L"⚙",page==Settings || page==MonitorPage || page==WidgetPage,18);
    mainUI.button(c,396,10,32,31,Close,L"×",false,20);
    c.box(16,87,412,1,faint);
    for(int i=0;i<4;i++) {
        int id=std::array{Open,Machines,Resources,Startup}[i],x=16+i*104;
        bool active=page==id || (page==Controls && id==Startup);
        mainUI.regions.push_back({{c.p(x),c.p(50),c.p(x+100),c.p(86)},id});
        c.text(x,49,100,35,label(id),14,active||mainUI.hot==id?white:muted,active,DT_CENTER);
        if(active) c.box(x+15,85,70,2,mint,1);
    }
    if(page==Startup) return startupPage(c);
    if(page==Settings) return settingsHome(c);
    if(page==MonitorPage) return monitorSettings(c);
    if(page==Machines) return unitList(c);
    if(page==Resources) return resources(c);
    if(page==WidgetPage) return preferences(c);
    if(page==Controls) return services(c);
    for (int i=0;i<2;++i) {
        int x=16+i*212;
        c.box(x,100,200,112,card,10);
        c.text(x+14,108,84,20,i?tr(L"MEMORY",L"ПАМЯТЬ"):L"CPU",12,muted,true);
        c.text(x+100,105,86,30,percent(i?sample.memory:sample.cpu),21,white,true,DT_RIGHT);
        c.graph(x+14,138,171,37,!i,i?teal:blue);
        auto sub=i?(sample.total?gb(sample.available)+tr(L" free",L" свободно"):L"—"):
            tr(L"Last 2 minutes",L"Последние 2 минуты");
        c.text(x+14,180,177,25,sub,13,muted);
    }
    c.box(16,220,412,35,card,9);
    c.text(30,221,75,32,tr(L"Network",L"Сеть"),14,white,true);
    c.text(112,221,144,32,L"↓  "+(sample.network?speed(sample.network->down):L"—"),15,teal,true);
    c.text(267,221,150,32,L"↑  "+(sample.network?speed(sample.network->up):L"—"),15,blue,true);
    c.box(16,261,412,150,card,10);
    c.text(30,265,215,30,tr(L"Distributions",L"Дистрибутивы"),15,white,true);
    c.text(246,265,167,30,L"Vmmem  "+vmText(),14,muted,true,DT_RIGHT);
    if (!checked || !inventory.known || inventory.entries.empty()) {
        auto msg=!checked?tr(L"Checking WSL…",L"Проверяю WSL…"):
            !inventory.known?tr(L"WSL status unavailable",L"Статус WSL недоступен"):
            tr(L"No distributions",L"Нет дистрибутивов");
        c.text(30,304,365,45,msg,15,muted);
    }
    for (int i=0;i<rows && i+scroll<int(inventory.entries.size());++i) {
        auto& d=inventory.entries[i+scroll]; int y=296+i*27;
        mainUI.regions.push_back({{c.p(25),c.p(y),c.p(415),c.p(y+26)},Distro+i});
        if(mainUI.hot==Distro+i) c.box(25,y,390,26,faint,4);
        c.box(31,y+10,7,7,d.running?mint:RGB(115,115,115),4);
        c.text(48,y,251,26,d.name,14,white);
        c.text(300,y,110,26,d.running?tr(L"Running",L"Работает"):tr(L"Stopped",L"Остановлен"),
               13,d.running?mint:muted,true,DT_RIGHT);
    }
    int total=int(inventory.entries.size());
    if (total>rows) c.box(419,298+80*scroll/(total-rows),3,22,blue,1);
    auto a=sample.advice;
    auto msg=tr(L"Load is within range",L"Нагрузка в пределах нормы");
    if (a==Advice::Unknown) msg=tr(L"Waiting for measurements",L"Ожидание данных");
    if (a==Advice::Cpu) msg=tr(L"High CPU   ·   Check active tasks",L"Высокая нагрузка на CPU. Проверьте задачи");
    if (a==Advice::Memory) msg=inventory.count() && sample.vm.value_or(0)>1073741824
        ?tr(L"Low memory   ·   Review idle WSL services",L"Мало ОЗУ. Проверьте фоновые службы WSL")
        :tr(L"Low memory   ·   Check large apps",L"Мало ОЗУ. Проверьте расход у приложений");
    if (a==Advice::Both) msg=tr(L"CPU and memory high   ·   Review tasks",L"CPU и ОЗУ перегружены. Проверьте задачи");
    if(display.advice) c.text(20,417,408,32,msg,14,a==Advice::Normal?muted:a==Advice::Unknown?muted:orange,true);
    if(display.actions) mainUI.actions(c,16,456,140,prefs.buttons);
    else if(hasController()) mainUI.button(c,16,456,412,36,Controls,tr(L"Service profile",L"Профиль служб"));
    else c.text(20,453,408,32,tr(L"Select a distribution to inspect services",L"Выберите дистрибутив для просмотра служб"),13,muted);
    c.text(19,500,405,27,tr(L"VM memory is already included in Windows RAM",
        L"Память ВМ уже входит в расход ОЗУ Windows"),12,muted);
}

void paint(HWND hwnd) {
    PAINTSTRUCT ps{};
    HDC target=BeginPaint(hwnd,&ps);
    RECT client{};GetClientRect(hwnd,&client);
    HDC mem=CreateCompatibleDC(target);
    auto bmp=CreateCompatibleBitmap(target,client.right,client.bottom);
    auto old=SelectObject(mem,bmp);
    Canvas c{mem,dpi};
    if(hwnd==mini) paintMini(c); else paintPanel(c);
    BitBlt(target,0,0,client.right,client.bottom,mem,0,0,SRCCOPY);
    SelectObject(mem,old);DeleteObject(bmp);DeleteDC(mem);
    EndPaint(hwnd,&ps);
}

bool fullScreen(HWND bar) {
    auto front=GetForegroundWindow();
    if (!front || front==bar || front==panel || front==GetShellWindow()) return false;
    wchar_t kind[128]{};
    GetClassNameW(front,kind,128);
    if(!wcscmp(kind,L"WorkerW") || !wcscmp(kind,L"Progman") || IsIconic(front)) return false;
    MONITORINFO m{}; m.cbSize=sizeof(m);
    RECT frame{};
    if (!GetMonitorInfoW(MonitorFromWindow(bar,MONITOR_DEFAULTTOPRIMARY),&m) ||
        !GetWindowRect(front,&frame)) return false;
    auto r=m.rcMonitor;
    return frame.left<=r.left && frame.top<=r.top && frame.right>=r.right && frame.bottom>=r.bottom;
}

bool stripHot=false;
DWORD shown=3;
int bandWidth=168;
struct Segment { int id,x; bool left,right; int lane=0; };
std::vector<Segment> band;
void arrangeMetrics(int room,std::vector<Segment>& segments,int& widthUsed,DWORD& visibleMask) {
    segments.clear();visibleMask=0;widthUsed=0;
    for(auto i:prefs.layout()) {
        if(i<0) break;
        if(i==6) continue;
        bool join=!segments.empty() && prefs.together(segments.back().id,i);
        bool paired=join && i>=4 && segments.back().id>=4;
        if(paired) {
            segments.back().lane=1;
            segments.push_back({i,segments.back().x,segments.back().left,true,2});
        } else {
            int x=widthUsed+(join||segments.empty()?0:4);
            if(x+lengths[i]>room) break;
            if(join) {
                if(segments.back().lane==2) segments[segments.size()-2].right=false;
                segments.back().right=false;
            }
            segments.push_back({i,x,!join,true});
            widthUsed=x+lengths[i];
        }
        visibleMask|=1u<<i;
    }
}
void chooseMetrics(int room) {
    arrangeMetrics(room,band,bandWidth,shown);
    limited=shown!=(prefs.mask&63);
}
int metricAt(int pixel,int y=0) {
    for(auto s:band) {
        if(s.lane && s.lane!=(y<MulDiv(13,dpi,96)?1:2)) continue;
        if(pixel>=MulDiv(s.x,dpi,96) && pixel<MulDiv(s.x+lengths[s.id],dpi,96)) return s.id;
    }
    return -1;
}
wstring compactSpeed(Number bytes) {
    double v=double(bytes);
    int unit=0;
    while(v>=1024 && unit<3) {v/=1024;++unit;}
    auto suffix=std::array{L"B",L"K",L"M",L"G"}[unit];
    return (unit && v<10?std::format(L"{:.1f}",v):std::format(L"{:.0f}",v))+suffix+L"/s";
}
void paintStrip(Capsules& art,const std::vector<Segment>& segments,int highlight) {
    using Gdiplus::Color;
    auto status=!inventory.known?Color(255,176,50):
        inventory.count()?Color(41,219,177):Color(151,168,190);
    std::array dots{status,Color(98,181,255),Color(45,205,238),Color(156,130,247),
        Color(62,202,166),Color(244,178,91),Color(156,130,247)};
    std::array names{L"WSL",L"VM",L"CPU",L"RAM",L"↓",L"↑",tr(L"Free",L"Своб.")};
    for(auto s:segments) {
        int i=s.id;
        bool net=i==4 || i==5;
        auto val=net && sample.network?compactSpeed(i==4?sample.network->down:sample.network->up):metricValue(i);
        art.hover=i==highlight;
        art.pill(float(s.x),float(lengths[i]),dots[i],names[i],val,
            (i==2 && sample.cpu>=90)||(i==3 && sample.memory>=88),s.left,s.right,net,s.lane);
    }
}
void drawStrip() {
    if (!widget || band.empty()) return;
    Capsules art(dpi,bandWidth,false);
    paintStrip(art,band,stripHot?current:-1);
    art.display(strip);
}
void dismiss() {
    KillTimer(strip,4);KillTimer(strip,5);
    if(mini && IsWindowVisible(mini)) ShowWindow(mini,SW_HIDE);
    miniUI.hot=-1;
}
bool inside(HWND window,POINT p) {
    RECT r{};
    return IsWindowVisible(window) && GetWindowRect(window,&r) && PtInRect(&r,p);
}
void preview() {
    KillTimer(strip,4);
    RECT r{};
    if(!prefs.preview || !prefs.details[current].enabled || !stripHot || !IsWindowVisible(strip) || !GetWindowRect(strip,&r)) return;
    MONITORINFO m{};m.cbSize=sizeof(m);
    if(!GetMonitorInfoW(MonitorFromWindow(strip,MONITOR_DEFAULTTOPRIMARY),&m)) return;
    int w=MulDiv(miniWidth(),dpi,96),h=MulDiv(miniHeight(),dpi,96);
    auto area=m.rcWork;
    if(area.right-area.left<w || area.bottom-area.top<h+6) return;
    LONG center=(r.left+r.right)/2;
    for(auto s:band) if(s.id==current) center=r.left+MulDiv(s.x+lengths[current]/2,dpi,96);
    auto x=std::clamp(center-w/2,area.left,area.right-w);
    int y=r.top>=(area.top+area.bottom)/2?area.bottom-h-5:area.top+5;
    SetWindowPos(mini,HWND_TOPMOST,x,y,w,h,SWP_SHOWWINDOW|SWP_NOACTIVATE);
    prime();
    InvalidateRect(mini,nullptr,FALSE);
}
// Read geometry only. The optional strip never resizes or subclasses Explorer.
void locateStrip() {
    auto hide=[] {dismiss();stripHot=false;if (IsWindowVisible(strip)) ShowWindow(strip,SW_HIDE);};
    if (!widget) {limited=false;return hide();}
    HWND bar=FindWindowW(L"Shell_TrayWnd",nullptr);
    if (!bar || !IsWindowVisible(bar) || (display.fullscreen && fullScreen(bar))) return hide();
    RECT bounds{}, edge{};
    if(!GetWindowRect(bar,&bounds)) return hide();
    HWND anchor=FindWindowExW(bar,nullptr,L"ArgusTaskbarMonitor",nullptr);
    auto valid=[&] {
        return anchor && IsWindowVisible(anchor) && GetWindowRect(anchor,&edge) &&
            edge.left>(bounds.left+bounds.right)/2 && edge.right>edge.left && edge.left<bounds.right;
    };
    if(!valid()) anchor=FindWindowExW(bar,nullptr,L"TrayNotifyWnd",nullptr);
    if(!valid()) return hide();
    int gap=MulDiv(4,dpi,96);
    int room=edge.left-gap-(bounds.left+bounds.right)/2;
    auto old=shown;
    chooseMetrics(MulDiv(room,96,dpi));
    if(!shown) return hide();
    int w=MulDiv(bandWidth,dpi,96),h=MulDiv(Capsules::height,dpi,96);
    int x=edge.left-w-MulDiv(4,dpi,96),y=(bounds.top+bounds.bottom-h)/2;
    if (bounds.bottom-bounds.top<h || bounds.right-bounds.left<480 ||
        x<bounds.left+(bounds.right-bounds.left)/2 || y<bounds.top) return hide();
    RECT r{};
    auto covering=WindowFromPoint(POINT{x+MulDiv(16,dpi,96),y+h/2});
    bool behind=covering==bar || (covering && IsChild(bar,covering));
    if (behind || old!=shown || !IsWindowVisible(strip) || !GetWindowRect(strip,&r) || r.left!=x || r.top!=y ||
        r.right-r.left!=w || r.bottom-r.top!=h) {
        drawStrip();
        SetWindowPos(strip,HWND_TOPMOST,x,y,w,h,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    }
}

HICON makeIcon() {
    HDC screen=GetDC(nullptr),dc=CreateCompatibleDC(screen);
    auto bitmap=CreateCompatibleBitmap(screen,32,32);
    auto old=SelectObject(dc,bitmap);
    Canvas c{dc,96};c.box(0,0,32,32,navy);
    for (int i=0;i<5;i++) {
        int h=std::array{6,14,24,16,8}[i];
        c.box(4+i*5,16-h/2,3,h,mint);
    }
    SelectObject(dc,old);
    BYTE mask[128]{};
    ICONINFO info{TRUE,0,0,CreateBitmap(32,32,1,1,mask),bitmap};
    auto icon=CreateIconIndirect(&info);
    DeleteObject(info.hbmMask);DeleteObject(bitmap);DeleteDC(dc);ReleaseDC(nullptr,screen);
    return icon;
}

void tooltip(DWORD op) {
    auto title=L"WSL Pulse  ·  "+state()+L"  ·  "+vmText()+L"\nCPU "+percent(sample.cpu)+
               L"   RAM "+percent(sample.memory);
    wcsncpy_s(tray.szTip,title.c_str(),_TRUNCATE);
    Shell_NotifyIconW(op,&tray);
}
void refreshInventory() {
    if (!scanning.valid()) {
        scanning=std::async(std::launch::async,inspect);
        nextScan=GetTickCount64()+scanTimes[display.scan]*1000;
    }
}
void tick() {
    bool details=wantsProcesses()||desk::needsRanking();
    if(!details && !(paused && page==Resources && IsWindowVisible(panel))) {
        processes={};paused=false;
    }
    sample=monitor.read(details?&processes:nullptr);
    desk::historyTick();
    history.push_back(sample);
    if (history.size()>60) history.pop_front();
    if (GetTickCount64()>=nextScan) refreshInventory();
    tooltip(NIM_MODIFY);
    if (IsWindowVisible(mini)) InvalidateRect(mini,nullptr,FALSE);
    if (IsWindowVisible(panel)) InvalidateRect(panel,nullptr,FALSE);
    drawStrip();
}
namespace desk {bool show(int target=-1);void poll();void shutdown();void wake();bool working();}
void present() {
    dismiss();
    if(!desk::show())MessageBoxW(nullptr,L"Microsoft Edge WebView2 Runtime is required.",L"WSL Pulse",MB_ICONERROR);
}
void launch(const wstring& path) {
    if (path.empty() || INT_PTR(ShellExecuteW(panel,L"open",path.c_str(),nullptr,nullptr,SW_SHOW))<=32)
        MessageBoxW(panel,tr(L"Could not open the application.",L"Не удалось открыть приложение."),
                    L"WSL Pulse",MB_OK|MB_ICONWARNING);
}
void startOperation(int id) {
    if((discovery.valid() || unitBusy() || sampling.valid()) && id!=Status) {
        info(tr(L"Wait for the service scan to finish.",L"Дождитесь окончания проверки служб."));
        return;
    }
    auto machine=stored(L"ManagedDistribution");
    auto it=runtimes.find(machine);
    if(it!=runtimes.end() && it->second.config.link.empty() && !machine.empty()) {
        auto& rt=it->second;
        if(operation.valid() || rt.pending.valid() || id<StartProfile || id>Status) return;
        auto policy=rt.config;
        if(id==Status) {
            operation=std::async(std::launch::async,profileReport,policy,russian);return;
        }
        if(!schedulesKnown || conflicts(machine)) {
            info(tr(L"Check the original task before continuing.",L"Проверьте состояние исходной задачи."));return;
        }
        if(id==SaveMemory) {
            if(!isUp(machine) || economy(policy)) {startOperation(Status);return;}
            if(!confirm(tr(L"Stop optional units until Normal mode or reboot? System units use Linux root.",
                L"Остановить дополнительные службы до обычного режима или перезагрузки? Системные службы используют root в Linux."))) return;
            operation=std::async(std::launch::async,[policy,ru=russian]()->Output {
                if(!stopGroup(policy,true)) return std::vector<wstring>{ru?L"!Не удалось применить экономию. Проверьте службы.":L"!Eco mode failed. Check the units."};
                storeText(L"Economy/"+policy.name,bootStamp());
                return profileReport(policy,ru);
            });
        } else {
            if(!confirm(machine+wstring(id==StartProfile?tr(L"\nStart all selected units? System units use Linux root.",
                 L"\nЗапустить все выбранные службы и таймеры? Системные службы используют root в Linux."):
                 tr(L"\nThis stops all distribution sessions. Save your work. Continue?",
                    L"\nЭто завершит все сеансы дистрибутива. Сохраните работу. Продолжить?")))) return;
            if(id!=StopProfile) storeText(L"Economy/"+machine,L"");
            if(id==StartProfile) {
                if(rt.lease && rt.lease->alive()) rt.lease.reset();
                if(!desk::emergency::stopping.empty())return;
                desk::emergency::scheduleBoot(machine,false);rt.resume();
            } else {
                rt.suspend(true,id==RestartProfile);
                if(id==StopProfile&&setting(L"ManualStop",1)){rt.holdFor(-1);desk::emergency::scheduleBoot(machine,true);}
            }
            report={runtimeText(rt.state)};
        }
        recordEvent(machine,label(id));InvalidateRect(panel,nullptr,FALSE);return;
    }
    if(!machine.empty() && Policy::read(machine).link.empty()) {
        if(id==Status && !operation.valid()) operation=std::async(std::launch::async,profileReport,Policy::read(machine),russian);
        return;
    }
    if(!profile || operation.valid() || busyRuntime() || id<StartProfile || id>Status) return;
    if(id!=Status) {
        auto warn=id==StartProfile?tr(L"Start the configured services?",L"Запустить настроенные службы?"):
            id==SaveMemory?tr(L"Stop optional services? Save your work first.",L"Остановить дополнительные службы? Сохраните работу."):
            tr(L"This will interrupt the configured WSL sessions. Save your work first. Continue?",
               L"Активные сеансы выбранного профиля WSL прервутся. Сохраните работу. Продолжить?");
        if(!confirm(warn))return;
    }
    auto arg=std::array{L"on",L"eco",L"restart",L"off",L"status"}[id-StartProfile];
    operation=std::async(std::launch::async,[arg]{
        return capture(adapter,L"\""+adapter+L"\" "+arg,false);
    });
    InvalidateRect(panel,nullptr,FALSE);
}
void command(int id);
void applyMode() {
    auto r=activeRuntime();if(!r) return;
    setup.transfer=false;
    auto& p=setup.draft;p=r->config;
    setup.scan={};setup.first=0;previewLease.reset();
    if(setup.mode==3 || !p.link.empty()) return;
    p.login=setup.mode!=0;p.keep=p.recover=setup.mode==2;
    if(p.login) setup.link=true;
}
wstring describe(const Policy& p) {
    wstring text=p.name+L"\n";
    if(!p.link.empty()) return text+tr(L"External task: ",L"Внешняя задача: ")+p.link;
    if(p.login) text+=tr(L"Start at sign-in\n",L"Запуск при входе\n");
    if(p.keep) text+=tr(L"Keep running while Pulse is open\n",L"Поддерживать при открытом Pulse\n");
    if(p.recover) text+=tr(L"Restore stopped WSL and selected services\n",L"Восстанавливать WSL и выбранные службы\n");
    if(!p.active()) text+=tr(L"Manual start only\n",L"Только ручной запуск\n");
    for(auto& step:p.services) text+=(step.optional?L"\n◇ ":L"\n+ ")+step.unit.id();
    if(std::any_of(p.services.begin(),p.services.end(),[](auto& s){return !s.unit.user;}))
        text+=tr(L"\n\nSystem units run as Linux root, including recovery.",L"\n\nУправление системными юнитами, включая восстановление, выполняется от root в Linux.");
    return text;
}
bool configCheck(const Policy& p,bool link,bool dialog) {
    wstring problem;
    if(!loginLink || loginLink->state==LinkState::Conflict)
        problem=tr(L"Another application owns the startup shortcut.",L"Ярлык автозапуска занят другим приложением.");
    else if(p.name.empty() && setup.step!=0 && setup.mode!=0)
        problem=tr(L"Select a distribution first.",L"Сначала выберите дистрибутив.");
    else if(!p.name.empty() && !p.valid()) problem=tr(L"Invalid policy.",L"Ошибка параметров.");
    else if(p.login && !link) problem=tr(L"Enable Pulse at sign-in.",L"Включите запуск Pulse при входе.");
    else if((p.active() || !p.link.empty()) && (!schedulesKnown || searching.valid()))
        problem=tr(L"Wait for Task Scheduler or reopen Startup.",L"Дождитесь поиска задач или откройте раздел заново.");
    else if((p.active() || (p.name==stored(L"ManagedDistribution") && p.link.empty())) && conflicts(p.name) &&
            !(setup.transfer && p.name==stored(L"ManagedDistribution") && !hasBoot(p.name)))
        problem=tr(L"An existing task already targets this distribution. Link it instead.",L"Для этой ОС уже есть задача. Подключите её.");
    else if(!p.link.empty() && std::none_of(schedules.begin(),schedules.end(),[&](auto& t){
        return t.enabled && (t.path==p.link || t.path==L"\\"+p.link);}))
        problem=tr(L"Linked task is missing or disabled.",L"Связанная задача отсутствует или отключена.");
    else if(!p.name.empty() && std::none_of(inventory.entries.begin(),inventory.entries.end(),[&](auto& d){return d.name==p.name;}))
        problem=tr(L"Distribution is unavailable.",L"Дистрибутив недоступен.");
    else if(!p.link.empty() && hasBoot(p.name)) problem=tr(L"Remove the Pulse boot task first.",L"Сначала удалите загрузочную задачу Pulse.");
    if(!problem.empty()) {info(problem);return false;}
    if(dialog) {
        auto summary=describe(p)+tr(L"\n\nConfiguration checked without starting WSL.\n",L"\n\nНастройки проверены без запуска WSL.\n");
        summary+=tr(L"Matching tasks: ",L"Найденные задачи: ")+to_wstring(schedules.size());
        for(auto& task:schedules) summary+=L"\n"+task.path;
        if(!p.services.empty()) summary+=tr(L"\nService health is checked at runtime.",L"\nСостояние служб проверяется при запуске.");
        info(summary);
    }
    return true;
}
void setupAction(int id) {
    auto r=activeRuntime();
    auto& p=setup.draft;
    if(id==ServiceBoot && reading.ok && reading.id==chosen.id() && reading.machine==watch.machine &&
        !busyRuntime() && !unitBusy() && !operation.valid() && addressable(chosen)) {
        bool enable=reading.startup==L"disabled";
        if(!enable && reading.startup!=L"enabled") return;
        auto prompt=watch.machine+L"\n"+chosen.id()+L"\n\n"+(enable?
            tr(L"Enable this unit at Linux startup?",L"Включить автозапуск службы Linux?"):
            tr(L"Disable this unit at Linux startup?",L"Отключить автозапуск службы Linux?"));
        if(!chosen.user) prompt+=tr(L"\nUses Linux root.",L"\nДействие от root в Linux.");
        if(!confirm(prompt)) return;
        submittedMachine=watch.machine;
        executing=std::async(std::launch::async,[name=watch.machine,u=chosen,enable]()->Outcome {
            auto cmd=prefix(name,!u.user)+L"systemctl "+(u.user?L"--user ":L"--system ")+
                L"--no-ask-password "+(enable?L"enable":L"disable")+L" -- "+u.name;
            if(!runningNow(name) || !capture(systemFile(L"wsl.exe"),cmd,true,true,30000)) return {0,u.id()};
            return {1,{}};
        });
        return;
    }
    if(id==Wizard || id==Configure) {beginSetup(id==Wizard?1:2);return;}
    if(id==History) {beginSetup(5);setup.history=lines(stored(L"StartupHistory"));return;}
    if(id==LogPrev || id==UnitPrev) setup.first=std::max(0,setup.first-(id==LogPrev?10:5));
    if(id==LogNext && setup.first+10<int(setup.history.size())) setup.first+=10;
    if(id==UnitNext && setup.first+5<int(setup.scan.units.size())) setup.first+=5;
    if(id==SkipSetup) {remember(L"WelcomeSeen",1);beginSetup(0);return;}
    if(id==BackSetup) {
        if(setup.step==5) beginSetup(0);
        else if(setup.transfer && setup.step==3) beginSetup(2);
        else if(setup.step==4 && (!p.link.empty() || setup.mode==0)) setup.step=2;
        else --setup.step;
        return;
    }
    if(id>=PickMode+100 && id<PickMode+104) {
        setup.mode=id-PickMode-100;
        setup.link=loginLink && loginLink->state==LinkState::Owned;applyMode();return;
    }
    if(id==StageTray) setup.tray=!setup.tray;
    if(id==StageWidget) setup.band=!setup.band;
    if(id==StageLink) {
        if(setup.step) setup.link=!setup.link;
        else {
            loginLink.emplace();
            if(loginLink->state==LinkState::Owned &&
               !confirm(tr(L"Turn off Pulse at sign-in for this account? Boot tasks stay enabled.",
                    L"Отключить запуск Pulse при входе? Загрузочные задачи сохранятся."))) return;
            if(!loginLink->toggle()) info(tr(L"Check the Startup shortcut.",L"Проверьте ярлык автозапуска."));
        }
        return;
    }
    if(id==AccountInfo && !microsoft.valid()) {
        if(confirm(tr(L"Set up automatic Windows sign-in?\n\nPulse will download and verify Microsoft Sysinternals Autologon. Check the account, enter your Windows password (not a PIN) in Microsoft's window and choose Enable. Choose Disable to undo.\n\nAnyone at this PC can access your session. Administrators can recover the stored password. Pulse never receives it.",
            L"Настроить автоматический вход в Windows?\n\nPulse загрузит и проверит Microsoft Sysinternals Autologon. Проверьте учётную запись, введите пароль Windows (не ПИН) в окне Microsoft и нажмите Enable. Для отмены нажмите Disable.\n\nЛюбой человек за ПК получит доступ к сеансу. Администраторы могут извлечь сохранённый пароль. Pulse его не получает.")))
            microsoft=std::async(std::launch::async,autologon,panel,false);
        return;
    }
    if(id==TestConfig) {configCheck(setup.step?p:r?r->config:Policy{},setup.step?setup.link:loginLink && loginLink->state==LinkState::Owned,true);return;}
    if(id==PickMachine) {
        std::vector<wstring> names;
        for(auto& d:inventory.entries) if(eligible(d.name)) names.push_back(d.name);
        if(names.empty()) {info(tr(L"No available distributions. Check WSL.",L"Нет доступных дистрибутивов. Проверьте WSL."));return;}
        int i=chooseMenu(names,-1);
        if(i>=0) {selected=names[i];applyMode();}
        return;
    }
    if(id==NextSetup) {
        if(setup.step==3 && probing.valid()) {info(tr(L"Wait for discovery to finish.",L"Дождитесь поиска служб."));return;}
        if(setup.step==1) {applyMode();setup.step=2;}
        else if(setup.step==2) {
            if(!r && setup.mode!=0) {info(tr(L"Select a distribution.",L"Выберите дистрибутив."));return;}
            setup.step=(!p.link.empty() || setup.mode==0)?4:3;
            if(setup.scan.units.empty()) for(auto& item:p.services) setup.scan.units.push_back(item.unit);
        } else if(setup.step==3) setup.step=4;
        return;
    }
    if(id==StartOn) {p.login=!p.login;if(p.login) setup.link=true;}
    if(id==KeepOn) {p.keep=!p.keep;if(!p.keep) p.recover=false;}
    if(id==RepairOn) {p.recover=!p.recover;if(p.recover) p.keep=true;}
    if(id==DelayTime) {
        int i=chooseMenu({L"0 s",L"5 s",L"15 s",L"30 s",L"60 s",L"120 s",L"300 s"},-1);
        if(i>=0) p.delay=std::array{0,5,15,30,60,120,300}[i];
    }
    if(id==SaveSetup) {
        if(!configCheck(p,setup.link,false)) return;
        if((r && r->pending.valid()) || probing.valid()) {info(tr(L"Wait for the current operation.",L"Дождитесь завершения операции."));return;}
        if(!confirm(describe(p)+tr(L"\n\nSave these settings? Other distributions keep their policies.",
            L"\n\nСохранить настройки? Профили других дистрибутивов сохранятся."))) return;
        bool change=setup.link!=(loginLink->state==LinkState::Owned);
        if(change && !setup.link && !confirm(tr(L"This also turns off sign-in launch for other distributions. Continue?",
            L"Запуск при входе отключится и для других дистрибутивов. Продолжить?"))) return;
        if(change && !loginLink->toggle()) {info(tr(L"Shortcut update failed.",L"Ошибка записи ярлыка."));return;}
        if(setup.transfer) {
            if(!r || !setup.link || !p.keep || !p.recover || !p.login || p.services.empty() ||
                !p.link.empty() || !p.valid() || p.name!=selected || p.name!=stored(L"ManagedDistribution") ||
                hasBoot(selected) || !isUp(selected) || !servicesReady(p)) {
                if(change) loginLink->toggle();
                info(tr(L"Switch requires a running distribution, active units and Server mode. No tasks changed.",
                    L"Нужны работающий дистрибутив, активные юниты и режим сервера. Задачи не изменены."));return;
            }
            auto check=profileReport(p,russian);
            if(!check || check->size()<p.services.size()+1 ||
                std::any_of(check->begin()+1,check->end(),[](auto& line){return line.empty() || line[0]!=L'+';})) {
                if(change) loginLink->toggle();
                info(tr(L"Some local checks failed. The original task is unchanged.",
                    L"Не все локальные проверки прошли. Прежняя задача сохранена."));return;
            }
            if(!p.save() || !changeBoot(panel,selected,-2)) {
                if(change) loginLink->toggle();
                scanScheduler();info(tr(L"Switch cancelled or failed. Check Task Scheduler. No Pulse recovery enabled.",
                    L"Переход отменён или не выполнен. Проверьте планировщик. Восстановление Pulse не включено."));return;
            }
            storeText(L"Retired/"+selected,stored(L"ManagedTask"));
            remember(L"PreviousLocalProfile",setting(L"LocalProfile",0));
            remember(L"LocalProfile",0);
            scanScheduler();
        }
        if(r && (p.name!=selected || (!setup.transfer && !p.save()))) {
            if(change) loginLink->toggle();
            info(tr(L"Profile save failed.",L"Не удалось сохранить профиль."));return;
        }
        silent=setup.tray;remember(L"SilentLogin",silent);
        if(widget!=setup.band) command(Widget);
        if(r) {
            if(selected==stored(L"ManagedDistribution"))
                storeText(L"Takeover/"+selected,p.link.empty()?stored(L"ManagedTask"):L"");
            bool changed=r->config.encode()!=p.encode();
            if(changed) {
                *r=Runtime{};r->config=p;r->arm(false,GetTickCount64());
            }
            recordEvent(selected,tr(L"Profile saved",L"Профиль сохранён"));
        }
        remember(L"WelcomeSeen",1);beginSetup(0);return;
    }
    if(!r) return;
    if(id==ConvertProfile && selected==stored(L"ManagedDistribution") && !r->config.link.empty()) {
        auto saved=parsePlan(stored(L"Import/"+selected),true);
        if(saved.empty()) {info(tr(L"No compatible local service list.",L"Нет совместимого списка служб."));return;}
        Policy draft;draft.name=selected;draft.login=draft.keep=draft.recover=true;draft.services=saved;
        if(!confirm(describe(draft)+tr(L"\n\nReview the imported units? Apply will request administrator consent, test a Pulse boot task and disable the idle original task. Keep it for rollback.",
            L"\n\nПроверить профиль? При применении Pulse запросит права администратора, проверит загрузочную задачу и отключит прежнюю, если она не запущена. Сохраните её для отката."))) return;
        p=draft;setup.mode=3;setup.link=true;setup.transfer=true;setup.step=3;
        setup.first=0;setup.scan.units.clear();
        for(auto& item:p.services) setup.scan.units.push_back(item.unit);
        return;
    }
    if(id==ImportTask) {
        if(!setup.step) {beginSetup(2);return;}
        if(selected==stored(L"ManagedDistribution")) {
            if(p.link.empty()) {
                p.link=stored(L"ManagedTask");p.login=p.keep=p.recover=false;
                info(tr(L"Re-enable the original task and refresh Startup before applying the link.",L"Перед возвратом включите прежнюю задачу и обновите раздел запуска."));
            } else command(StartupMenu);
            return;
        }
        std::vector<wstring> choicesList{tr(L"Unlink • manual start",L"Отвязать • ручной запуск")};
        for(auto& t:schedules) if(!t.ours && t.enabled && (t.target.empty() || t.target==selected)) choicesList.push_back(t.path);
        int i=chooseMenu(choicesList,-1);
        if(i>=0) {
            p.link=i?choicesList[i]:L"";p.login=p.keep=p.recover=false;
            if(i) setup.mode=3;
        }
    }
    if(id==Schedule) {
        if(selected==stored(L"ManagedDistribution") && r->config.link.empty() &&
           !stored(L"Retired/"+selected).empty() && hasBoot(selected)) {
            int pick=chooseMenu({tr(L"Boot settings",L"Настройки загрузки"),tr(L"Restore previous task…",L"Вернуть прежнюю задачу…")},-1);
            if(pick<0) return;
            if(pick==1) {
                if(r->pending.valid() || operation.valid()) {info(tr(L"Wait for the current operation.",L"Дождитесь завершения операции."));return;}
                if(!changeBoot(panel,selected,-3)) {info(tr(L"Rollback not completed. Check Task Scheduler.",L"Откат не выполнен. Проверьте планировщик."));return;}
                storeText(L"Takeover/"+selected,L"");storeText(L"Retired/"+selected,L"");
                if(GetFileAttributesW(adapter.c_str())!=INVALID_FILE_ATTRIBUTES && setting(L"PreviousLocalProfile",0)==1)
                    remember(L"LocalProfile",1);
                *r=Runtime{};r->config=Policy::read(selected);
                scanScheduler();recordEvent(selected,tr(L"External task restored",L"Прежняя задача восстановлена"));return;
            }
        }
        if(!r->config.link.empty() && !hasBoot(selected)) {command(StartupMenu);return;}
        if(searching.valid() || !schedulesKnown || !bootName(selected) || (!hasBoot(selected) && conflicts(selected))) {
            info(tr(L"Check for task conflicts, scheduler access and distribution name.",L"Проверьте доступ к планировщику, имя ОС и конфликты."));return;
        }
        std::vector<wstring> options{tr(L"At boot",L"При загрузке"),L"+ 15 s",L"+ 30 s",L"+ 60 s",L"+ 120 s"};
        if(hasBoot(selected)) options.push_back(tr(L"Remove boot task",L"Удалить задачу"));
        int i=chooseMenu(options,-1);if(i<0) return;
        int delay=std::array{0,15,30,60,120,-1}[i];
        if(delay>=0 && (conflicts(selected) || !r->config.link.empty())) {
            info(tr(L"Conflicting task. Only removal is available.",L"Есть конфликт задач. Доступно только удаление."));return;
        }
        if(!confirm(selected+wstring(delay<0?tr(L"\nRemove only the Pulse boot task? A running session may continue.",L"\nУдалить задачу Pulse? Активный сеанс может продолжить работу."):
            tr(L"\nCreate or update a Windows boot task? It runs WSL as this account before sign-in and keeps it open. It persists after uninstall. Remove it here before uninstalling. Administrator approval required.",
               L"\nСоздать или обновить задачу Windows? Она запустит WSL от этой учётной записи до входа и продолжит работу после удаления Pulse. Перед удалением отключите задачу здесь. Требуются права администратора.")))) return;
        bool ok=changeBoot(panel,selected,delay);
        recordEvent(selected,ok?tr(L"Boot settings changed",L"Задача изменена"):tr(L"Boot change failed",L"Ошибка настройки загрузки"));
        if(!ok) info(tr(L"Windows did not apply the task. Check administrator consent and account policy.",L"Windows не применила задачу. Проверьте права и политику учётной записи."));
        scanScheduler();return;
    }
    if(id==RuntimeNow || id==RuntimePause) {
        if(r->pending.valid() || operation.valid() || unitBusy() || probing.valid()) {info(tr(L"Operation in progress.",L"Операция выполняется."));return;}
        if(!r->config.link.empty()) return;
        if(id==RuntimeNow) {
            if(r->lease && r->lease->alive()) {info(tr(L"Already running.",L"Уже работает."));return;}
            if(!configCheck(r->config,true,false) || !confirm(describe(r->config)+tr(L"\n\nStart now?",L"\n\nЗапустить сейчас?"))) return;
            if(!desk::emergency::stopping.empty())return;
            desk::emergency::scheduleBoot(selected,false);r->resume();recordEvent(selected,tr(L"Start requested",L"Запрос запуска"));
        } else {
            int i=chooseMenu({tr(L"Pause recovery until reboot",L"Приостановить восстановление до перезагрузки"),
                tr(L"Stop distribution…",L"Остановить дистрибутив…")},-1);
            if(i<0 || (i && !confirm(selected+wstring(tr(L"\nAll work in this distribution will stop. Save files first. Continue?",
                L"\nВсе процессы в этой ОС завершатся. Сохраните файлы. Продолжить?"))))) return;
            r->suspend(i!=0);
            if(i&&setting(L"ManualStop",1)){r->holdFor(-1);desk::emergency::scheduleBoot(selected,true);}
            recordEvent(selected,runtimeText(r->state));
        }
    }
    if(id==UnitScan && !probing.valid()) {
        if(!isUp(selected)) {
            if(!confirm(selected+wstring(tr(L"\nStart temporarily to scan user services? Linux boot services may start.",
                L"\nЗапустить для поиска служб? При этом могут запуститься службы Linux.")))) return;
            previewLease=std::make_shared<Lease>();
        }
        probing=std::async(std::launch::async,[name=selected,hold=previewLease]{
            if(hold && !hold->alive()) hold->hold(name);
            auto result=discover(name);
            std::erase_if(result.units,[](auto& u){return !addressable(u);});
            return result;
        });
    }
    if(id==ScenarioCopy) {
        int i=chooseMenu({tr(L"Clear selection",L"Очистить"),L"1",L"2",L"3"},-1);
        if(!i) p.services.clear();
        if(i>0) {
            auto planSteps=parsePlan(stored(planKey(selected,i-1)));
            if(safeForLogin(planSteps)) p.services=planSteps;
            else info(tr(L"Choose a scenario with only user service starts.",L"Выберите сценарий только с запуском служб пользователя."));
        }
    }
    if(id>=UnitCheck && id<UnitCheck+5 && setup.first+id-UnitCheck<int(setup.scan.units.size())) {
        auto u=setup.scan.units[setup.first+id-UnitCheck];
        auto item=std::find_if(p.services.begin(),p.services.end(),[&](auto& step){return step.unit.id()==u.id();});
        int i=chooseMenu({tr(L"Off",L"Выкл."),tr(L"Required",L"Основной"),tr(L"Optional • stop in Eco",L"Дополнительный • остановка при экономии")},
            item==p.services.end()?0:item->optional?2:1);
        if(i<0) return;
        if(!i) {if(item!=p.services.end()) p.services.erase(item);}
        else if(item!=p.services.end()) item->optional=i==2;
        else if(p.services.size()<profileLimit) p.services.push_back({u,Change::Start,i==2});
        else info(tr(L"Select up to 32 units.",L"Можно выбрать до 32 юнитов."));
    }
}

void optionCommand(int id) {
    auto toggle=[](bool& value,const wchar_t* name) {value=!value;remember(name,value);};
    if(id==WidgetPage || id==MonitorPage) {picker=0;editing=-1;page=id;clearDetails();}
    if(id>=Wizard || id==AccountInfo) setupAction(id);
    if(id==StartupMenu) launch(systemFile(L"taskschd.msc"));
    if(id==SigninOptions) launch(L"ms-settings:signinoptions");
    if(id==ExpandIndicator && editing>=0) {
        auto& d=prefs.details[editing];
        d.expanded=!d.expanded;prefs.save();dismiss();
    }
    if(id==ToggleCompact) {toggle(compact,L"Compact");dismiss();}
    if(id==ShowActions) toggle(display.actions,L"DashboardButtons");
    if(id==ShowAdvice) toggle(display.advice,L"Advice");
    if(id==Topmost) {
        toggle(display.top,L"OnTop");
        SetWindowPos(panel,display.top?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    }
    if(id==FullHide) {toggle(display.fullscreen,L"HideFullscreen");locateStrip();}
    if(id==HoverDelay || id==ScanRate) {
        auto& value=id==HoverDelay?display.hover:display.scan;
        std::vector<wstring> entries;
        for(auto v:id==HoverDelay?hoverTimes:scanTimes) entries.push_back(to_wstring(v)+(id==HoverDelay?L" ms":L" s"));
        int i=chooseMenu(entries,int(value));
        if(i>=0) {value=i;remember(id==HoverDelay?L"HoverDelay":L"InventoryInterval",value);nextScan=0;}
    }
    if(id==ToolMenu) {
        int i=chooseMenu({label(Tasks),label(SystemMonitor),label(NetworkSettings)},-1);
        if(i>=0) launch(i==2?L"ms-settings:network-status":systemFile(i?L"resmon.exe":L"Taskmgr.exe"));
    }
    InvalidateRect(panel,nullptr,FALSE);
}
void command(int id) {
    if(id==Open||id==Resources||id==Machines||id==Startup||id==Settings||id==WidgetPage||id==Controls||(id>=StartProfile&&id<=Status)) {
        dismiss();
        bool controls=id==Controls||(id>=StartProfile&&id<=Status);
        if(!desk::show(id==Open?0:id==Resources?1:id==Machines?2:id==Startup||controls?3:4))present();
        else if(controls)desk::requestControl(id==Controls?Status:id);
        return;
    }
    if(id>=General) {optionCommand(id);return;}
    if(!id) return;
    if(id==Support) {launch(L"https://web.tribute.tg/d/WsB");return;}
    if(id>=Inspect && id<Support) {serviceAction(id);return;}
    if(id==Close) {previewLease.reset();clearDetails();ShowWindow(panel,SW_HIDE);return;}
    if(id==Exit && microsoft.valid()) {info(tr(L"Finish Microsoft Autologon first.",L"Сначала завершите Microsoft Autologon."));return;}
    if(id==Exit && !microsoft.valid() && !operation.valid() && !unitBusy() && !busyRuntime() && !desk::working()) {DestroyWindow(panel);return;}
    if(id==SystemMonitor) launch(systemFile(L"resmon.exe"));
    if(id==NetworkSettings) launch(L"ms-settings:network-status");
    if(id==Cancel) {picker=0;InvalidateRect(panel,nullptr,FALSE);return;}
    if(id>=Pick && id<Pick+16 && picker) {
        int i=id-Pick;
        if(picker==SelectMachine) {
            if(i+menuScroll<int(machineMenu.size())) {
                selectMachine(machineMenu[i+menuScroll]);
                storeText(L"Distribution",watch.machine);
                readServices();
            }
        } else if(picker>=ForwardBlock && i<BlockCount && editing>=0) {
            auto& blocks=prefs.details[editing].blocks;
            int sectionIndex=picker-ForwardBlock;
            if(blocks[1-sectionIndex]==i) std::swap(blocks[0],blocks[1]);
            else blocks[sectionIndex]=i;
            prefs.save();
        } else if(picker>=Next && picker<Next+3 && i<int(choices.size()) && allowed(choices[i],hasController(),profile)) {
            (editing>=0?prefs.details[editing].buttons:prefs.buttons)[picker-Next]=choices[i];
            prefs.save();
        }
        picker=0;InvalidateRect(panel,nullptr,FALSE);return;
    }
    if(id==SelectMachine) {
        machineMenu.clear();menuScroll=0;
        for(auto& d:inventory.entries) machineMenu.push_back(d.name);
        picker=SelectMachine;
    }
    if(id==AutoRead && !watch.machine.empty()) {
        watch.live=!watch.live;watch.save();
        if(watch.live) readServices();
    }
    if(id==ReadNow) {refreshInventory();readServices();}
    if(id>=Filter && id<Filter+4) {filter=id-Filter;unitScroll=0;}
    if(id==ClearSearch) {search.clear();unitScroll=0;}
    if(id>=Pin && id<Pin+7 && unitScroll+id-Pin<int(visibleUnits.size())) {
        auto keyId=visibleUnits[unitScroll+id-Pin].id();
        if(!watch.stars.erase(keyId)) watch.stars.insert(keyId);
        watch.save();
    }
    if(id>=Distro && id<Distro+rows && scroll+id-Distro<int(inventory.entries.size())) {
        selectMachine(inventory.entries[scroll+id-Distro].name);
        storeText(L"Distribution",watch.machine);
        id=Machines;
    }
    if((id>=Next && id<Next+3) || id==ForwardBlock || id==ForwardBlock+1) {
        picker=id;InvalidateRect(panel,nullptr,FALSE);return;
    }
    if(id==Grouped) {grouped=!grouped;offset=0;}
    if(id==SortCpu || id==SortRam) {sortCpu=id==SortCpu;offset=0;}
    if(id==Pause) {paused=!paused;if(!paused) processes={};}
    if(id==Tasks) launch(systemFile(L"Taskmgr.exe"));
    if(id==Refresh) refreshInventory();
    if(id>=Edit && id<Edit+7){desk::show(4);return;}
    if(id==Language) {russian=!russian;remember(L"Russian",russian);if(page==Controls) startOperation(Status);}
    if(id==Widget || id==Reset) {
        widget=id==Reset || !widget;
        if(widget) SetTimer(panel,3,200,nullptr); else KillTimer(panel,3);
        remember(L"Widget",widget);
    }
    if(id==Reset) {prefs={};prefs.defaults(hasController());}
    if(editing>=0 && page==WidgetPage) {
        auto& d=prefs.details[editing];
        if(id>=Group && id<Group+4) d.group=id-Group;
        if(id==Enabled) d.enabled=!d.enabled;
        if(id==ResetOne) {
            Preferences factory;factory.defaults(hasController());
            d=factory.details[editing];
        }
    }
    if(id==Preview) prefs.preview=!prefs.preview;
    if(id>=Toggle && id<Toggle+6) prefs.toggle(id-Toggle);
    if(id>=Preview && id<=ResetOne) prefs.save();
    if(id==Widget || id==Language || (id>=Preview && id<=ResetOne)) {
        dismiss();locateStrip();drawStrip();
    }
    mainUI.hot=-1;
    InvalidateRect(panel,nullptr,FALSE);
}
namespace desk {void emergencyMenu(int);}
void menu() {
    dismiss();
    auto m=CreatePopupMenu();
    AppendMenuW(m,MF_STRING,4,tr(L"Open WSL Pulse",L"Открыть WSL Pulse"));
    AppendMenuW(m,MF_STRING,Startup,tr(L"Startup and automation",L"Запуск и автоматизация"));
    AppendMenuW(m,MF_STRING,Settings,label(Settings).c_str());
    auto stops=CreatePopupMenu();
    AppendMenuW(stops,MF_STRING,5232,L"Docker Desktop");
    std::vector<wstring> stopNames;
    unsigned pos=0;
    for(auto& d:inventory.entries){
        if(pos>=100)break;
        stopNames.push_back(d.name);
        if(eligible(d.name)&&d.running)AppendMenuW(stops,MF_STRING,5300+pos,d.name.c_str());
        ++pos;
    }
    AppendMenuW(m,MF_POPUP,reinterpret_cast<UINT_PTR>(stops),tr(L"Force stop",L"Завершить принудительно"));
    desk::modeMenu(m);
    desk::awake::menuItems(m);
    if(hasController()) AppendMenuW(m,MF_STRING,Controls,tr(L"Service profile",L"Профиль служб"));
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    AppendMenuW(m,MF_STRING,Support,tr(L"♥ Support via Tribute",L"♥ Поддержать через Tribute"));
    AppendMenuW(m,operation.valid()||unitBusy()||busyRuntime()?MF_GRAYED:MF_STRING,6,tr(L"Exit monitor",L"Закрыть монитор"));
    POINT p{};GetCursorPos(&p);SetForegroundWindow(panel);
    int picked=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,panel,nullptr);
    desk::awake::root=nullptr;
    DestroyMenu(m);PostMessageW(panel,WM_NULL,0,0);
    if(picked>=5300&&picked<5400){
        auto i=size_t(picked-5300);
        if(i<stopNames.size()&&i<inventory.entries.size()&&stopNames[i]==inventory.entries[i].name)desk::emergencyMenu(picked);
    }
    else if(picked==5232)desk::emergencyMenu(picked);
    else if(picked>=5200&&picked<5220)desk::awake::picked(picked);
    else if(picked>=5000&&picked<5032)desk::chooseMode(picked-5000);else command(picked);
}
#include "desktop.hpp"
LRESULT CALLBACK procedure(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    if (hwnd==strip) {
        switch (msg) {
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_SETCURSOR: SetCursor(LoadCursorW(nullptr,IDC_HAND));return TRUE;
        case WM_MOUSEMOVE: {
            int i=metricAt(short(LOWORD(lp)),short(HIWORD(lp)));
            if(i<0) return 0;
            if(!stripHot || i!=current) {
                TRACKMOUSEEVENT tracking{sizeof(tracking),TME_LEAVE,strip,0};
                TrackMouseEvent(&tracking);
                current=i;stripHot=true;drawStrip();
                KillTimer(strip,5);
                if(prefs.preview && prefs.details[i].enabled) {
                    if(IsWindowVisible(mini)) preview();
                    else SetTimer(strip,4,hoverTimes[display.hover],nullptr);
                } else dismiss();
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            stripHot=false;drawStrip();KillTimer(strip,4);
            if(IsWindowVisible(mini)) SetTimer(strip,5,350,nullptr);
            return 0;
        case WM_TIMER:
            if(wp==4) preview();
            if(wp==5) {
                POINT p{};GetCursorPos(&p);
                if(!inside(strip,p)&&!inside(mini,p)) dismiss();
            }
            return 0;
        case WM_LBUTTONUP:
            picker=0;clearDetails();page=Open;present();
            return 0;
        case WM_RBUTTONUP: menu();return 0;
        }
        return DefWindowProcW(hwnd,msg,wp,lp);
    }
    if(hwnd!=panel && hwnd!=mini) return DefWindowProcW(hwnd,msg,wp,lp);
    if(msg==WM_PAINT) {paint(hwnd);return 0;}
    if(msg==WM_ERASEBKGND) return 1;
    auto& ui=hwnd==mini?miniUI:mainUI;
    if(hwnd==panel && msg==WM_LBUTTONDOWN) {
        int h=ui.hit(lp);
        if(h>=Drag && h<Drag+6) {
            dragFrom=dragTo=h-Drag;
            dragY=MulDiv(short(HIWORD(lp)),96,dpi);
            SetCapture(panel);
            InvalidateRect(panel,nullptr,FALSE);return 0;
        }
    }
    if(hwnd==panel && dragFrom>=0) {
        bool cancel=msg==WM_CAPTURECHANGED || msg==WM_CANCELMODE || (msg==WM_KEYDOWN && wp==VK_ESCAPE);
        if(msg==WM_MOUSEMOVE || msg==WM_LBUTTONUP || cancel) {
            dragY=MulDiv(short(HIWORD(lp)),96,dpi);
            dragTo=std::clamp((dragY-169)/39,0,5);
            if(msg==WM_LBUTTONUP || cancel) {
                if(!cancel) {
                    prefs.move(dragFrom,dragTo);
                    prefs.save();locateStrip();drawStrip();
                }
                dragFrom=dragTo=-1;
                if(GetCapture()==panel) ReleaseCapture();
            } else SetCursor(LoadCursorW(nullptr,IDC_SIZEALL));
            InvalidateRect(panel,nullptr,FALSE);return 0;
        }
    }
    if(msg==WM_MOUSEMOVE) {
        TRACKMOUSEEVENT tracking{sizeof(tracking),TME_LEAVE,hwnd,0};
        TrackMouseEvent(&tracking);
        int h=ui.hit(lp);
        if(h!=ui.hot) {ui.hot=h;InvalidateRect(hwnd,nullptr,FALSE);}
        SetCursor(LoadCursorW(nullptr,h>=Drag && h<Drag+6?IDC_SIZEALL:h>=0?IDC_HAND:IDC_ARROW));return 0;
    }
    if(msg==WM_MOUSELEAVE) {
        ui.hot=-1;InvalidateRect(hwnd,nullptr,FALSE);
        if(hwnd==mini) SetTimer(strip,5,350,nullptr);
        return 0;
    }
    if(msg==WM_LBUTTONUP) {
        int id=ui.hit(lp);
        if(hwnd==mini) dismiss();
        command(id<0?(hwnd==mini?Open:0):id);
        return 0;
    }
    if(hwnd==mini) {
        if(msg==WM_MOUSEACTIVATE) return MA_NOACTIVATE;
        if(msg==WM_RBUTTONUP) {menu();return 0;}
        return DefWindowProcW(hwnd,msg,wp,lp);
    }
    if (taskbarCreated && msg==taskbarCreated) {tooltip(NIM_ADD);dismiss();locateStrip();drawStrip();return 0;}
    switch (msg) {
    case WM_HOTKEY:if(wp>=5000&&wp<=5009)desk::chooseMode(int(wp)-5000);return 0;
    case showPanel: present();return 0;
    case WM_WTSSESSION_CHANGE:
        if(wp==WTS_SESSION_LOCK||wp==WTS_CONSOLE_DISCONNECT||wp==WTS_REMOTE_DISCONNECT)desk::awake::session(false);
        else if(wp==WTS_SESSION_UNLOCK)desk::awake::session(true);
        else if(wp==WTS_CONSOLE_CONNECT||wp==WTS_REMOTE_CONNECT||wp==WTS_SESSION_LOGON)desk::awake::session(desk::awake::sessionUnlocked());
        return 0;
    case WM_POWERBROADCAST:
        if(wp==PBT_APMRESUMEAUTOMATIC||wp==PBT_APMRESUMESUSPEND){
            if(wp==PBT_APMRESUMEAUTOMATIC)desk::wake();
            desk::awake::unlocked=desk::awake::sessionUnlocked();
            desk::awake::refresh(true,true);
        }
        return TRUE;
    case WM_TIMER:
        if(wp==2) {desk::awake::tick();desk::awake::updateMenu();updateLogin();pollOperations();discoveryTick();desk::poll();}
        if (wp==1) tick();
        if (wp==2 && scanning.valid() &&
            scanning.wait_for(std::chrono::milliseconds(0))==std::future_status::ready) {
            inventory=scanning.get();checked=true;registerRuntimes();
            if(inventory.known && !inventory.entries.empty() &&
               std::none_of(inventory.entries.begin(),inventory.entries.end(),[](auto& d){return d.name==watch.machine;})) {
                selectMachine(inventory.entries.front().name);
                if(page==Machines && IsWindowVisible(panel)) readServices();
            }
            if(!isUp(watch.machine)) {catalog={};lastRead=0;pendingRead=false;}
            scroll=std::min(scroll,std::max(0,int(inventory.entries.size())-rows));
            tooltip(NIM_MODIFY);
            InvalidateRect(panel,nullptr,FALSE);drawStrip();
        }
        if(wp==2 && operation.valid() &&
           operation.wait_for(std::chrono::milliseconds(0))==std::future_status::ready) {
            auto result=operation.get();
            if(!result || result->empty() || result->front().starts_with(L"!")) {
                report.clear();
                auto error=result&&!result->empty()?result->front().substr(1):
                    tr(L"Controller unavailable",L"Модуль управления недоступен");
                info(error);
            } else report=std::move(*result);
            refreshInventory();InvalidateRect(panel,nullptr,FALSE);
        }
        if(wp==2 && reloadProfile && page==Controls && !operation.valid() && !busyRuntime()) {
            reloadProfile=false;startOperation(Status);
        }
        if (wp==3) locateStrip();
        return 0;
    case trayCallback:
        if (lp==WM_LBUTTONUP) present();
        if (lp==WM_RBUTTONUP) menu();
        return 0;
    case WM_RBUTTONUP: menu();return 0;
    case WM_MOUSEWHEEL:
        if(page==Controls) {
            reportOffset+=GET_WHEEL_DELTA_WPARAM(wp)>0?-2:2;
            InvalidateRect(panel,nullptr,FALSE);return 0;
        }
        if(page==Machines) {
            if(view==View::Journal) {
                logScroll=std::max(0,logScroll+(GET_WHEEL_DELTA_WPARAM(wp)>0?-3:3));
                InvalidateRect(panel,nullptr,FALSE);return 0;
            }
            if(view!=View::List) return 0;
            int& pos=picker==SelectMachine?menuScroll:unitScroll;
            pos=std::max(0,pos+(GET_WHEEL_DELTA_WPARAM(wp)>0?-3:3));
            InvalidateRect(panel,nullptr,FALSE);return 0;
        }
        if(page==Resources) {
            offset=std::max(0,offset+(GET_WHEEL_DELTA_WPARAM(wp)>0?-3:3));
            InvalidateRect(hwnd,nullptr,FALSE);return 0;
        }
        scroll=std::clamp(scroll-(GET_WHEEL_DELTA_WPARAM(wp)>0?1:-1),0,
                          std::max(0,int(inventory.entries.size())-rows));
        InvalidateRect(hwnd,nullptr,FALSE);return 0;
    case WM_LBUTTONDOWN:
        if (ui.hit(lp)<0 && HIWORD(lp)<MulDiv(64,dpi,96)) {
            ReleaseCapture();SendMessageW(hwnd,WM_NCLBUTTONDOWN,HTCAPTION,0);
        }
        return 0;
    case WM_CHAR:
        if(page==Machines && !picker && view==View::List) {
            if(wp==VK_BACK && !search.empty()) search.pop_back();
            if(wp>=32 && wp<127 && search.size()<128) search+=wchar_t(wp);
            unitScroll=0;InvalidateRect(panel,nullptr,FALSE);
        }
        return 0;
    case WM_KEYDOWN:
        if(page==Machines && view!=View::List) {
            if(wp==VK_ESCAPE) {command(ReturnList);return 0;}
            if(wp==VK_F5) {command(ReadDetail);return 0;}
        }
        if(wp==VK_ESCAPE && picker) {command(Cancel);return 0;}
        if(wp==VK_ESCAPE && page==Machines && !search.empty()) {command(ClearSearch);return 0;}
        if(wp==VK_F5 && page==Machines) {command(ReadNow);return 0;}
        if (wp==VK_ESCAPE) command(Close);
        if (wp==VK_F5) refreshInventory();
        if (wp==VK_APPS) menu();
        return 0;
    case WM_APP+47: if(hwnd==panel)desk::updates::finish();return 0;
    case WM_CLOSE: previewLease.reset();clearDetails();ShowWindow(panel,SW_HIDE);return 0;
    case WM_DESTROY:
        desk::admin::close();desk::awake::stop();
        desk::resumeProcesses();
        desk::shutdown();
        Shell_NotifyIconW(NIM_DELETE,&tray);DestroyIcon(tray.hIcon);
        DestroyWindow(mini);DestroyWindow(strip);PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}
} // namespace

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR options,int) {
    if(wstring(options)==L"--pulse-uninstall-service")return int(desk::admin::persistent::uninstall());
    if(wstring(options).starts_with(L"--pulse-service "))return int(desk::admin::persistent::setup(options));
    if(wstring(options).starts_with(L"--pulse-admin "))return desk::admin::worker(options);
    if(wstring(options)==L"--mcp")return desk::agent::run();
    allowGuest=[](const wstring& name){return !guestBlocked(name);};
    if(wstring(options).starts_with(L"--pulse-boot ")) return bootHelper(options);
    SetProcessDPIAware();
    Handle lock(CreateMutexW(nullptr,FALSE,L"Local\\WslPulseDesktop"));
    if (GetLastError()==ERROR_ALREADY_EXISTS) {
        if (auto existing=FindWindowW(panelClass,L"WSL Pulse")) PostMessageW(existing,showPanel,0,0);
        return 0;
    }
    Apartment apartment;
    if(pulse::messages::registered())SetCurrentProcessExplicitAppUserModelID(pulse::messages::appId);
    GraphicsSession graphics;
    dpi=int(GetDpiForSystem());
    PWSTR local{};
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&local))) {
        controllerPath=wstring(local)+L"\\WSL Pulse\\Controller.lnk";
        adapter=wstring(local)+L"\\WSL Pulse\\PulseControl.exe";
        auto nativeName=stored(L"ManagedDistribution");
        profile=!IsUserAnAdmin() && ((!nativeName.empty() && Policy::read(nativeName).link.empty()) ||
                (setting(L"LocalProfile",0)==1 && GetFileAttributesW(adapter.c_str())!=INVALID_FILE_ATTRIBUTES));
        CoTaskMemFree(local);
    }
    WNDCLASSW cls{};
    cls.hInstance=instance;cls.lpfnWndProc=procedure;cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    cls.lpszClassName=panelClass;RegisterClassW(&cls);
    cls.lpszClassName=bandClass;RegisterClassW(&cls);
    panel=CreateWindowExW(WS_EX_TOOLWINDOW,panelClass,L"WSL Pulse",WS_POPUP,
        0,0,1,1,nullptr,nullptr,instance,nullptr);
    strip=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_LAYERED|WS_EX_NOACTIVATE,
        bandClass,L"WSL Pulse widget",WS_POPUP,0,0,1,1,nullptr,nullptr,instance,nullptr);
    mini=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,panelClass,
        L"WSL Pulse preview",WS_POPUP,0,0,1,1,panel,nullptr,instance,nullptr);
    if (!panel || !strip || !mini) return 1;
    // Per-pixel alpha is supplied by UpdateLayeredWindow.
    tray.cbSize=sizeof(tray);tray.hWnd=panel;tray.uID=1;tray.uFlags=NIF_TIP|NIF_ICON|NIF_MESSAGE;
    tray.uCallbackMessage=trayCallback;
    tray.hIcon=static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(1),IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),0));
    if (!tray.hIcon) tray.hIcon=makeIcon();
    taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");
    prefs.read(hasController(),profile);
    selectMachine(stored(L"Distribution"));
    russian=setting(L"Russian",0)!=0;
    compact=setting(L"Compact",1)!=0;
    silent=setting(L"SilentLogin",1)!=0;
    bool login=wstring(options)==L"--login --widget";
    signInSession=login;
    desk::registerModes();
    desk::admin::persistent::init();
    desk::awake::start();
    scanScheduler();
    tooltip(NIM_ADD);
    tick();
    SetTimer(panel,1,2000,nullptr);SetTimer(panel,2,500,nullptr);
    bool host=wcsstr(options,L"--host")!=nullptr;
    if(host) prefs.mask|=15;
    widget=host || setting(L"Widget",wcsstr(options,L"--widget")!=nullptr)!=0;
    if(widget) {SetTimer(panel,3,200,nullptr);locateStrip();}
    if(!(login && silent) && !wcsstr(options,L"--tray")) {
        bool welcome=!setting(L"WelcomeSeen",0) && !profile && !setting(L"LoginWSL",0) && !setting(L"Metrics",0);
        if(welcome&&desk::show(3))remember(L"WelcomeSeen",1);
        else present();
    }
    MSG msg{};
    while (GetMessageW(&msg,nullptr,0,0)>0) {TranslateMessage(&msg);DispatchMessageW(&msg);}
    if(!desk::updates::installer.empty()){lock.reset();return desk::updates::launch();}
    return 0;
}
