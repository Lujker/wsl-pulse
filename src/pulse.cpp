#include "metrics.hpp"
#include "capsules.hpp"
#include "preferences.hpp"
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
bool limited=false, profile=false;
wstring adapter;
int page=Open,editing=-1,current=0,offset=0;
bool grouped=true,sortCpu=false,paused=false;
Processes processes;
bool wantsProcesses() {
    if(page==Resources && IsWindowVisible(panel)) return !paused;
    auto b=prefs.details[current].blocks;
    return IsWindowVisible(mini) && (b[0]>=TopCpu || b[1]>=TopCpu);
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
bool russian = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_RUSSIAN;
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
    case Resources: return tr(L"Resources",L"Ресурсы");
    case SystemMonitor: return tr(L"Resmon",L"Монитор ОС");
    case NetworkSettings: return tr(L"Network",L"Сеть Windows");
    case Empty: return tr(L"No button",L"Без кнопки");
    case Tasks: return tr(L"Task Manager",L"Диспетчер");
    case Refresh: return tr(L"Refresh WSL",L"Обновить WSL");
    case Settings: return tr(L"Customize",L"Настроить");
    case Controls: return tr(L"Services",L"Службы");
    case Widget: return widget?tr(L"Hide widget",L"Скрыть виджет"):tr(L"Show widget",L"Виджет");
    case StartProfile: return tr(L"Start / Normal",L"Вкл. / Обычный");
    case SaveMemory: return tr(L"Eco",L"Экономный");
    case RestartProfile: return tr(L"Restart",L"Перезапуск");
    case StopProfile: return tr(L"Stop",L"Выключить");
    case Status: return tr(L"Check",L"Проверить");
    default: return tr(L"Overview",L"Обзор");
    }
}
enum { Close=20, Preview, Reset, Toggle=30, Up=40, Down=50, Previous=60, Next=70,
       Edit=80, Group=90, BackBlock=100, ForwardBlock=102, Enabled=104, ResetOne,
       Grouped, SortCpu, SortRam, Pause };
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
        tr(L"Top CPU apps",L"Лидеры по CPU"),tr(L"Top memory apps",L"Лидеры по ОЗУ")}[i];
}
void editDetail(const Canvas& c) {
    auto& d=prefs.details[editing];
    mainUI.button(c,16,101,83,30,Settings,tr(L"‹  Back",L"‹  Назад"));
    c.text(111,101,208,30,metricName(editing),16,white,true);
    mainUI.button(c,323,101,105,30,Enabled,d.enabled?tr(L"Preview on",L"Сводка вкл."):tr(L"Preview off",L"Сводка выкл."),d.enabled);
    c.text(17,145,410,21,tr(L"GROUP   /   share one capsule",L"ГРУППА   /   объединить в одну капсулу"),12,muted,true);
    for(int i=0;i<4;i++) mainUI.button(c,16+i*105,172,97,30,Group+i,
        i?tr(L"Group ",L"Группа ")+to_wstring(i):tr(L"Separate",L"Отдельно"),i==d.group);
    c.text(17,219,410,22,tr(L"HOVER PREVIEW   /   select two sections",L"ПРИ НАВЕДЕНИИ   /   выберите два блока"),12,muted,true);
    for(int row=0;row<2;row++) {
        int y=249+row*44;
        mainUI.button(c,16,y,40,36,BackBlock+row,L"‹",false,20);
        mainUI.button(c,62,y,320,36,ForwardBlock+row,to_wstring(row+1)+L"    "+blockName(d.blocks[row]));
        mainUI.button(c,388,y,40,36,ForwardBlock+row,L"›",false,20);
    }
    c.text(18,346,410,25,tr(L"SHORTCUTS   /   only for this indicator",L"КНОПКИ   /   только для этого показателя"),12,muted,true);
    for(int i=0;i<3;i++) {
        int x=16+i*140;
        mainUI.button(c,x,379,132,34,Next+i,label(d.buttons[i]));
        mainUI.button(c,x,420,63,26,Previous+i,L"‹",false,18);
        mainUI.button(c,x+69,420,63,26,Next+i,L"›",false,18);
    }
    mainUI.button(c,16,478,170,36,ResetOne,tr(L"Reset indicator",L"Сбросить индикатор"));
    mainUI.button(c,196,478,232,36,Settings,tr(L"Done",L"Готово"),true);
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
    mainUI.button(c,16,489,132,31,Tasks,label(Tasks));
    mainUI.button(c,156,489,132,31,SystemMonitor,label(SystemMonitor));
    mainUI.button(c,296,489,132,31,NetworkSettings,label(NetworkSettings));
}
void preferences(const Canvas& c) {
    if(editing>=0) return editDetail(c);
    auto toggle=[&](int x,int y,int w,int id,const wstring& title,bool on) {
        mainUI.button(c,x,y,w,30,id,(on?L"✓   ":L"○   ")+title,on);
    };
    toggle(16,100,202,Widget,tr(L"Taskbar widget",L"На панели задач"),widget);
    toggle(226,100,202,Preview,tr(L"Hover preview",L"При наведении"),prefs.preview);
    c.text(18,134,410,24,tr(L"INDICATORS    /    click a name to customize",L"ИНДИКАТОРЫ    /    нажмите название для настройки"),12,muted,true);
    for(int row=0;row<7;row++) {
        int i=prefs.order[row],y=160+row*31;
        bool on=(prefs.mask&(1u<<i))!=0;
        mainUI.button(c,16,y,26,26,Toggle+i,on?L"✓":L"○",on);
        int g=prefs.details[i].group;
        mainUI.button(c,48,y,178,26,Edit+i,metricName(i)+L"   ›",false,12);
        c.text(231,y,92,26,metricValue(i),12,on?white:muted,false,DT_RIGHT);
        c.text(324,y,30,26,g?tr(L"G",L"Г")+to_wstring(g):L"·",12,muted,true,DT_CENTER);
        if(row) mainUI.button(c,358,y,32,26,Up+row,L"↑");
        if(row<6) mainUI.button(c,396,y,32,26,Down+row,L"↓");
    }
    c.text(18,377,410,26,tr(L"QUICK ACTIONS    /    overview",L"БЫСТРЫЕ КНОПКИ    /    обзор"),12,muted,true);
    for(int i=0;i<3;i++) {
        int x=16+i*140;
        mainUI.button(c,x,408,132,34,Next+i,label(prefs.buttons[i]));
        mainUI.button(c,x,447,63,25,Previous+i,L"‹",false,18);
        mainUI.button(c,x+69,447,63,25,Next+i,L"›",false,18);
    }
    mainUI.button(c,16,488,128,30,Reset,tr(L"Defaults",L"Сбросить"));
    c.text(152,488,275,30,limited?tr(L"Only metrics that fit are shown",L"Видны только поместившиеся метрики"):
        tr(L"Changes are saved automatically",L"Изменения сохраняются сразу"),12,muted,false,DT_RIGHT);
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
    if(block==MemoryInfo) {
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
void paintMini(const Canvas& c) {
    miniUI.regions.clear();
    auto& d=prefs.details[current];
    c.box(0,0,miniW,miniH,RGB(74,74,74));
    c.box(1,1,miniW-2,miniH-2,paper);
    c.text(14,7,187,28,metricName(current),15,white,true);
    c.text(202,7,114,28,metricValue(current),14,white,true,DT_RIGHT);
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
    c.text(222,6,162,40,state(),14,muted,true,DT_RIGHT);
    mainUI.button(c,396,10,32,31,Close,L"×",false,20);
    int n=hasController()?4:3;
    for(int i=0;i<n;++i) {
        int id=i==0?Open:i==1?Resources:i==n-1?Settings:Controls;
        mainUI.button(c,16+i*420/n,53,420/n-8,32,id,label(id),page==id);
    }
    if(page==Resources) return resources(c);
    if(page==Settings) return preferences(c);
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
    c.text(20,417,408,32,msg,14,a==Advice::Normal?muted:a==Advice::Unknown?muted:orange,true);
    mainUI.actions(c,16,456,140,prefs.buttons);
    c.text(19,500,405,27,tr(L"Vmmem is a shared estimate  ·  Right-click for menu",
        L"Vmmem — общая оценка. Меню по правой кнопке"),12,muted);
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
struct Segment { int id,x; bool left,right; };
std::vector<Segment> band;
void chooseMetrics(int room) {
    band.clear();shown=0;bandWidth=0;
    for(auto i:prefs.layout()) {
        if(i<0) break;
        bool join=!band.empty() && prefs.together(band.back().id,i);
        int x=bandWidth+(join||band.empty()?0:4);
        if(x+lengths[i]>room) break;
        if(join) band.back().right=false;
        band.push_back({i,x,!join,true});
        bandWidth=x+lengths[i];
        shown|=1u<<i;
    }
    limited=shown!=prefs.mask;
}
int metricAt(int pixel) {
    for(auto s:band) if(pixel>=MulDiv(s.x,dpi,96) && pixel<MulDiv(s.x+lengths[s.id],dpi,96)) return s.id;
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
            (i==2 && sample.cpu>=90)||(i==3 && sample.memory>=88),s.left,s.right,net);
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
    int w=MulDiv(miniW,dpi,96),h=MulDiv(miniH,dpi,96);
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
    if (!bar || !IsWindowVisible(bar) || fullScreen(bar)) return hide();
    HWND anchor=FindWindowExW(bar,nullptr,L"ArgusTaskbarMonitor",nullptr);
    if (!anchor || !IsWindowVisible(anchor)) anchor=FindWindowExW(bar,nullptr,L"TrayNotifyWnd",nullptr);
    RECT bounds{}, edge{};
    if (!anchor || !GetWindowRect(bar,&bounds) || !GetWindowRect(anchor,&edge)) return hide();
    int gap=MulDiv(4,dpi,96);
    int room=edge.left-gap-(bounds.left+bounds.right)/2;
    auto old=shown;
    chooseMetrics(MulDiv(room,96,dpi));
    if(!shown) return hide();
    int w=MulDiv(bandWidth,dpi,96),h=MulDiv(Capsules::height,dpi,96);
    int x=edge.left-w-MulDiv(4,dpi,96),y=(bounds.top+bounds.bottom-h)/2;
    if (bounds.bottom-bounds.top<h || bounds.right-bounds.left<900 ||
        x<bounds.left+(bounds.right-bounds.left)/2 || y<bounds.top) return hide();
    RECT r{};
    if (old!=shown || !IsWindowVisible(strip) || !GetWindowRect(strip,&r) || r.left!=x || r.top!=y ||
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
        nextScan=GetTickCount64()+30000;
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
    SetWindowPos(panel,HWND_TOPMOST,m.rcWork.right-w-12,m.rcWork.bottom-h-12,w,h,SWP_SHOWWINDOW);
    SetForegroundWindow(panel);
    refreshInventory();
}
void launch(const wstring& path) {
    if (path.empty() || INT_PTR(ShellExecuteW(panel,L"open",path.c_str(),nullptr,nullptr,SW_SHOW))<=32)
        MessageBoxW(panel,tr(L"Could not open the application.",L"Не удалось открыть приложение."),
                    L"WSL Pulse",MB_OK|MB_ICONWARNING);
}
void startOperation(int id) {
    if(!profile || operation.valid() || id<StartProfile || id>Status) return;
    if(id!=Status) {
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
void command(int id) {
    if(!id) return;
    if(id==Close) {ShowWindow(panel,SW_HIDE);return;}
    if(id==Exit && !operation.valid()) {DestroyWindow(panel);return;}
    if(id==SystemMonitor) launch(systemFile(L"resmon.exe"));
    if(id==NetworkSettings) launch(L"ms-settings:network-status");
    if(id==Grouped) {grouped=!grouped;offset=0;}
    if(id==SortCpu || id==SortRam) {sortCpu=id==SortCpu;offset=0;}
    if(id==Pause) {paused=!paused;if(!paused) processes={};}
    if(id==Tasks) launch(systemFile(L"Taskmgr.exe"));
    if(id==Refresh) refreshInventory();
    if(id==Controls && !profile) {if(hasController()) launch(controllerPath);return;}
    if(id==Settings) editing=-1;
    if(id>=Edit && id<Edit+7) {editing=id-Edit;id=Settings;}
    if(id==Open || id==Resources || id==Settings || id==Controls || (id>=StartProfile && id<=Status)) {
        page=id>=StartProfile && id<=Status?Controls:id;
        if(!IsWindowVisible(panel)) present();
        if(page==Resources) prime(); else paused=false;
        if(page==Controls) startOperation(id==Controls?Status:id);
        if(page==Open) refreshInventory();
    }
    if(id==Language) {russian=!russian;remember(L"Russian",russian);}
    if(id==Widget || id==Reset) {
        widget=id==Reset || !widget;
        if(widget) SetTimer(panel,3,200,nullptr); else KillTimer(panel,3);
        remember(L"Widget",widget);
    }
    if(id==Reset) {prefs={};prefs.defaults(hasController());}
    if(editing>=0 && page==Settings) {
        auto& d=prefs.details[editing];
        if(id>=Group && id<Group+4) d.group=id-Group;
        if(id==Enabled) d.enabled=!d.enabled;
        if(id==ResetOne) {
            Preferences factory;factory.defaults(hasController());
            d=factory.details[editing];
        }
        if(id>=BackBlock && id<ForwardBlock+2) {
            int row=(id-BackBlock)%2;
            auto& block=d.blocks[row];
            do {block=(block+(id>=ForwardBlock?1:BlockCount-1))%BlockCount;}
            while(block==d.blocks[1-row]);
        }
    }
    if(id==Preview) prefs.preview=!prefs.preview;
    if(id>=Toggle && id<Toggle+7) prefs.toggle(id-Toggle);
    if(id>Up && id<Up+7) std::swap(prefs.order[id-Up],prefs.order[id-Up-1]);
    if(id>=Down && id<Down+6) std::swap(prefs.order[id-Down],prefs.order[id-Down+1]);
    if((id>=Previous && id<Previous+3)||(id>=Next && id<Next+3)) {
        auto& a=(editing>=0?prefs.details[editing].buttons:prefs.buttons)[id%10];
        int i=int(std::find(choices.begin(),choices.end(),a)-choices.begin());
        int n=int(choices.size());
        do {
            i=(i+(id>=Next?1:n-1))%n;
            a=choices[i];
        } while(!allowed(a,hasController(),profile));
    }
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
    AppendMenuW(m,MF_STRING,5,tr(L"Refresh WSL",L"Обновить WSL"));
    AppendMenuW(m,MF_STRING|(widget?MF_CHECKED:0),2,tr(L"Taskbar widget",L"Виджет на панели задач"));
    AppendMenuW(m,MF_STRING,Settings,tr(L"Customize widget",L"Настроить виджет"));
    AppendMenuW(m,MF_STRING,1,tr(L"Task Manager",L"Диспетчер задач"));
    if (hasController()) AppendMenuW(m,MF_STRING,3,tr(L"Open controls",L"Управление WSL"));
    AppendMenuW(m,MF_STRING,7,russian?L"English":L"Русский");
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    AppendMenuW(m,operation.valid()?MF_GRAYED:MF_STRING,6,tr(L"Exit monitor",L"Закрыть монитор"));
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
            int i=metricAt(short(LOWORD(lp)));
            if(i<0) return 0;
            if(!stripHot || i!=current) {
                TRACKMOUSEEVENT tracking{sizeof(tracking),TME_LEAVE,strip,0};
                TrackMouseEvent(&tracking);
                current=i;stripHot=true;drawStrip();
                KillTimer(strip,5);
                if(prefs.preview && prefs.details[i].enabled) {
                    if(IsWindowVisible(mini)) preview();
                    else SetTimer(strip,4,270,nullptr);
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
            page=Open;present();
            return 0;
        case WM_RBUTTONUP: menu();return 0;
        }
        return DefWindowProcW(hwnd,msg,wp,lp);
    }
    if(hwnd!=panel && hwnd!=mini) return DefWindowProcW(hwnd,msg,wp,lp);
    if(msg==WM_PAINT) {paint(hwnd);return 0;}
    if(msg==WM_ERASEBKGND) return 1;
    auto& ui=hwnd==mini?miniUI:mainUI;
    if(msg==WM_MOUSEMOVE) {
        TRACKMOUSEEVENT tracking{sizeof(tracking),TME_LEAVE,hwnd,0};
        TrackMouseEvent(&tracking);
        int h=ui.hit(lp);
        if(h!=ui.hot) {ui.hot=h;InvalidateRect(hwnd,nullptr,FALSE);}
        SetCursor(LoadCursorW(nullptr,h>=0?IDC_HAND:IDC_ARROW));return 0;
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
    if (taskbarCreated && msg==taskbarCreated) {tooltip(NIM_ADD);return 0;}
    switch (msg) {
    case showPanel: present();return 0;
    case WM_TIMER:
        if (wp==1) tick();
        if (wp==2 && scanning.valid() &&
            scanning.wait_for(std::chrono::milliseconds(0))==std::future_status::ready) {
            inventory=scanning.get();checked=true;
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
    case WM_KEYDOWN:
        if (wp==VK_ESCAPE) ShowWindow(panel,SW_HIDE);
        if (wp==VK_F5) refreshInventory();
        if (wp==VK_APPS) menu();
        return 0;
    case WM_CLOSE: ShowWindow(panel,SW_HIDE);return 0;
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
    tooltip(NIM_ADD);
    tick();
    SetTimer(panel,1,2000,nullptr);SetTimer(panel,2,500,nullptr);
    prefs.read(hasController(),profile);
    russian=setting(L"Russian",russian)!=0;
    bool host=wcsstr(options,L"--host")!=nullptr;
    if(host) prefs.mask|=15;
    widget=host || setting(L"Widget",wcsstr(options,L"--widget")!=nullptr)!=0;
    if(widget) {SetTimer(panel,3,200,nullptr);locateStrip();}
    if (!wcsstr(options,L"--tray")) present();
    MSG msg{};
    while (GetMessageW(&msg,nullptr,0,0)>0) {TranslateMessage(&msg);DispatchMessageW(&msg);}
    return 0;
}
