#include "metrics.hpp"
#include "capsules.hpp"
#include "startup.hpp"
#include <cwctype>
#include <shellapi.h>
#include <shlobj.h>
#include <cmath>
#include <deque>
#include <future>
#include <format>

namespace {
using namespace pulse;
using std::wstring;
using std::to_wstring;

constexpr wchar_t panelClass[]=L"WslPulseDashboard", bandClass[]=L"WslPulseStrip";
constexpr UINT callback=WM_APP+10, showPanel=WM_APP+11;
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
enum { Support=270, General=300, WidgetPage, MonitorPage, LoginToggle, SilentToggle, AutoWSL, LoginDelay, LoginTarget,
       LoginPlan, CancelJob, ToggleCompact, HoverDelay, ScanRate, FullHide, ShowActions, Topmost,
       ShowAdvice, ToolMenu, SigninOptions, ExpandIndicator, StartupMenu, AccountInfo };
constexpr std::array<DWORD,4> delays{0,15,30,60};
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
LoginJob job;
DWORD delayIndex=1;
bool silent=true;
std::optional<LoginLink> loginLink;
std::future<JobResult> starter;
JobResult jobStatus=JobResult::None;
ULONGLONG launchAt=0;
void cancelLogin() {
    if(launchAt) {jobStatus=JobResult::Cancelled;launchAt=0;}
}
void updateLogin() {
    if(starter.valid() && starter.wait_for(std::chrono::milliseconds(0))==std::future_status::ready) {
        jobStatus=starter.get();nextScan=0;
        remember(L"LoginOutcome",DWORD(jobStatus));
        InvalidateRect(panel,nullptr,FALSE);
    }
    if(!launchAt || GetTickCount64()<launchAt) return;
    launchAt=0;
    if(operation.valid() || unitBusy()) {jobStatus=JobResult::Skipped;return;}
    jobStatus=JobResult::Starting;
    starter=std::async(std::launch::async,runLoginJob,job);
}
wstring jobText() {
    switch(jobStatus) {
    case JobResult::Waiting: return tr(L"Pending • click to cancel",L"Ожидание • нажмите для отмены");
    case JobResult::Starting: return tr(L"Starting…",L"Запуск…");
    case JobResult::Complete: return tr(L"Started",L"Запущено");
    case JobResult::Changed: return tr(L"Review settings",L"Проверьте параметры");
    case JobResult::Skipped: return tr(L"Skipped",L"Пропущено");
    case JobResult::Cancelled: return tr(L"Cancelled",L"Отменено");
    case JobResult::Failed: return tr(L"Check WSL",L"Проверьте WSL");
    default: return tr(L"No runs",L"Нет запусков");
    }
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
    bool on=loginLink && loginLink->state==LinkState::Owned;
    sectionTitle(c,91,tr(L"STARTUP AND AUTOMATION",L"ЗАПУСК И АВТОМАТИЗАЦИЯ"));
    rowOption(c,117,LoginToggle,tr(L"Launch Pulse at sign-in",L"Запуск Pulse при входе"),L"",on);
    rowOption(c,160,SilentToggle,tr(L"Start minimized to tray",L"Запускать в трее"),L"",silent);
    auto external=stored(L"ManagedDistribution");
    bool managed=hasController() && !external.empty();
    if(managed && job.machine.empty() && std::none_of(inventory.entries.begin(),inventory.entries.end(),
        [&](auto& item){return validMachine(item.name) && _wcsicmp(item.name.c_str(),external.c_str()) &&
            _wcsicmp(item.name.c_str(),L"docker-desktop") && _wcsicmp(item.name.c_str(),L"docker-desktop-data");})) {
        sectionTitle(c,211,tr(L"WSL   /   WINDOWS TASK SCHEDULER",L"WSL   /   ПЛАНИРОВЩИК WINDOWS"));
        rowOption(c,239,Controls,tr(L"Service profile",L"Профиль служб"),external);
        rowOption(c,282,StartupMenu,tr(L"Scheduled task",L"Задача Windows"),stored(L"ManagedTask"));
        c.text(20,328,407,27,tr(L"Boot and sign-in are handled by your existing task.",
            L"Запуск при загрузке и входе выполняет текущая задача."),13,muted);
        c.text(20,355,407,27,tr(L"Pulse will not launch this distribution a second time.",
            L"Pulse не будет запускать этот дистрибутив повторно."),13,muted);
        sectionTitle(c,391,tr(L"WINDOWS ACCOUNT",L"УЧЁТНАЯ ЗАПИСЬ WINDOWS"));
        rowOption(c,419,AccountInfo,tr(L"Automatic sign-in",L"Автоматический вход"),autoLoginSetting());
        rowOption(c,462,SigninOptions,tr(L"Windows sign-in options",L"Параметры входа Windows"),L"↗");
        return;
    }
    sectionTitle(c,205,tr(L"WSL AFTER SIGN-IN",L"WSL ПОСЛЕ ВХОДА"));
    rowOption(c,231,LoginTarget,tr(L"Distribution",L"Дистрибутив"),
        job.machine.empty()?tr(L"Choose…",L"Выбрать…"):job.machine);
    rowOption(c,274,LoginDelay,tr(L"Delay",L"Задержка"),to_wstring(delays[delayIndex])+tr(L" s",L" с"));
    rowOption(c,317,LoginPlan,tr(L"User services",L"Службы пользователя"),
        job.scenario?tr(L"Scenario ",L"Сценарий ")+to_wstring(job.scenario):tr(L"None",L"Нет"));
    rowOption(c,360,AutoWSL,tr(L"Launch WSL at sign-in",L"Запуск WSL при входе"),L"",job.enabled);
    c.text(18,402,190,28,tr(L"Last sign-in job",L"Последний запуск"),12,muted);
    c.text(194,402,231,28,jobText(),12,launchAt?mint:muted,true,DT_RIGHT);
    if(launchAt) mainUI.regions.push_back({{c.p(16),c.p(402),c.p(428),c.p(430)},CancelJob});
    if(hasController()) rowOption(c,435,Controls,tr(L"External boot profile",L"Внешний профиль"),external.empty()?label(Controls):external);
    else rowOption(c,435,AccountInfo,tr(L"Automatic sign-in",L"Автоматический вход"),autoLoginSetting());
    rowOption(c,480,SigninOptions,tr(L"Windows sign-in options",L"Параметры входа Windows"),L"↗");
}
int chooseMenu(const std::vector<wstring>& options,int selected) {
    auto m=CreatePopupMenu();
    for(int i=0;i<int(options.size());i++) {
        wstring caption;
        for(auto ch:options[i]) {if(ch==L'&') caption+=L'&';caption+=ch;}
        AppendMenuW(m,MF_STRING|(i==selected?MF_CHECKED:0),i+1,caption.c_str());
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
    if(steps.empty() || starter.valid() || operation.valid() || executing.valid()) return;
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
    c.text(270,228,145,33,r.startup,13,muted,false,DT_RIGHT);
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
    for(int i=0;i<12 && i+1<int(report.size());++i) {
        auto& line=report[i+1];
        if(line.empty()) continue;
        int x=31+(i/6)*199,y=159+(i%6)*38;
        c.box(x,y+9,7,7,line[0]=='+'?mint:line[0]=='-'?orange:muted,4);
        c.text(x+15,y,166,25,line.substr(1),14,white);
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
int miniWidth() {return briefMode(current)?264:miniW;}
int miniHeight() {return briefMode(current)?(prefs.details[current].buttons[0]==Empty?82:120):miniH;}
void compactPreview(const Canvas& c,const Detail& d) {
    int block=d.blocks[0];
    auto title=blockName(block);
    if(block==NetworkGraph) title=metricName(current==5?5:4);
    if(block==WindowsGraphs) title=current==3?L"RAM":L"CPU";
    if(block==MemoryInfo) title=current==1?tr(L"Virtual machine",L"Виртуальная машина"):tr(L"Memory",L"Память");
    c.text(13,5,205,23,title,13,white,true);
    miniUI.button(c,221,5,32,23,Edit+current,L"⚙",false,14);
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
        if(current==1) msg=sample.total && sample.vm?
            percent(int(100.*double(*sample.vm)/double(sample.total)+0.5))+tr(L" of physical memory",L" физической памяти"):
            tr(L"No active VM reading",L"Нет данных о ВМ");
        c.text(13,31,238,22,msg,13,white);
        c.box(14,62,236,5,faint,2);
        if(sample.total) {
            int amount=current==1?int(std::min(1.,double(sample.vm.value_or(0))/double(sample.total))*236):
                236*std::clamp(sample.memory,0,100)/100;
            if(amount>0) c.box(14,62,amount,5,current==1?blue:teal,2);
        }
    } else if(block==WindowsGraphs) {
        bool cpu=current!=3;
        c.graph(14,35,142,33,cpu,cpu?blue:teal);
        int peak=-1;
        for(auto& h:history) peak=std::max(peak,cpu?h.cpu:h.memory);
        c.text(162,30,87,18,tr(L"Peak",L"Пик"),11,muted,false,DT_RIGHT);
        c.text(162,48,87,22,percent(peak),14,white,true,DT_RIGHT);
    } else if(block==NetworkGraph) {
        bool down=current!=5;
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
    if(d.buttons[0]!=Empty) miniUI.button(c,12,85,240,26,d.buttons[0],label(d.buttons[0]),false,12);
}
void paintMini(const Canvas& c) {
    miniUI.regions.clear();
    auto& d=prefs.details[current];
    c.box(0,0,miniWidth(),miniHeight(),RGB(74,74,74));
    c.box(1,1,miniWidth()-2,miniHeight()-2,paper);
    if(briefMode(current)) return compactPreview(c,d);
    c.text(14,7,187,28,metricName(current),15,white,true);
    miniUI.button(c,324,7,31,26,Edit+current,L"⚙",false,16);
    section(c,41,d.blocks[0]);
    section(c,141,d.blocks[1]);
    miniUI.actions(c,12,243,117,d.buttons);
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
void chooseMetrics(int room) {
    band.clear();shown=0;bandWidth=0;
    for(auto i:prefs.layout()) {
        if(i<0) break;
        if(i==6) continue;
        bool join=!band.empty() && prefs.together(band.back().id,i);
        bool paired=join && i>=4 && band.back().id>=4;
        if(paired) {
            band.back().lane=1;
            band.push_back({i,band.back().x,band.back().left,true,2});
        } else {
            int x=bandWidth+(join||band.empty()?0:4);
            if(x+lengths[i]>room) break;
            if(join) {
                if(band.back().lane==2) band[band.size()-2].right=false;
                band.back().right=false;
            }
            band.push_back({i,x,!join,true});
            bandWidth=x+lengths[i];
        }
        shown|=1u<<i;
    }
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
void drawStrip() {
    if (!widget || band.empty()) return;
    using Gdiplus::Color;
    auto status=!inventory.known?Color(255,176,50):
        inventory.count()?Color(41,219,177):Color(151,168,190);
    std::array dots{status,Color(98,181,255),Color(45,205,238),Color(156,130,247),
        Color(62,202,166),Color(244,178,91),Color(156,130,247)};
    std::array names{L"WSL",L"VM",L"CPU",L"RAM",L"↓",L"↑",tr(L"Free",L"Своб.")};
    Capsules art(dpi,bandWidth,false);
    for(auto s:band) {
        int i=s.id;
        bool net=i==4 || i==5;
        auto val=net && sample.network?compactSpeed(i==4?sample.network->down:sample.network->up):metricValue(i);
        art.hover=stripHot && i==current;
        art.pill(float(s.x),float(lengths[i]),dots[i],names[i],val,
            (i==2 && sample.cpu>=90)||(i==3 && sample.memory>=88),s.left,s.right,net,s.lane);
    }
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
    bool details=wantsProcesses();
    if(!details && !(paused && page==Resources && IsWindowVisible(panel))) {
        processes={};paused=false;
    }
    sample=monitor.read(details?&processes:nullptr);
    history.push_back(sample);
    if (history.size()>60) history.pop_front();
    if (GetTickCount64()>=nextScan) refreshInventory();
    tooltip(NIM_MODIFY);
    if (IsWindowVisible(mini)) InvalidateRect(mini,nullptr,FALSE);
    if (IsWindowVisible(panel)) InvalidateRect(panel,nullptr,FALSE);
    drawStrip();
}
void present() {
    dismiss();
    POINT pt{};GetCursorPos(&pt);
    MONITORINFO m{};m.cbSize=sizeof(m);
    GetMonitorInfoW(MonitorFromPoint(pt,MONITOR_DEFAULTTOPRIMARY),&m);
    int w=MulDiv(width,dpi,96),h=MulDiv(height,dpi,96);
    SetWindowPos(panel,display.top?HWND_TOPMOST:HWND_NOTOPMOST,m.rcWork.right-w-12,m.rcWork.bottom-h-12,w,h,SWP_SHOWWINDOW);
    SetForegroundWindow(panel);
    refreshInventory();
}
void launch(const wstring& path) {
    if (path.empty() || INT_PTR(ShellExecuteW(panel,L"open",path.c_str(),nullptr,nullptr,SW_SHOW))<=32)
        MessageBoxW(panel,tr(L"Could not open the application.",L"Не удалось открыть приложение."),
                    L"WSL Pulse",MB_OK|MB_ICONWARNING);
}
void startOperation(int id) {
    if((discovery.valid() || unitBusy() || sampling.valid()) && id!=Status) {
        MessageBoxW(panel,tr(L"Wait for the service scan to finish.",L"Дождитесь окончания проверки служб."),L"WSL Pulse",MB_OK);
        return;
    }
    if(!profile || operation.valid() || starter.valid() || id<StartProfile || id>Status) return;
    if(id!=Status) {
        cancelLogin();
        auto warn=id==StartProfile?tr(L"Start the configured services?",L"Запустить настроенные службы?"):
            id==SaveMemory?tr(L"Stop optional services? Save your work first.",L"Остановить дополнительные службы? Сохраните работу."):
            tr(L"This will interrupt the configured WSL sessions. Save your work first. Continue?",
               L"Активные сеансы выбранного профиля WSL прервутся. Сохраните работу. Продолжить?");
        if(MessageBoxW(panel,warn,label(id).c_str(),MB_OKCANCEL|MB_DEFBUTTON2|MB_ICONWARNING)!=IDOK) return;
    }
    auto arg=std::array{L"on",L"eco",L"restart",L"off",L"status"}[id-StartProfile];
    operation=std::async(std::launch::async,[arg]{
        return capture(adapter,L"\""+adapter+L"\" "+arg,false);
    });
    InvalidateRect(panel,nullptr,FALSE);
}
void optionCommand(int id) {
    auto warn=[](const wchar_t* en,const wchar_t* ru) {
        MessageBoxW(panel,tr(en,ru),L"WSL Pulse",MB_OK|MB_ICONINFORMATION);
    };
    auto toggle=[](bool& value,const wchar_t* name) {value=!value;remember(name,value);};
    if(id==WidgetPage || id==MonitorPage) {picker=0;editing=-1;page=id;clearDetails();}
    if(id==LoginToggle) {
        if(!loginLink || !loginLink->toggle()) warn(L"Could not update this account's Pulse shortcut. Check the Startup folder.",
            L"Не удалось изменить ярлык Pulse. Проверьте папку автозагрузки.");
        else if(loginLink->state==LinkState::Absent) {cancelLogin();job.enabled=false;job.save();}
    }
    if(id==SilentToggle) toggle(silent,L"SilentLogin");
    if(id==LoginDelay) {
        int i=chooseMenu({L"0 s",L"15 s",L"30 s",L"60 s"},int(delayIndex));
        if(i>=0) {delayIndex=i;remember(L"LoginDelay",delayIndex);}
    }
    if(id==LoginTarget) {
        std::vector<wstring> entries;
        int selected=-1;
        auto managed=stored(L"ManagedDistribution");
        for(auto& d:inventory.entries) {
            if(!validMachine(d.name) || !_wcsicmp(d.name.c_str(),managed.c_str()) ||
                !_wcsicmp(d.name.c_str(),L"docker-desktop") || !_wcsicmp(d.name.c_str(),L"docker-desktop-data")) continue;
            if(d.name==job.machine) selected=int(entries.size());
            entries.push_back(d.name);
        }
        if(entries.empty()) warn(L"No other eligible distributions. A linked boot profile handles its own startup.",
            L"Нет доступных дистрибутивов. Подключённый профиль сам управляет запуском.");
        else {
            int i=chooseMenu(entries,selected);
            if(i>=0 && entries[i]!=job.machine) {
                cancelLogin();job={};job.machine=entries[i];job.save();
            }
        }
    }
    if(id==LoginPlan) {
        if(job.machine.empty()) return warn(L"Select a distribution first.",L"Сначала выберите дистрибутив.");
        std::vector<wstring> entries{tr(L"None",L"Нет")};
        for(int i=0;i<3;i++) {
            auto steps=parsePlan(stored(planKey(job.machine,i)));
            entries.push_back(tr(L"Scenario ",L"Сценарий ")+to_wstring(i+1)+
                (safeForLogin(steps)?L"  ·  "+to_wstring(steps.size()):tr(L"  ·  unavailable",L"  ·  недоступен")));
        }
        int i=chooseMenu(entries,int(job.scenario));
        if(i>=0) {
            auto data=i?stored(planKey(job.machine,i-1)):L"";
            if(i && !safeForLogin(parsePlan(data))) warn(L"Create a scenario with only Start steps for user services.",
                L"Создайте сценарий только с запуском личных служб.");
            else {cancelLogin();job.enabled=false;job.approved=data;job.scenario=i;job.save();}
        }
    }
    if(id==AutoWSL) {
        if(job.enabled) {cancelLogin();job.enabled=false;job.save();}
        else if(!loginLink || loginLink->state!=LinkState::Owned) warn(L"Enable Pulse at sign-in first.",L"Сначала включите запуск Pulse при входе.");
        else if(!job.valid()) warn(L"Choose an unmanaged distribution and review its scenario. Existing boot profiles run independently.",
            L"Выберите дистрибутив без внешнего управления и проверьте сценарий. Существующий профиль работает отдельно.");
        else {
            wstring msg=tr(L"Launch at future sign-ins? ",L"Запускать при следующих входах? ")+job.machine;
            for(auto& step:parsePlan(job.approved)) msg+=L"\n+ "+step.unit.name;
            if(MessageBoxW(panel,msg.c_str(),L"WSL Pulse",MB_OKCANCEL|MB_DEFBUTTON2)==IDOK) {job.enabled=true;job.save();}
        }
    }
    if(id==CancelJob) cancelLogin();
    if(id==AccountInfo) {
        auto msg=tr(L"Windows manages automatic sign-in. Anyone with physical access could enter your session. Pulse never reads your password. Open Microsoft Autologon documentation?",
            L"Автовходом управляет Windows. Человек с физическим доступом может войти в ваш сеанс. Pulse не читает пароль. Открыть документацию Microsoft Autologon?");
        if(MessageBoxW(panel,msg,L"WSL Pulse",MB_YESNO|MB_DEFBUTTON2|MB_ICONINFORMATION)==IDYES)
            launch(L"https://learn.microsoft.com/en-us/sysinternals/downloads/autologon");
    }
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
    if(id>=General) {optionCommand(id);return;}
    if(!id) return;
    if(id==Support) {launch(L"https://web.tribute.tg/d/WsB");return;}
    if(id>=Inspect && id<Support) {serviceAction(id);return;}
    if(id==Close) {clearDetails();ShowWindow(panel,SW_HIDE);return;}
    if(id==Exit && !operation.valid() && !unitBusy() && !starter.valid()) {DestroyWindow(panel);return;}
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
    if(id==Controls && !profile) {if(hasController()) launch(controllerPath);return;}
    if(id==Settings || id==WidgetPage) editing=-1;
    if(id>=Edit && id<Edit+7) {editing=id-Edit;id=WidgetPage;}
    if(id==Open || id==Machines || id==Resources || id==Startup || id==WidgetPage || id==Settings || id==Controls || (id>=StartProfile && id<=Status)) {
        page=id>=StartProfile && id<=Status?Controls:id;
        picker=0;clearDetails();
        if(!IsWindowVisible(panel)) present();
        if(page==Machines) {refreshInventory();readServices();}
        if(page==Startup) {loginLink.emplace();refreshInventory();}
        if(page==Resources) prime(); else paused=false;
        if(page==Controls) startOperation(id==Controls?Status:id);
        if(page==Open) refreshInventory();
    }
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
void menu() {
    dismiss();
    auto m=CreatePopupMenu();
    AppendMenuW(m,MF_STRING,4,tr(L"Open WSL Pulse",L"Открыть WSL Pulse"));
    AppendMenuW(m,MF_STRING,Startup,tr(L"Startup and automation",L"Запуск и автоматизация"));
    AppendMenuW(m,MF_STRING,Settings,label(Settings).c_str());
    if(hasController()) AppendMenuW(m,MF_STRING,Controls,tr(L"Service profile",L"Профиль служб"));
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    AppendMenuW(m,MF_STRING,Support,tr(L"♥ Support via Tribute",L"♥ Поддержать через Tribute"));
    AppendMenuW(m,operation.valid()||unitBusy()||starter.valid()?MF_GRAYED:MF_STRING,6,tr(L"Exit monitor",L"Закрыть монитор"));
    POINT p{};GetCursorPos(&p);SetForegroundWindow(panel);
    int selected=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,panel,nullptr);
    DestroyMenu(m);PostMessageW(panel,WM_NULL,0,0);command(selected);
}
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
    case showPanel: present();return 0;
    case WM_TIMER:
        if(wp==2) {updateLogin();pollOperations();discoveryTick();}
        if (wp==1) tick();
        if (wp==2 && scanning.valid() &&
            scanning.wait_for(std::chrono::milliseconds(0))==std::future_status::ready) {
            inventory=scanning.get();checked=true;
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
                MessageBoxW(panel,error.c_str(),L"WSL Pulse",MB_OK|MB_ICONWARNING);
            } else report=std::move(*result);
            refreshInventory();InvalidateRect(panel,nullptr,FALSE);
        }
        if (wp==3) locateStrip();
        return 0;
    case callback:
        if (lp==WM_LBUTTONUP) present();
        if (lp==WM_RBUTTONUP) menu();
        return 0;
    case WM_RBUTTONUP: menu();return 0;
    case WM_MOUSEWHEEL:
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
        if (wp==VK_ESCAPE) ShowWindow(panel,SW_HIDE);
        if (wp==VK_F5) refreshInventory();
        if (wp==VK_APPS) menu();
        return 0;
    case WM_CLOSE: clearDetails();ShowWindow(panel,SW_HIDE);return 0;
    case WM_DESTROY:
        Shell_NotifyIconW(NIM_DELETE,&tray);DestroyIcon(tray.hIcon);
        DestroyWindow(mini);DestroyWindow(strip);PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}
} // namespace

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR options,int) {
    SetProcessDPIAware();
    Handle lock(CreateMutexW(nullptr,FALSE,L"Local\\WslPulseDesktop"));
    if (GetLastError()==ERROR_ALREADY_EXISTS) {
        if (auto existing=FindWindowW(panelClass,L"WSL Pulse")) PostMessageW(existing,showPanel,0,0);
        return 0;
    }
    Apartment apartment;
    GraphicsSession graphics;
    dpi=int(GetDpiForSystem());
    PWSTR local{};
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&local))) {
        controllerPath=wstring(local)+L"\\WSL Pulse\\Controller.lnk";
        adapter=wstring(local)+L"\\WSL Pulse\\PulseControl.exe";
        profile=setting(L"LocalProfile",0)==1 && !IsUserAnAdmin() &&
                GetFileAttributesW(adapter.c_str())!=INVALID_FILE_ATTRIBUTES;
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
    tray.uCallbackMessage=callback;
    tray.hIcon=static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(1),IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),0));
    if (!tray.hIcon) tray.hIcon=makeIcon();
    taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");
    prefs.read(hasController(),profile);
    selectMachine(stored(L"Distribution"));
    russian=setting(L"Russian",0)!=0;
    compact=setting(L"Compact",1)!=0;
    silent=setting(L"SilentLogin",1)!=0;
    job.load();delayIndex=option(L"LoginDelay",1);
    jobStatus=JobResult(setting(L"LoginOutcome",0));
    bool login=wstring(options)==L"--login --widget";
    if(login && job.enabled) {
        launchAt=GetTickCount64()+1000*delays[delayIndex];
        jobStatus=JobResult::Waiting;
    }
    tooltip(NIM_ADD);
    tick();
    SetTimer(panel,1,2000,nullptr);SetTimer(panel,2,500,nullptr);
    bool host=wcsstr(options,L"--host")!=nullptr;
    if(host) prefs.mask|=15;
    widget=host || setting(L"Widget",wcsstr(options,L"--widget")!=nullptr)!=0;
    if(widget) {SetTimer(panel,3,200,nullptr);locateStrip();}
    if(!(login && silent) && !wcsstr(options,L"--tray")) present();
    MSG msg{};
    while (GetMessageW(&msg,nullptr,0,0)>0) {TranslateMessage(&msg);DispatchMessageW(&msg);}
    return 0;
}
