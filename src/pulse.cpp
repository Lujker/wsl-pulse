#include "metrics.hpp"
#include "capsules.hpp"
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
constexpr COLORREF navy=RGB(19,31,49), paper=RGB(243,246,250), white=RGB(255,255,255),
    muted=RGB(79,98,123), blue=RGB(35,97,209), mint=RGB(40,219,174), teal=RGB(0,125,106),
    orange=RGB(193,83,10), faint=RGB(222,229,238);
constexpr int width=444, height=534;
constexpr int rows=4;
HWND panel{}, strip{};
UINT taskbarCreated{};
NOTIFYICONDATAW tray{};
Monitor monitor;
Sample sample;
Inventory inventory;
std::future<Inventory> scanning;
std::deque<Sample> history;
bool russian = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_RUSSIAN;
bool widget=false, checked=false, showHost=false;
int scroll=0, hover=-1;
int dpi=96;
ULONGLONG nextScan=0;
wstring controllerPath;

const wchar_t* tr(const wchar_t* en, const wchar_t* ru) { return russian ? ru : en; }
wstring percent(int n) { return n<0? L"—" : to_wstring(n)+L"%"; }
wstring gb(Number n) { return std::format(L"{:.1f}",double(n)/1073741824.)+tr(L" GiB",L" ГиБ"); }
wstring speed(Number n) {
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
    return !controllerPath.empty() && GetFileAttributesW(controllerPath.c_str())!=INVALID_FILE_ATTRIBUTES;
}
void paintPanel(const Canvas& c) {
    c.box(0,0,width,height,paper);
    c.box(0,0,width,66,navy);
    for (int i=0;i<5;i++){
        int h=std::array{8,16,30,18,10}[i];
        c.box(22+6*i,33-h/2,4,h,mint,2);
    }
    c.text(64,7,210,31,L"WSL Pulse",22,white,true);
    c.text(65,35,230,20,tr(L"Windows  /  Live monitor",L"Windows  /  Мониторинг"),13,RGB(185,202,224));
    c.text(281,17,103,30,state(),15,inventory.known?mint:white,true,DT_RIGHT);
    c.text(396,13,39,39,L"×",24,white,false,DT_CENTER);
    for (int i=0;i<2;++i) {
        int x=16+i*212;
        c.box(x,80,200,112,white,10);
        c.text(x+14,88,84,20,i?tr(L"MEMORY",L"ПАМЯТЬ"):L"CPU",12,muted,true);
        c.text(x+100,85,86,30,percent(i?sample.memory:sample.cpu),21,navy,true,DT_RIGHT);
        c.graph(x+14,118,171,37,!i,i?teal:blue);
        auto sub=i?(sample.total?gb(sample.available)+tr(L" free",L" свободно"):L"—"):
            tr(L"Last 2 minutes",L"Последние 2 минуты");
        c.text(x+14,160,177,25,sub,13,muted);
    }
    c.box(16,202,412,49,white,9);
    c.text(30,209,75,32,tr(L"Network",L"Сеть"),14,navy,true);
    c.text(112,209,144,32,L"↓  "+(sample.network?speed(sample.network->down):L"—"),15,teal,true);
    c.text(267,209,150,32,L"↑  "+(sample.network?speed(sample.network->up):L"—"),15,blue,true);
    c.box(16,261,412,150,white,10);
    c.text(30,265,215,30,tr(L"Distributions",L"Дистрибутивы"),15,navy,true);
    c.text(246,265,167,30,L"Vmmem  "+vmText(),14,muted,true,DT_RIGHT);
    if (!checked || !inventory.known || inventory.entries.empty()) {
        auto msg=!checked?tr(L"Checking WSL…",L"Проверяю WSL…"):
            !inventory.known?tr(L"WSL status unavailable",L"Статус WSL недоступен"):
            tr(L"No distributions",L"Нет дистрибутивов");
        c.text(30,304,365,45,msg,15,muted);
    }
    for (int i=0;i<rows && i+scroll<int(inventory.entries.size());++i) {
        auto& d=inventory.entries[i+scroll]; int y=296+i*27;
        c.box(31,y+10,7,7,d.running?teal:RGB(160,172,190),4);
        c.text(48,y,251,26,d.name,14,navy);
        c.text(300,y,110,26,d.running?tr(L"Running",L"Работает"):tr(L"Stopped",L"Остановлен"),
               13,d.running?teal:muted,true,DT_RIGHT);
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
    c.text(20,417,408,32,msg,14,a==Advice::Normal?teal:a==Advice::Unknown?muted:orange,true);
    for (int i=0;i<3;i++) {
        int x=16+i*140;
        c.box(x,456,132,39,i==0?blue:hover==i?faint:white,7);
        auto label=i==0?tr(L"Task Manager",L"Диспетчер"):
            i==1?(widget?tr(L"Hide widget",L"Скрыть виджет"):tr(L"Show widget",L"Виджет")):
            hasController()?tr(L"Controls",L"Управление"):tr(L"Refresh WSL",L"Обновить WSL");
        c.text(x+3,456,126,39,label,14,i==0?white:blue,true,DT_CENTER);
    }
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
    paintPanel(c);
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
void drawStrip() {
    if (!widget) return;
    using Gdiplus::Color;
    Capsules art(dpi,showHost,stripHot);
    auto count=!checked?L"…":!inventory.known?L"?":
        to_wstring(inventory.count())+L"/"+to_wstring(inventory.entries.size());
    auto status=!inventory.known?Color(255,176,50):
        inventory.count()?Color(41,219,177):Color(151,168,190);
    art.pill(0,72,status,L"WSL",count);
    art.pill(76,96,Color(98,181,255),L"VM",vmText());
    if (showHost) {
        art.pill(176,76,Color(45,205,238),L"CPU",percent(sample.cpu),sample.cpu>=90);
        art.pill(256,84,Color(156,130,247),L"RAM",percent(sample.memory),sample.memory>=88);
    }
    art.display(strip);
}

// Read geometry only. The optional strip never resizes or subclasses Explorer.
void locateStrip() {
    auto hide=[] {if (IsWindowVisible(strip)) ShowWindow(strip,SW_HIDE);};
    if (!widget) return hide();
    HWND bar=FindWindowW(L"Shell_TrayWnd",nullptr);
    if (!bar || !IsWindowVisible(bar) || fullScreen(bar)) return hide();
    HWND anchor=FindWindowExW(bar,nullptr,L"ArgusTaskbarMonitor",nullptr);
    if (!anchor || !IsWindowVisible(anchor)) anchor=FindWindowExW(bar,nullptr,L"TrayNotifyWnd",nullptr);
    RECT bounds{}, edge{};
    if (!anchor || !GetWindowRect(bar,&bounds) || !GetWindowRect(anchor,&edge)) return hide();
    int w=MulDiv(Capsules::width(showHost),dpi,96),h=MulDiv(Capsules::height,dpi,96);
    int x=edge.left-w-MulDiv(4,dpi,96),y=(bounds.top+bounds.bottom-h)/2;
    if (bounds.bottom-bounds.top<h || bounds.right-bounds.left<900 ||
        x<bounds.left+(bounds.right-bounds.left)/2 || y<bounds.top) return hide();
    RECT r{};
    if (!IsWindowVisible(strip) || !GetWindowRect(strip,&r) || r.left!=x || r.top!=y ||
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
    sample=monitor.read();
    history.push_back(sample);
    if (history.size()>60) history.pop_front();
    if (GetTickCount64()>=nextScan) refreshInventory();
    tooltip(NIM_MODIFY);
    if (IsWindowVisible(panel)) InvalidateRect(panel,nullptr,FALSE);
    drawStrip();
}
void present() {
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
void command(int id) {
    if (id==1) launch(systemFile(L"Taskmgr.exe"));
    if (id==2) {
        widget=!widget;
        if (widget) SetTimer(panel,3,200,nullptr); else KillTimer(panel,3);
        locateStrip();InvalidateRect(panel,nullptr,FALSE);
    }
    if (id==3 && hasController()) launch(controllerPath);
    else if (id==3 || id==5) refreshInventory();
    if (id==4) present();
    if (id==6) DestroyWindow(panel);
    if (id==7) {russian=!russian;InvalidateRect(panel,nullptr,FALSE);drawStrip();}
    if (id==8) {
        showHost=!showHost;
        if (!widget) command(2);
        locateStrip();drawStrip();
    }
}
void menu() {
    auto m=CreatePopupMenu();
    AppendMenuW(m,MF_STRING,4,tr(L"Open WSL Pulse",L"Открыть WSL Pulse"));
    AppendMenuW(m,MF_STRING,5,tr(L"Refresh WSL",L"Обновить WSL"));
    AppendMenuW(m,MF_STRING|(widget?MF_CHECKED:0),2,tr(L"Taskbar widget",L"Виджет на панели задач"));
    AppendMenuW(m,MF_STRING|(showHost?MF_CHECKED:0),8,tr(L"CPU and RAM on widget",L"CPU и ОЗУ на виджете"));
    AppendMenuW(m,MF_STRING,1,tr(L"Task Manager",L"Диспетчер задач"));
    if (hasController()) AppendMenuW(m,MF_STRING,3,tr(L"Open controls",L"Управление WSL"));
    AppendMenuW(m,MF_STRING,7,russian?L"English":L"Русский");
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    AppendMenuW(m,MF_STRING,6,tr(L"Exit monitor",L"Закрыть монитор"));
    POINT p{};GetCursorPos(&p);SetForegroundWindow(panel);
    int selected=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,panel,nullptr);
    DestroyMenu(m);PostMessageW(panel,WM_NULL,0,0);command(selected);
}
int hit(LPARAM pos) {
    int x=MulDiv(short(LOWORD(pos)),96,dpi), y=MulDiv(short(HIWORD(pos)),96,dpi);
    if (x>=392 && y<63) return 3;
    if (y>=456 && y<=495 && x>=16 && x<428 && (x-16)%140<132) return (x-16)/140;
    return -1;
}

LRESULT CALLBACK procedure(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    if (hwnd==strip) {
        switch (msg) {
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_SETCURSOR: SetCursor(LoadCursorW(nullptr,IDC_HAND));return TRUE;
        case WM_MOUSEMOVE:
            if (!stripHot) {
                TRACKMOUSEEVENT tracking{sizeof(tracking),TME_LEAVE,strip,0};
                TrackMouseEvent(&tracking);
                stripHot=true;drawStrip();
            }
            return 0;
        case WM_MOUSELEAVE: stripHot=false;drawStrip();return 0;
        case WM_LBUTTONUP:
            if (IsWindowVisible(panel)) ShowWindow(panel,SW_HIDE);
            else present();
            return 0;
        case WM_RBUTTONUP: menu();return 0;
        }
        return DefWindowProcW(hwnd,msg,wp,lp);
    }
    if (msg==WM_PAINT) { paint(hwnd);return 0; }
    if (msg==WM_ERASEBKGND) return 1;
    if (hwnd!=panel) return DefWindowProcW(hwnd,msg,wp,lp);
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
        if (wp==3) locateStrip();
        return 0;
    case callback:
        if (lp==WM_LBUTTONUP) present();
        if (lp==WM_RBUTTONUP) menu();
        return 0;
    case WM_RBUTTONUP: menu();return 0;
    case WM_MOUSEWHEEL:
        scroll=std::clamp(scroll-(GET_WHEEL_DELTA_WPARAM(wp)>0?1:-1),0,
                          std::max(0,int(inventory.entries.size())-rows));
        InvalidateRect(hwnd,nullptr,FALSE);return 0;
    case WM_MOUSEMOVE: {
        int h=hit(lp);
        if (h!=hover) {hover=h;InvalidateRect(hwnd,nullptr,FALSE);}
        SetCursor(LoadCursorW(nullptr,h>=0?IDC_HAND:IDC_ARROW));return 0;
    }
    case WM_LBUTTONUP: {
        int h=hit(lp);
        if (h==3) ShowWindow(panel,SW_HIDE);
        else if (h>=0) command(h+1);
        return 0;
    }
    case WM_LBUTTONDOWN:
        if (hit(lp)<0 && HIWORD(lp)<MulDiv(64,dpi,96)) {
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
        DestroyWindow(strip);PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}
} // namespace

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR options,int) {
    SetProcessDPIAware();
    Handle lock(CreateMutexW(nullptr,FALSE,L"Local\\WslPulseDesktop"));
    if (GetLastError()==ERROR_ALREADY_EXISTS) {
        if (auto existing=FindWindowW(panelClass,nullptr)) PostMessageW(existing,showPanel,0,0);
        return 0;
    }
    GraphicsSession graphics;
    dpi=int(GetDpiForSystem());
    PWSTR local{};
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&local))) {
        controllerPath=wstring(local)+L"\\WSL Pulse\\Controller.lnk";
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
    if (!panel || !strip) return 1;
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
    showHost=wcsstr(options,L"--host")!=nullptr;
    if (wcsstr(options,L"--widget") || showHost) command(2);
    if (!wcsstr(options,L"--tray")) present();
    MSG msg{};
    while (GetMessageW(&msg,nullptr,0,0)>0) {TranslateMessage(&msg);DispatchMessageW(&msg);}
    return 0;
}
