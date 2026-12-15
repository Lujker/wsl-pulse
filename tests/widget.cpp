// Exercise our own window procedure off screen, without interacting with Explorer.
#include "../src/pulse.cpp"
#include <cassert>
#include <iostream>

int main() {
    GraphicsSession graphics;
    assert(graphics.token);
    WNDCLASSW cls{};
    cls.hInstance=GetModuleHandleW(nullptr);
    cls.lpfnWndProc=procedure;
    cls.lpszClassName=L"PulseTestOnly";
    assert(RegisterClassW(&cls));
    strip=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,
        cls.lpszClassName,L"",WS_POPUP,-20000,-20000,1,1,nullptr,nullptr,cls.hInstance,nullptr);
    mini=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,
        cls.lpszClassName,L"",WS_POPUP,-20000,-20000,1,1,nullptr,nullptr,cls.hInstance,nullptr);
    assert(strip && mini);
    Unit demo;demo.user=true;demo.name=L"example.service";
    Plan routine{{demo,Change::Start}};
    assert(safeForLogin(routine));
    assert(!safeForLogin({{demo,Change::Stop}}));
    Unit system=demo;system.user=false;
    assert(!safeForLogin({{system,Change::Start}}));
    assert(!safeForLogin({}));
    assert(sameWindowsPath(L"System32\\wsl.exe",L"system32\\WSL.EXE"));
    assert(!sameWindowsPath(L"elsewhere\\wsl.exe",L"System32\\wsl.exe"));
    assert(!sameWindowsPath(L"",L""));
    assert(recentSample(910000000,10000000));
    assert(!recentSample(910000001,10000000) && !recentSample(1,2) && !recentSample(1,0));
    Policy personal;
    personal.name=L"Demo";personal.login=true;personal.services=routine;
    auto restored=Policy::decode(personal.name,personal.encode());
    assert(restored.valid() && restored.login && !restored.keep && restored.services.size()==1);
    Policy mixed=personal;
    Unit timer;timer.name=L"check.timer";timer.user=true;
    mixed.services.push_back({timer,Change::Start});
    mixed.services.push_back({system,Change::Start,true});
    for(int i=0;i<8;i++) {
        Unit more;more.user=true;more.name=L"extra"+std::to_wstring(i)+L".service";
        mixed.services.push_back({more,Change::Start,true});
    }
    assert(mixed.valid() && Policy::decode(mixed.name,mixed.encode()).encode()==mixed.encode());
    assert(parsePlan(serialize(mixed.services)).empty());
    auto missing=missingSteps(mixed.services,{{timer.id(),L"active"},{demo.id(),L"activating"}});
    assert(missing.size()==9 && missing.front().unit.id()==system.id());
    assert(parsePlan(L"3system/unsafe@.timer",true).empty());
    assert(parsePlan(L"2user/extra.timer",true).empty());
    assert(parsePlan(L"0system/foo.timer\n0system/foo.timer",true).empty());
    mixed.services.push_back({timer,Change::Start});
    assert(!mixed.valid());
    auto malformed=personal.encode()+L"1user/extra.service\n";
    assert(!Policy::decode(personal.name,malformed).active());
    personal.recover=true;assert(!personal.valid());
    personal.keep=true;assert(personal.valid());
    personal.link=L"External task";assert(!personal.valid());
    assert(!eligible(L"docker-desktop") && !eligible(L"-d") && !bootName(L"a&b"));
    assert(directTarget(L"--distribution Demo --exec uname")==L"Demo");
    assert(directTarget(L"--exec ls -d Demo").empty());
    assert(Runtime::retrySeconds(0)==15 && Runtime::retrySeconds(10)==240);
    auto copy=parsePlan(serialize(routine));
    assert(copy.size()==1 && copy.front().unit.id()==demo.id() && copy.front().action==Change::Start);
    assert(parsePlan(L"1user/example.service\n0user/example.service").empty());
    assert(parsePlan(L"1system/-other.service").empty() && parsePlan(L"0user/template@.service").empty());
    assert(parsePlan(L"1user/one.service two.service").empty());
    assert(counter(L"1024")==1024 && !counter(L"18446744073709551615") && !counter(L"[not set]"));
    Reading first,second;
    first.ok=second.ok=true;first.stamp=500;second.stamp=1500;
    first.cpuNs=100;second.cpuNs=1250000100;
    second.compare(first);assert(second.load==125);
    second.load=-1;second.invocation=L"changed";second.compare(first);assert(second.load<0);
    Preferences p;
    p.toggle(1);p.toggle(0);
    assert(p.mask==1);
    std::swap(p.order[0],p.order[5]);
    prefs.restore(0,0);
    assert(prefs.mask==3 && prefs.order[0]==0);
    prefs.restore(127,p.packed());
    assert(prefs.order==p.order);
    chooseMetrics(100);
    assert(limited && shown==48 && bandWidth==64);
    Buttons b{Tasks,Tasks,Tasks};
    decode(b,encode({Empty,Resources,StartProfile}),false,false);
    assert(b[0]==Empty && b[1]==Resources && b[2]==Tasks);
    Processes mock;
    mock.items={{L"A",1,1,100,2.0},{L"B",2,1,300,1.0},{L"A",3,1,150,4.0}};
    assert(mock.ranked(false,false).size()==3);
    auto top=mock.ranked(true,true);
    assert(top.size()==2 && top[0].count==2 && top[0].cpu==6.0 && top[0].ram==250);
    assert(mock.ranked(true,false).front().name==L"B");
    assert(compactSpeed(1024)==L"1.0K/s");
    prefs={};
    prefs.restore(127,0x5463210);
    assert(prefs.mask==63 && prefs.order[5]==5 && prefs.order[6]==6);
    prefs.move(0,4);assert(prefs.order[4]==0 && prefs.order[0]==1);
    prefs.move(4,0);assert(prefs.order[0]==0 && prefs.order[4]==4);
    Catalog fixture;
    mergeUnits(fixture,true,std::vector<std::wstring>{L"demo.service loaded active running Demo"},
        std::vector<std::wstring>{L"demo.service enabled enabled",L"other.service disabled enabled"});
    mergeUnits(fixture,false,std::vector<std::wstring>{L"demo.service loaded failed failed Demo"},std::nullopt);
    assert(fixture.units.size()==3 && fixture.units[0].id()!=fixture.units[2].id());
    assert(fixture.units[0].startup==L"enabled" && fixture.units[2].active==L"failed");
    assert(!validMachine(L"--help") && !validMachine(L"test\"") && !validMachine(L"Demo Linux") && validMachine(L"Demo-Linux"));
    chooseMetrics(1024);
    assert(band.size()==6 && band[4].id==4 && band[5].id==5);
    assert(metricAt(band[4].x,5)==4 && metricAt(band[4].x,19)==5 && bandWidth==400);
    prefs.details[4].group=0;
    chooseMetrics(1024);
    assert(band[4].right && band[5].left);
    prefs={};
    widget=true;
    checked=true;
    inventory={true,{{L"Demo",true},{L"Other",false}}};
    sample.vm=Number(3)*1024*1024*1024;
    for (int density:{96,144,192}) {
        dpi=density;
        for (bool expanded:{false,true}) {
            compact=!expanded;
            prefs.mask=expanded?15:3;
            chooseMetrics(1024);
            assert(!limited && bandWidth==(expanded?332:168));
            drawStrip();
            ShowWindow(strip,SW_SHOWNOACTIVATE);
            RECT before{},after{};
            GetWindowRect(strip,&before);
            assert(before.right-before.left==MulDiv(expanded?332:168,dpi,96));
            assert(before.bottom-before.top==MulDiv(Capsules::height,dpi,96));
            assert(SendMessageW(strip,WM_MOUSEACTIVATE,0,0)==MA_NOACTIVATE);
            SendMessageW(strip,WM_MOUSEMOVE,0,MAKELPARAM(12,12));
            assert(stripHot && IsWindowVisible(strip));
            preview();
            assert(IsWindowVisible(mini));
            RECT cardBounds{};
            GetWindowRect(mini,&cardBounds);
            assert(cardBounds.right-cardBounds.left==MulDiv(compact?264:367,dpi,96));
            assert(cardBounds.bottom-cardBounds.top==MulDiv(compact?120:289,dpi,96));
            assert(SendMessageW(mini,WM_MOUSEACTIVATE,0,0)==MA_NOACTIVATE);
            UpdateWindow(mini);
            assert(miniUI.hit(MAKELPARAM(24*dpi/96,(compact?96:259)*dpi/96))==Machines);
            SendMessageW(strip,WM_MOUSEMOVE,0,MAKELPARAM(90*dpi/96,12));
            UpdateWindow(mini);
            assert(current==1 && miniUI.hit(MAKELPARAM(24*dpi/96,(compact?96:259)*dpi/96))==Resources);
            SendMessageW(strip,WM_MOUSELEAVE,0,0);
            assert(!stripHot && IsWindowVisible(strip));
            assert(IsWindowVisible(mini));
            dismiss();
            assert(!IsWindowVisible(mini));
            GetWindowRect(strip,&after);
            assert(EqualRect(&before,&after));
        }
    }
    DestroyWindow(mini);
    DestroyWindow(strip);
    std::cout << "Widget hover and DPI tests passed\n";
}
