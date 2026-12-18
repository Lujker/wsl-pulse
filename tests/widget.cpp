// Exercise our own window procedure off screen, without interacting with Explorer.
#define PULSE_TEST
#include "../src/pulse.cpp"
#include <cassert>
#include <iostream>

void graphicsTests(){
    using desk::equipment::graphics;
    DXGI_ADAPTER_DESC1 xe{};
    wcscpy_s(xe.Description,L"Intel(R) Iris(R) Xe Graphics");
    xe.DedicatedVideoMemory=128ull*1024*1024;
    xe.AdapterLuid.LowPart=42;
    auto software=xe;software.Flags=DXGI_ADAPTER_FLAG_SOFTWARE;
    auto one=graphics({software,xe,xe});
    assert(one.size()==1&&one[0]["gib"]==0.125&&one[0].size()==2);
    auto second=xe;second.AdapterLuid.HighPart=1;
    assert(graphics({xe,second,xe}).size()==2);
    assert(graphics({xe}).size()==1); // new scan
    xe.AdapterLuid={};
    assert(graphics({xe,xe}).size()==2); // no evidence of shared identity
    assert(graphics({software}).empty()&&graphics({}).empty());
}

void ruleTests(){
    using namespace dashboard;
    J r={{"name","Watch"},{"machine","Demo"},{"t",2},{"c",3},{"a",1},{"next",-1},{"on",true},{"limit",88},{"script",0},{"unit","user/example.timer"}};
    assert(validRule(r));
    Event e;
    assert(!eventMatches(r,e,false,false,true,false,30,1,"12:00",1000));
    assert(eventMatches(r,e,false,false,true,false,30,0,"12:01",5000));
    assert(!eventMatches(r,e,false,false,true,false,30,0,"12:02",70000));
    r["unit"]="system/--help.service";assert(!validRule(r));
    r["unit"]="system/ok.service";r["t"]=1;r["time"]="09:25";r["c"]=0;
    assert(validRule(r));
    assert(eventMatches(r,e,false,false,true,false,30,0,"09:25",120000));
    assert(!eventMatches(r,e,false,false,true,false,30,0,"09:25",190000));
    r["time"]="99:99";assert(!validRule(r));
    r["t"]=0;r["a"]=3;r["app"]="not-an-absolute-path.exe";assert(!validRule(r));
    r["windows"]=true;r["machine"]="";r["unit"]="Mock";r["a"]=1;
    assert(validRule(r));r["a"]=6;assert(!validRule(r));
    r["a"]=1;r["unit"]="system/ok.service";assert(!validRule(r));
    assert(!validEntry({{"path","example.exe"},{"on",true},{"delay",30}}));
    J gpu;
    gpuReading(gpu,63,29);assert(gpu["gpu"]==63);
    gpuReading(gpu,10,53.5);assert(gpu["gpu"]==53.5);
    gpu=J::object();gpuReading(gpu,-1,-1);assert(!gpu.contains("gpu"));
    gpuReading(gpu,-1,100.02);assert(gpu["gpu"]==100);
    auto file=systemFile(L"notepad.exe");
    assert(executableOf(L"\""+file+L"\" --test")==file);
    assert(executableOf(L"\\\\host\\share\\test.exe").empty());
    auto encoded=wstring(L"7 15\n\n0user/demo.service\n3system/other.timer\n");
    auto migrated=Policy::decode(L"Demo",encoded);
    assert(migrated.encode()==encoded&&migrated.services.size()==2&&migrated.recover&&migrated.keep);
}
int liveDashboard(){
    Apartment com;GraphicsSession graphics;
    inventory=inspect();
    for(auto& d:inventory.entries)if(eligible(d.name))runtimes[d.name].config=Policy::read(d.name);
    russian=setting(L"Russian",0)!=0;
    desk::rules=dashboard::J::array();
    desk::primary.persistView=false; // smoke navigation must not overwrite Desktop.v1
    if(!desk::show(1))return 2;
    ShowWindow(desk::window,SW_HIDE);
    auto original=desk::window;
    RECT outer{},client{};
    GetWindowRect(original,&outer);GetClientRect(original,&client);
    assert(outer.right-outer.left==client.right&&outer.bottom-outer.top==client.bottom);
    assert(SendMessageW(original,WM_NCHITTEST,0,MAKELPARAM(outer.left+1,outer.top+1))==HTTOPLEFT);
    assert(SendMessageW(original,WM_NCHITTEST,0,MAKELPARAM(outer.right-2,outer.bottom-2))==HTBOTTOMRIGHT);
    COLORREF border{};
    if(SUCCEEDED(DwmGetWindowAttribute(original,34,&border,sizeof(border))))assert(border==0xfffffffe);
    std::cout<<"Frameless client bounds and resize corners passed"<<std::endl;
    auto start=GetTickCount64();bool got=false,ok=false,asked=false,filtered=false;
    while(!got&&GetTickCount64()-start<30000){
        MSG msg{};
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}
        if(desk::failed)return 3;
        desk::poll();
        // A virtualized first screen can contain only WSL rows. Filter transiently
        // without changing user preferences, then verify real Windows icon decoding.
        if(!filtered&&desk::ready&&desk::web&&GetTickCount64()-start>10000){
            filtered=true;
            desk::web->ExecuteScript(L"(()=>{const q=document.querySelector('input[type=search]');if(q){q.value='Windows';q.dispatchEvent(new Event('input',{bubbles:true}))}})()",nullptr);
        }
        if(!asked&&desk::web&&GetTickCount64()-start>14000){
            std::cout<<"ready="<<desk::ready<<" scan="<<desk::linuxScan.valid()<<" web="<<bool(desk::web)<<" view="<<desk::view<<std::endl;
            asked=true;
            desk::web->ExecuteScript(L"['.metric','[data-row]','.spark','.nav .ib','[data-row^=l]','.proc img'].map(q=>document.querySelectorAll(q).length).concat([document.querySelector('.proc img')?.naturalWidth,getComputedStyle(document.querySelector('.top')).backgroundColor,document.querySelectorAll('.metric .spark').length])",
                Microsoft::WRL::Callback<ICoreWebView2ExecuteScriptCompletedHandler>([&](HRESULT code,LPCWSTR json)->HRESULT{
                    got=true;std::wcout<<L"Dashboard [charts,rows,sparks,controls,linux,icons] "<<(json?json:L"null")<<std::endl;
                    if(SUCCEEDED(code)&&json){
                        auto counts=dashboard::J::parse(dashboard::utf(json),nullptr,false);
                        ok=counts.is_array()&&counts.size()>=9&&counts[0]==5&&counts[1]>0&&counts[2]>=3&&counts[3]==14&&counts[5]>0&&counts[6]>=32&&counts[7]=="rgb(30, 30, 31)";
                    }
                    return S_OK;
                }).Get());
        }
        Sleep(25);
    }
    std::cout<<"complete ready="<<desk::ready<<" callback="<<got<<" asked="<<asked<<std::endl;
    if(!ok||!desk::web)return 4;
    // The test child exits naturally while the journal is open. Do not send
    // process-control commands or rely on other programs starting/stopping.
    desk::web->ExecuteScript(LR"(document.querySelector('[data-a="peOpen"]').click())",nullptr);
    wchar_t file[MAX_PATH]{};GetModuleFileNameW(nullptr,file,MAX_PATH);
    wstring command=L"widget.exe --event-child";
    STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
    if(!CreateProcessW(file,command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi))return 8;
    CloseHandle(pi.hThread);Handle child(pi.hProcess);
    desk::interval=1;desk::nextMetrics=0;
    auto script=wstring(LR"((()=>{const q=document.querySelector('#peQuery');if(!q)return false;
      const pid=')")+to_wstring(pi.dwProcessId)+LR"(';if(q.value!==pid){q.value=pid;q.dispatchEvent(new Event('input',{bubbles:true}))}
      return ['start','exit'].every(kind=>Array.from(document.querySelectorAll('#peRows .'+kind)).some(el=>el.children[3].textContent===pid))})())";
    auto liveEvents=std::make_shared<bool>(false);
    auto until=GetTickCount64()+22000;
    while(!*liveEvents&&GetTickCount64()<until){
        MSG message{};
        while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){TranslateMessage(&message);DispatchMessageW(&message);}
        desk::poll();
        desk::web->ExecuteScript(script.c_str(),Microsoft::WRL::Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
            [liveEvents](HRESULT code,LPCWSTR json)->HRESULT{
                if(SUCCEEDED(code)&&json&&wstring(json)==L"true")*liveEvents=true;
                return S_OK;
            }).Get());
        Sleep(80);
    }
    if(!*liveEvents||WaitForSingleObject(child.value,0)!=WAIT_OBJECT_0)return 9;
    std::cout<<"Embedded event list observed test process start and natural exit"<<std::endl;
    desk::web->ExecuteScript(LR"(document.querySelector('.dialog [data-a="close"]').click())",nullptr);
    bool checkedMap=false;
    desk::web->ExecuteScript(L"document.querySelector('[data-a=\"page:3\"]').click()",nullptr);
    auto mapDeadline=GetTickCount64()+8000;
    while(!checkedMap&&GetTickCount64()<mapDeadline){
        bool response=false;
        desk::web->ExecuteScript(L"document.querySelector('#studioMount > div')?.shadowRoot?.querySelectorAll('.shortcuts button').length || 0",
        Microsoft::WRL::Callback<ICoreWebView2ExecuteScriptCompletedHandler>([&](HRESULT code,LPCWSTR json)->HRESULT{
            response=true;checkedMap=SUCCEEDED(code)&&json&&_wtoi(json)==2;return S_OK;
        }).Get());
        while(!response&&GetTickCount64()<mapDeadline){
        MSG msg{};
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}
        Sleep(25);
        }
    }
    if(!checkedMap||!ok)return 6;
    std::cout<<"Embedded studio and pinned destinations passed"<<std::endl;
    desk::web->ExecuteScript(LR"(window.chrome.webview.addEventListener('message',e=>{
       if(e.data.targetCheck?.ticket===9182)window.probeReceived=e.data.targetCheck.issue==='';
    });window.chrome.webview.postMessage({cmd:'targetCheck',ticket:9182,op:'install',name:'PulseCheckOnly9182',path:''}))",nullptr);
    auto probeDeadline=GetTickCount64()+12500;
    auto probeOK=std::make_shared<bool>(false);
    while(!*probeOK&&GetTickCount64()<probeDeadline){
        MSG msg{};
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}
        desk::poll();
        desk::web->ExecuteScript(L"!!window.probeReceived",
        Microsoft::WRL::Callback<ICoreWebView2ExecuteScriptCompletedHandler>([probeOK](HRESULT code,LPCWSTR json)->HRESULT{
            if(SUCCEEDED(code)&&json&&wstring(json)==L"true")*probeOK=true;
            return S_OK;
        }).Get());
        Sleep(70);
    }
    if(!*probeOK)return 7;
    std::cout<<"Embedded async WSL target preflight passed"<<std::endl;
    if(!desk::show(5))return 5;
    ShowWindow(desk::window,SW_HIDE);
    auto deadline=GetTickCount64()+20000;
    while(GetTickCount64()<deadline&&desk::nativeServices.empty()){
        MSG msg{};
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}
        desk::poll();Sleep(25);
    }
    std::cout<<"Windows services "<<desk::nativeServices.size()<<std::endl;
    auto sources=dashboard::appCatalog(true);
    int iconCount=0;
    for(auto& row:sources["external"])if(!row.value("png","").empty())++iconCount;
    std::cout<<"Startup icons "<<iconCount<<std::endl;
    auto installed=dashboard::appCatalog();
    std::cout<<"Applications "<<installed["apps"].size()<<" external entries "<<installed["external"].size()<<std::endl;
    GetWindowRect(desk::window,&outer);GetClientRect(desk::window,&client);
    assert(outer.bottom-outer.top==client.bottom);
    ok=ok&&desk::ready&&desk::view==5&&desk::window==original&&!desk::nativeServices.empty();
    dashboard::Counters counters;dashboard::J warm;counters.read(warm);Sleep(1050);
    dashboard::J data;counters.read(data);
    std::cout<<"Counters "<<data.dump()<<std::endl;
    desk::shutdown();return ok?0:4;
}
void modeTests(){
    using namespace desk;
    namespace env=desk::modes;
    using dashboard::J;
    auto saved=env::data;
    auto cfg=env::defaults();assert(env::valid(cfg));
    assert(env::matchingApps(cfg["profiles"]).empty());
    auto triggers=cfg.at("profiles");triggers[1]["trigger"]="app";triggers[1]["value"]="widget.exe";
    triggers[2]["trigger"]="app";triggers[2]["value"]="wIdGeT.Exe";
    assert(env::matchingApps(triggers).size()==2);
    auto bad=cfg;bad["profiles"][0]["optional"]=true;assert(!env::valid(bad));
    bad=cfg;bad["profiles"][1]["trigger"]="clock";bad["profiles"][1]["value"]="25:81";assert(!env::valid(bad));
    bad=cfg;bad["profiles"][2]["skip"]=J::array({"a123"});assert(!env::valid(bad));
    auto a=J{{"path","C:\\Demo.exe"}};
    auto id=env::entry("a",a);
    cfg["active"]=3;env::data=cfg;
    assert(!env::enabled("a",a));
    J appRule={{"a",3},{"next",-1},{"windows",true}};
    assert(!env::enabled("r",appRule));
    env::data["protected"].push_back(env::entry("r",appRule));
    assert(env::enabled("r",appRule));
    env::data["protected"].push_back(id);assert(env::valid(env::data)&&env::enabled("a",a));
    Policy p;p.name=L"Example";p.services=parsePlan(L"0user/required.service\n3user/other.timer",true);
    assert(p.services.size()==2&&omitted(p).size()==1);
    auto m=env::mid(p.name);env::data["profiles"][3]["skip"].push_back(m);
    assert(autoMachine(p));p.services.erase(p.services.begin());assert(!autoMachine(p));
    env::data["protected"].push_back(env::uid(p.name,L"user/other.timer"));
    assert(autoMachine(p)&&omitted(p).empty());
    p.name=L"Other";assert(autoMachine(p));
    env::data["active"]=0;assert(omitted(p).empty()&&env::enabled("a",a));
    env::PressureWindow win;
    assert(!win.observe(10,95,85,10)&&!win.observe(4000,56,85,10));
    assert(!win.observe(6000,92,85,10)&&!win.observe(15000,90,85,10));
    assert(win.observe(16000,93,85,10)&&win.observe(17000,82,85,10));
    assert(!win.observe(18000,80,85,10));
    assert(!win.observe(20000,91,85,10)&&!win.observe(39000,99,85,10));
    assert(!win.observe(49000,92,95,10)&&!win.observe(50000,99,95,10));
    assert(!win.observe(60000,99,95,20)&&!win.observe(70000,99,95,20));
    assert(win.observe(80000,99,95,20)&&!win.observe(81000,-1,95,20));
    assert(!win.observe(91000,99,95,10)&&!win.observe(101000,99,90,10));
    assert(win.observe(111000,99,90,10));
    env::MemoryTrace trace;
    for(int i=0;i<400;++i)trace.append(i*3000,70);
    auto recent=trace.snapshot(399*3000);
    assert(recent.size()==301&&recent.front()[0]==900000&&recent.back()[0]==0);
    assert(trace.snapshot(400*3000).size()==300);
    trace.append(3000000,80);assert(trace.points.size()==1);
    assert(desk::linuxPeriod(2,11,true)==0&&desk::linuxPeriod(2,4,true)==30000);
    assert(desk::linuxPeriod(2,3,true)==10000&&desk::linuxPeriod(1,-1,false)==5000);
    assert(desk::linuxPeriod(6,-1,false)==30000&&desk::linuxPeriod(5,-1,false)==0);
    dashboard::J parsed;
    dashboard::parseCounters(parsed,{L"Inter-| Receive",L"lo: 88 0 0 0 0 0 0 0 77",
        L"eth0: 33 0 0 0 0 0 0 0 41",L"1234.99 54321.10"});
    assert(parsed["bytes"]==74&&parsed["uptime"]==1234);
    dashboard::setDiskUsage(parsed,std::vector<wstring>{L"Filesystem",L"/dev/sda 4096 1024 3072 25% /"});
    assert(parsed["totalMB"]==4&&parsed["usedMB"]==1);
    env::data=saved;
}
void libraryTests(){
    using namespace desk;
    using dashboard::J;
    auto unit=J{{"id","user/demo.service"},{"optional",false}};
    J base={{"plan",J::array({unit})},{"recover",true},{"delay",15}};
    J shelf={{"schema",1},{"revision",0u},{"original",base},{"copies",J::array()}};
    J copy=base;copy["delay"]=90;copy["plan"][0]["optional"]=true;
    J add={{"op","add"},{"label","Work"},{"revision",0},{"value",copy}};
    auto next=library::revise(shelf,add,false);
    assert(next.at("original")==base&&next.at("copies")[0]["value"]==copy&&next.at("revision")==1);
    auto refused=[&](J req){try{library::revise(next,req,false);}catch(...){return true;}return false;};
    assert(refused(add));
    add["revision"]=1;add["label"]="work";assert(refused(add));
    add["label"]=" Game";assert(refused(add));
    add["label"]="Game";add["value"]["delay"]=301;assert(refused(add));
    add["value"]=base;add["value"]["plan"].push_back(unit);assert(refused(add));
    add["value"]=base;add["value"]["plan"][0]["id"]="invalid";assert(refused(add));
    assert(refused({{"op","remove"},{"revision",1},{"label","Original"}}));
    assert(library::revise(next,{{"op","remove"},{"revision",1},{"label","Work"}},false)["copies"].empty());
    add["value"]=J::array({flow::migration("distro","Demo","Demo","")});
    assert(refused(add));
    shelf["original"]=J::array();add["revision"]=0;
    assert(library::revise(shelf,add,true)["copies"].size()==1);
    add["value"][0]["args"]="bad\nline";
    assert(!library::validSequence(add["value"]));
}
void centerTests(){
    using namespace desk;
    using dashboard::J;
    {
        firstRun::Tools t{L"wsl.exe",L"winget.exe",L""};
        J list=J::array({J{{"id","Ubuntu"},{"source","WSL"}},J{{"id","Test"},{"source","custom"}}});
        auto step=[&](const char* op,bool installed,const wstring& id=L""){
            return firstRun::command(t,op,installed,id,list);
        };
        auto platform=step("platform",false);
        assert(platform.elevate&&platform.args==L"--install --no-distribution");
        assert(step("platform",true).file.empty()&&step("distribution",false,L"Ubuntu").file.empty());
        auto install=step("distribution",true,L"Ubuntu");
        assert(!install.elevate&&install.args==L"--install -d Ubuntu");
        for(auto id:{L"--help",L"Other",L"Test",L"Ubuntu --root",L"docker-desktop",L""})
            assert(step("distribution",true,id).file.empty());
        assert(step("docker",false).file.empty()&&step("openDocker",true).file.empty());
        assert(step("docker",true).args==L"install --exact --id Docker.DockerDesktop --source winget --interactive");
        assert(step("updateDocker",true).file.empty());
        t.docker=L"Docker Desktop.exe";
        assert(step("updateDocker",true).args==L"upgrade --exact --id Docker.DockerDesktop --source winget --interactive");
        assert(firstRun::triplet("WSL: 3.0.5.0")=="3.0.5"&&firstRun::triplet("4.103.0")=="4.103.0");
        assert(firstRun::triplet("version unknown").empty());
        auto command=[](std::string verb,std::string id="",std::string confirm=""){
            try{return workspace::dockerChange({{"action",verb},{"resource",id},{"confirm",confirm}}).args;}
            catch(...){return wstring{};}
        };
        auto hash=std::string(64,'a');
        assert(command("removeImage","sha256:"+hash).starts_with(L"image rm --no-prune sha256:"));
        assert(command("removeNetwork",hash).starts_with(L"network rm "));
        assert(command("removeVolume","data","data")==L"volume rm data");
        assert(command("removeVolume","data").empty()&&command("removeVolume","data","other").empty());
        assert(command("removeNetwork","bridge").empty()&&command("removeImage","--all").empty());
        for(auto id:{"--help","file name",";","../data","bad&cmd"})assert(command("removeVolume",id,id).empty());
        assert(command("cleanVolumes").empty()&&command("cleanImages")==L"image prune --force");
        assert(command("cleanNetworks")==L"network prune --force"&&command("cleanCache")==L"builder prune --force");
        assert(step("docker",true).file.empty()&&step("openDocker",true).file==t.docker);
        t.wsl.clear();
        assert(step("platform",false).file==t.winget);
        t.winget.clear();
        assert(step("platform",false).file.empty()&&step("other",true).file.empty());
    }
    assert(Runtime::heldAt(L"manual",L"42",10));
    assert(Runtime::heldAt(L"42",L"42",10)&&!Runtime::heldAt(L"41",L"42",10));
    assert(Runtime::heldAt(L"until:20",L"42",19)&&!Runtime::heldAt(L"until:20",L"42",20));
    assert(center::https(L"https://example.org/a.json"));
    for(auto url:{L"http://example.org",L"https://a\" -o file",L"file:///tmp/manifest",L"https://user@a/"})assert(!center::https(url));
    assert(!center::localPath(L"\\\\host\\share\\disk.tar")&&!center::localPath(L"C:\\foo\\..\\disk.tar"));
    assert(!bootName(L"--name")&&!bootName(L"docker-desktop")&&!bootName(L"docker-desktop-data"));
    assert(!center::checksum(L"abc"));
    {
        const std::vector<wstring> names={L"kali-linux",L"Kali-Linux-2"};
        const auto dir=std::filesystem::absolute(L"build").wstring();
        J input={{"op","install"},{"name","KALI-LINUX"},{"base","kali-linux"},{"path",""}};
        auto result=center::inspectTarget(input,names,{});
        assert(result.at("issue")=="taken"&&result.at("suggest")=="kali-linux-3");
        assert(center::freeName(wstring(80,L'x'),{wstring(80,L'x')}).size()==80);
        for(auto n:{"","-oops","a b","a/b","a.","docker-desktop","docker-desktop-data"}){
            input["name"]=n;assert(center::inspectTarget(input,names,{})["issue"]=="name");
        }
        input["name"]="PulseUnitKali-3";assert(center::inspectTarget(input,names,{})["issue"]=="");
        input["path"]=utf(dir);
        assert(center::inspectTarget(input,names,{})["issue"]=="nonempty");
        assert(center::inspectTarget(input,names,{}).contains("child"));
        input["path"]=utf(dir+L"\\PulseUnitKali-3");
        assert(center::inspectTarget(input,names,{dir})["issue"]=="owned");
        assert(center::inspectTarget(input,names,{}).contains("freeMB"));
        assert(!std::filesystem::exists(dir+L"\\PulseUnitKali-3"));
        for(auto n:{L"\\..\\x",L"\\aux",L"\\con.txt",L"\\LPT2",L"\\bad*name",L"\\x.\\dir"}){
            input["path"]=utf(dir+n);assert(center::inspectTarget(input,names,{})["issue"]=="path");
        }
        input["op"]="import";input["file"]=utf(dir+L"\\widget.exe");
        assert(center::inspectTarget(input,names,{})["issue"]=="format");
    }
    auto candidate=J{{"name","nixos.wsl"},{"size",123},{"digest","sha256:"+std::string(64,'a')},
        {"browser_download_url","https://github.com/nix-community/NixOS-WSL/releases/download/1/nixos.wsl"}};
    J release={{"tag_name","1"},{"assets",J::array({candidate})}};
    assert(center::releaseImage(center::suggestions[0],release)["id"]=="NixOS");
    {
        auto releaseData=release;
        auto& asset=releaseData["assets"][0];asset["name"]="sample-amd64.wsl";
        asset["browser_download_url"]="https://github.com/demo/distro/releases/download/1/sample-amd64.wsl";
        assert(center::repository("https://api.github.com/repos/demo/distro/releases/latest")=="demo/distro");
        assert(center::repository("https://api.github.com/repos/demo/../releases/latest").empty());
        auto x=center::communityImages("demo/distro",releaseData);assert(x.size()==1);
        x.push_back(x.front());assert(center::uniqueImages(x).size()==1);
        for(auto field:{"name","browser_download_url","digest"}){
            auto altered=releaseData;altered["assets"][0][field]="bad";
            bool refused=false;try{center::communityImages("demo/distro",altered);}catch(...){refused=true;}
            assert(refused);
        }
    }
    for(auto field:{"name","digest","browser_download_url"}){
        auto invalid=release;invalid["assets"][0][field]="wrong";
        bool rejected=false;try{center::releaseImage(center::suggestions[0],invalid);}catch(...){rejected=true;}
        assert(rejected);
    }
    assert(flow::threshold("cpu",20,18,0)&&!flow::threshold("cpu",20,-1,0));
    assert(flow::threshold("ram",50,55,50ull*1048576)&&!flow::threshold("ram",50,55,49ull*1048576));
    auto step=flow::migration("unit","user/test.timer","Demo","");assert(flow::valid(step));
    assert(flow::contains(J::array({step}),step));
    step["delay"]=3601;assert(!flow::valid(step));step["delay"]=3;
    step["name"]="system/--help.service";assert(!flow::valid(step));
    step["name"]="user/x.timer";step["machine"]="docker-desktop";assert(!flow::valid(step));
    assert(!flow::valid(flow::migration("script","/tmp/x;id","Demo","")));
    auto old=flow::steps;
    auto profileBefore=modes::data;modes::data=modes::defaults();
    flow::steps=J::array({flow::migration("distro","Demo","Demo",""),flow::migration("unit","user/demo.service","Demo","")});
    flow::steps[0]["on"]=false;flow::cursor=0;flow::prepare(100);
    assert(flow::cursor==1&&flow::dueAt==3100&&flow::deadline==93100);
    flow::steps=old;flow::cursor=0;modes::data=profileBefore;
}
// No elevation, no service handles and no machine writes. Test the actual channel
// and PID handshake against a second copy of this fixture, substituting a refusal.
void adminRoundTrip(){
    namespace a=desk::admin;
    GUID guid{};wchar_t id[48]{};
    assert(SUCCEEDED(CoCreateGuid(&guid))&&StringFromGUID2(guid,id,48)&&a::listenFor(id));
    auto file=a::imageOf(GetCurrentProcess());
    auto cmd=L"\""+file+L"\" --mock-admin "+id;
    STARTUPINFOW si{sizeof(si)};PROCESS_INFORMATION pi{};
    assert(CreateProcessW(file.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi));
    CloseHandle(pi.hThread);a::child.value=pi.hProcess;
    a::deadline=GetTickCount64()+10000;
    auto pump=[](auto readyFn){
        auto limit=GetTickCount64()+10000;
        while(!readyFn()&&a::child.value&&GetTickCount64()<limit){a::tick();Sleep(15);}
        assert(a::child.value&&readyFn());
    };
    pump([]{return a::active;});
    desk::window=CreateWindowW(L"STATIC",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,nullptr,nullptr);
    assert(desk::window);
    a::Request request{};request.previous=3;wcscpy_s(request.name,L"Fixture");
    a::submit(request);assert(a::waiting);
    pump([]{return !a::waiting;});
    assert(stored(L"StartupHistory").find(L"Fixture")!=wstring::npos);
    a::server.reset();
    assert(WaitForSingleObject(a::child.value,4000)==WAIT_OBJECT_0);
    DWORD code{};assert(GetExitCodeProcess(a::child.value,&code)&&code==0);
    a::close();DestroyWindow(desk::window);desk::window=nullptr;
    assert(!a::active&&!a::child.value);
    std::cout<<"Manual action transport and disconnect passed"<<std::endl;
}
int isolatedMigration(bool pipe=false){
    // Override HKCU only inside this process. No real Run entry or startup link is changed.
    HKEY testRoot{};
    auto branch=L"Software\\PulseIsolatedTest-"+std::to_wstring(GetCurrentProcessId());
    DWORD created{};
    assert(!RegCreateKeyExW(HKEY_CURRENT_USER,branch.c_str(),0,nullptr,REG_OPTION_VOLATILE,KEY_ALL_ACCESS,nullptr,&testRoot,&created));
    assert(created==REG_CREATED_NEW_KEY);
    assert(!RegOverridePredefKey(HKEY_CURRENT_USER,testRoot));
    HKEY prefsKey{};
    assert(!RegCreateKeyExW(testRoot,pulse::key,0,nullptr,REG_OPTION_VOLATILE,KEY_ALL_ACCESS,nullptr,&prefsKey,nullptr));
    RegCloseKey(prefsKey);
    if(!pipe){
        using dashboard::J;
        {
            const auto prior=desk::rules,oldSteps=desk::flow::steps;
            desk::rules=desk::flow::steps=J::array();
            auto empty=J::array();
            J request={{"layout",{{"v",6},{"nodes",empty},{"links",empty}}},{"token",0},{"base",empty},{"rules",empty},
                       {"old",empty},{"steps",empty},{"plans",empty}};
            desk::studio::apply(request);
            assert(desk::studio::layout().at("token")==1&&stored(dashboard::ruleKey).empty()&&stored(desk::flow::seqKey).empty());
            bool conflict=false;
            try{desk::studio::apply(request);}catch(const std::runtime_error&){conflict=true;}
            assert(conflict);
            request["token"]=1;
            request["steps"]=J::array({desk::flow::migration("note","Hello","","")});
            desk::busy=true;
            try{desk::studio::apply(request);assert(false);}catch(const desk::Prompt& prompt){desk::accepted=prompt.text;}
            assert(desk::studio::layout().at("token")==1&&stored(desk::flow::seqKey).empty());
            desk::studio::apply(request);
            assert(desk::studio::layout().at("token")==2&&desk::flow::steps==request["steps"]);
            desk::busy=false;
            desk::rules=prior;desk::flow::steps=oldSteps;
            storeText(desk::flow::seqKey,L"");
            storeText(desk::studio::storage,L"");
        }
        {
            namespace fs=std::filesystem;
            namespace ws=desk::workspace;
            assert(ws::containerId(wstring(64,L'a'))&&!ws::containerId(wstring(63,L'a')+L";")&&!ws::containerId(L"short"));
            auto folder=fs::temp_directory_path()/(L"pulse-host-test-"+std::to_wstring(GetCurrentProcessId()));
            assert(fs::create_directory(folder));
            auto file=folder/L".wslconfig";
            std::ofstream(file,std::ios::binary)<<"[wsl2]\r\nmemory=4GB\r\n[experimental]\r\n# keep\r\n";
            auto rev=ws::hostSettings(J::object(),file).at("revision").get<std::string>();
            J request={{"field","processors"},{"value","1"},{"revision",rev}};
            auto latest=ws::hostSettings(request,file);
            assert(latest.at("values").at("memory")=="4gb"&&latest.at("values").at("processors")=="1");
            auto backup=folder/(L".wslconfig.pulse-"+dashboard::wide(rev.substr(0,12))+L".bak");
            assert(dashboard::utf(desk::center::hashFile(backup))==rev);
            auto rejects=[&](){try{ws::hostSettings(request,file);return false;}catch(...){return true;}};
            assert(rejects());
            request["revision"]=latest.at("revision");request["value"]="0";assert(rejects());
            request["field"]="kernel";assert(rejects());
            std::ifstream saved(file,std::ios::binary);
            std::string raw((std::istreambuf_iterator<char>(saved)),{});saved.close();
            assert(raw.ends_with("processors=1\r\n[experimental]\r\n# keep\r\n"));
            auto archivePath=dashboard::utf(backup.wstring());
            J copy={{"machine","Test"},{"path",archivePath},{"sha",rev}};
            J verify={{"archives",J::array({copy})},{"verify",archivePath}};
            auto checks=[&](){return ws::collect(L"Test","copies",verify).at("copies").at(0);};
            assert(ws::collect(L"Other","copies",verify).at("copies").empty());
            assert(checks().at("verified")==true&&checks().contains("modified"));
            std::ofstream(backup,std::ios::app)<<"tampered";
            assert(checks().at("verified")==false);
            assert(fs::remove(backup)&&checks().at("missing")==true);
            assert(fs::remove(file)&&fs::remove(folder));
            desk::flow::checkpoint("Task",L"Example",true,L"app");
            desk::flow::checkpoint("Task",L"Example",false,L"app");
            auto undo=desk::load(desk::flow::undoKey,J::array());
            J row={{"on",false}};
            desk::flow::annotate(row,undo,"Task",L"Example",L"changed");assert(!row.contains("restoreOn"));
            desk::flow::annotate(row,undo,"Task",L"Example",L"app");assert(undo.size()==1&&row.at("restoreOn")==true);
        }
        {
            namespace a=desk::admin;
            namespace p=desk::admin::persistent;
            p::State readyState{};
            readyState.owned=readyState.compatible=readyState.running=readyState.automatic=true;
            readyState.pid=1;readyState.granted=a::Services;
            assert(p::bound(readyState,true,15)&&!p::bound(readyState,false,15)&&!p::bound(readyState,true,a::MachineRun));
            auto missing=readyState;missing.compatible=false;assert(!p::bound(missing,true,15));
            missing=readyState;missing.pid=0;assert(!p::bound(missing,true,15));
            missing=readyState;missing.owned=false;assert(!p::bound(missing,true,15));
            assert(!p::lifecycle(L"execute")&&a::protectedName(a::serviceId));
            assert(a::permitted(a::Power,a::Action::Scheme)&&!a::permitted(a::Power,a::Action::Auto));
            auto prior=p::state;p::state=readyState;p::scope=a::Services;p::setEnabled(true);
            assert(a::active&&p::linked&&setting(a::preference,0)==1&&setting(a::scopeKey,0)==a::Services);
            a::active=p::linked=false;
            p::enabled=setting(a::preference,0)==1;p::scope=setting(a::scopeKey,0);p::updateLink();
            assert(a::active&&p::linked&&a::effective()==a::Services);
            p::setEnabled(false);assert(!a::active&&!p::linked&&setting(a::preference,1)==0);
            p::state=prior;p::scope=a::maskAll;
            GUID id{};assert(SUCCEEDED(CoCreateGuid(&id)));
            auto image=std::filesystem::absolute(L"build")/(a::guidText(id)+L".fixture");
            assert(!p::stage(image.wstring()));
            assert(desk::center::hashFile(image)==desk::center::hashFile(std::filesystem::absolute(L"build/WslPulseService.exe")));
            assert(DeleteFileW(image.c_str()));
            std::cout<<"Persistent permission restore, revocation and embedded service passed"<<std::endl;
        }
        adminRoundTrip();
        namespace engine=desk::flow;
        auto wait=engine::migration("wait","Pause","","");
        auto alt=wait;alt["name"]="Fallback";
        wait["failTo"]=2;auto first=alt;first["finish"]=true;
        J graph={{"name","Demo"},{"machine",""},{"windows",true},{"on",true},{"t",1},{"time","09:00"},
           {"c",0},{"a",2},{"next",-1},{"limit",85},{"script",0},{"v",1},{"graph",J::array({wait,first,alt})}};
        auto initial=engine::steps;
        assert(engine::validChain(graph));
        {
            auto manual=graph;manual["t"]=7;
            auto profileKey=desk::modes::entry("r",manual);
            manual["canvasHost"]="Demo";manual["folders"]=J::array({"AI","Services"});
            assert(engine::validChain(manual)&&desk::modes::entry("r",manual)==profileKey);
            assert(desk::loginOrder(J::array({manual}))==std::vector<int>({-1}));
            dashboard::Event state;
            assert(!dashboard::eventMatches(manual,state,true,true,true,true,100,0,"09:00",100000));
            if(!pipe&&!IsUserAnAdmin()){
                auto previous=desk::rules;
                auto saved=stored(dashboard::ruleKey);
                desk::rules=J::array({manual});
                storeText(dashboard::ruleKey,desk::dump(desk::rules));
                desk::Surface surface;surface.ready=true;desk::busy=true;
                J req={{"cmd","runManual"},{"index",0},{"rule",manual}};
                try{surface.dispatch(req);}catch(const desk::Prompt& q){desk::accepted=q.text;}
                assert(!desk::accepted.empty()&&!engine::running);
                storeText(dashboard::ruleKey,L"[]");
                surface.dispatch(req);assert(!engine::running);
                storeText(dashboard::ruleKey,desk::dump(desk::rules));
                surface.dispatch(req);assert(engine::running&&engine::chain==manual&&desk::accepted.empty());
                desk::busy=false;
                engine::complete(true,40);engine::complete(true,50);
                assert(!engine::running);
                desk::rules=previous;storeText(dashboard::ruleKey,saved);
            }
            manual["folders"]=J::array({"A","B","C","D","E"});assert(!engine::validChain(manual));
            manual["folders"]=J::array({"a/b"});assert(!engine::validChain(manual));
            manual.erase("graph");assert(!dashboard::validRule(manual));
        }
        auto nativeEvent=graph;
        nativeEvent["windows"]=false;nativeEvent["machine"]="Demo";nativeEvent["t"]=6;
        nativeEvent["graph"][0]["kind"]="builtin";nativeEvent["graph"][0]["machine"]="Demo";nativeEvent["graph"][0]["script"]=1;
        assert(engine::validChain(nativeEvent)&&!engine::valid(nativeEvent["graph"][0]));
        nativeEvent["t"]=2;assert(!engine::validChain(nativeEvent));
        nativeEvent["unit"]="user/example.service";assert(engine::validChain(nativeEvent));
        nativeEvent["graph"][0]["script"]=3;assert(!engine::validChain(nativeEvent));
        auto loginA=graph;loginA["t"]=0;loginA["name"]="A";
        auto loginB=loginA;loginB["name"]="B";loginB["on"]=false;
        auto mix=J::array({loginA,graph,loginB});
        assert(desk::loginOrder(mix)==std::vector<int>({-1,0,2}));
        auto sorted=desk::reorderLogin(mix,J::array({2,-1,0}));
        assert(sorted[1]==graph&&sorted[0]["name"]=="B"&&sorted[0]["on"]==false&&sorted[2]==loginA);
        assert(desk::loginOrder(sorted)==std::vector<int>({0,-1,2}));
        assert(desk::modes::entry("r",loginB)==desk::modes::entry("r",sorted[0]));
        for(auto order:J::array({J::array({-1,0,0}),J::array({0,1,-1}),J::array({-1,2}),J::array({2,0,3})})){
            bool failedOrder=false;
            try{desk::reorderLogin(mix,order);}catch(...){failedOrder=true;}
            assert(failedOrder);
        }
        {
            // Assemble a sign-in batch without executing any of its actions.
            auto backup=desk::rules;auto priorQueue=desk::queue;bool started=engine::started;
            desk::rules=sorted;desk::rules[0]["on"]=true;
            engine::steps=J::array({alt});engine::started=false;
            desk::queue={{graph,0}};
            desk::enqueueLogin({0,2},true);
            assert(engine::started&&desk::queue.size()==4&&desk::queue[0].first.at("name")=="B");
            assert(desk::queue[1].second==-1&&desk::queue[2].first==loginA&&desk::queue[3].first==graph);
            desk::enqueueLogin({},true);assert(desk::queue.size()==4);
            desk::queue.clear();engine::started=false;
            desk::enqueueLogin({2},false);
            assert(!engine::started&&desk::queue.size()==1&&desk::queue.front().first==loginA);
            desk::queue=priorQueue;desk::rules=backup;engine::steps=initial;engine::started=started;
        }
        auto note=engine::migration("note","Preview","","");
        note["delivery"]="silent";assert(engine::valid(note,true));
        note["delivery"]="unknown";assert(!engine::valid(note,true));
        {
            Apartment apt;
            auto xml=pulse::messages::payload(L"A & B",L"<text>CPU 78%</text>",true);
            assert(xml.GetElementsByTagName(L"text").Length()==2&&xml.GetElementsByTagName(L"audio").Length()==1);
            assert(xml.GetElementsByTagName(L"text").Item(1).InnerText()==L"<text>CPU 78%</text>");
            assert(!pulse::messages::registered());
        }
        auto positioned=graph;positioned["board"]={{"0",J::array({20,30})}};
        assert(desk::modes::entry("r",graph)==desk::modes::entry("r",positioned));
        auto invalid=graph;invalid["graph"][0]["failTo"]=0;assert(!engine::validChain(invalid));
        invalid=graph;invalid["graph"][2]["failTo"]=1;assert(!engine::validChain(invalid));
        invalid=graph;invalid["graph"][1]["kind"]="unknown";assert(!engine::validChain(invalid));
        invalid=graph;invalid["graph"][1]["timeout"]=0;assert(!engine::validChain(invalid));
        assert(engine::beginChain(graph,20)&&engine::cursor==0);
        engine::complete(false,100);assert(engine::cursor==2&&engine::lastSuccess==0);
        engine::complete(true,150);assert(!engine::running&&initial==engine::steps);
        assert(engine::beginChain(graph,20));engine::complete(true,40);assert(engine::lastSuccess==1);engine::complete(true,50);
        assert(!engine::running&&engine::cursor==1&&initial==engine::steps);
        auto wired=graph;wired["v"]=2;wired["startAt"]=1;
        auto& nodes=wired["graph"];
        for(auto& step:nodes){step.erase("finish");step.erase("failTo");step["okTo"]=-1;}
        nodes[1]["okTo"]=0;nodes[1]["failTo"]=2;nodes[0]["okTo"]=2;
        assert(engine::beginChain(wired,70)&&engine::cursor==1);
        engine::complete(true,80);assert(engine::cursor==0);
        engine::complete(true,90);assert(engine::cursor==2);
        engine::complete(false,100);assert(!engine::running);
        assert(engine::beginChain(wired,110));engine::complete(false,120);
        assert(engine::cursor==2);engine::complete(true,130);assert(!engine::running);
        nodes[0]["on"]=false;
        assert(engine::beginChain(wired,140));engine::complete(true,150);
        assert(engine::cursor==2);engine::complete(true,160);
        nodes[0]["on"]=true;nodes[2]["failTo"]=1;assert(!engine::validChain(wired));
        nodes[2].erase("failTo");wired["startAt"]=2;assert(!engine::validChain(wired));
        wired["on"]=false;assert(engine::validChain(wired));
        nodes[1]["okTo"]=20;assert(!engine::validChain(wired));
        nodes[1]["okTo"]=1;assert(!engine::validChain(wired));
        assert(initial==engine::steps);
        namespace ops=desk::flow::graphOps;
        auto make=[](const std::string& type,J extra){
            auto node=engine::migration(type,type,"","");
            node["gate"]="time";node["delay"]=0;node["okTo"]=-1;node.update(extra);return node;
        };
        auto cpuNode=make("probe",{{"sensor","cpu"},{"out","load"}});
        auto flagNode=make("probe",{{"sensor","bool"},{"out","online"},{"value",true}});
        auto cmp=make("compare",{{"arg","load"},{"out","idle"},{"op","lt"},{"value",60}});
        auto logic=make("logic",{{"arg","idle"},{"arg2","online"},{"op","and"},{"out","canRun"}});
        auto split=make("branch",{{"arg","canRun"}});
        auto makePart=[](J node){return J{{"on",true},{"name","part"},{"graph",J::array({node})},{"startAt",0}};};
        auto parallel=make("parallel",{{"parts",J::array({makePart(cpuNode),makePart(flagNode)})}});
        auto sub=make("sub",{{"parts",J::array({makePart(cmp)})}});
        auto repeat=make("repeat",{{"parts",J::array({makePart(logic)})},{"loops",3},{"interval",0}});
        J vars=J::object();
        auto run=std::make_shared<ops::Session>();run->current.cpu=35;run->until=GetTickCount64()+10000;
        auto wf=graph;wf["v"]=2;wf["startAt"]=0;wf["graph"]=J::array({parallel,sub,repeat,split});
        for(int i=0;i<3;i++)wf["graph"][i]["okTo"]=i+1;
        assert(engine::validChain(wf));
        for(auto& step:wf["graph"]){assert(ops::execute(step,vars,run,"1"));vars=run->result;}
        assert(vars["load"]==35&&vars["idle"]==true&&vars["canRun"]==true);
        assert(ops::message("CPU {load}% {absent}",vars)=="CPU 35% ?");
        auto logNode=make("log",{{"name","CPU {load}"},{"format",true}});
        {
            auto route=wf;
            auto nested=make("wait",J::object());
            for(int depth=1;depth<=5;++depth){
                nested=make("sub",{{"parts",J::array({makePart(nested)})}});
                route["graph"]=J::array({nested});
                assert(engine::validChain(route)==(depth<=4));
                if(depth!=2)continue;
                auto before=desk::rules;
                auto saved=stored(dashboard::ruleKey);
                desk::rules=J::array({route});storeText(dashboard::ruleKey,desk::dump(desk::rules));
                assert(engine::beginChain(route,20));
                engine::stops.insert("1/1/1");
                engine::tick(21);engine::tick(22);
                assert(ops::paused&&engine::stackPath.size()==2);
                ops::paused=false;engine::tick(23);
                assert(!engine::running&&engine::stackPath.empty());
                assert(engine::recent.back()["events"][0][0]=="1/1/1");
                assert(engine::recent.back()["status"]=="ok");
                assert(engine::beginChain(route,30));engine::tick(31);
                engine::cancelled=true;engine::tick(32);
                assert(!engine::running&&engine::recent.back()["status"]=="cancelled");
                assert(engine::beginChain(route,40));engine::tick(41);engine::tick(42);engine::tick(4000000);
                assert(!engine::running&&engine::recent.back()["status"]=="timeout");
                desk::rules=before;storeText(dashboard::ruleKey,saved);
            }
        }
        assert(ops::execute(logNode,vars,run,"5")&&run->messages.back().second=="CPU 35");
        logic["op"]="not";assert(ops::evaluate(logic,vars,run,"4")&&vars["canRun"]==false);
        assert(!ops::evaluate(split,vars,run,"4"));
        assert(!ops::execute(split,vars,run,"4")&&run->choseNo);
        assert(!ops::execute(split,J::object(),run,"4")&&!run->choseNo);
        assert(ops::lane(makePart(split),vars,run,"4").ok);
        assert(!ops::lane(makePart(split),J::object(),run,"4").ok);
        logic["op"]="or";assert(ops::evaluate(logic,vars,run,"4")&&vars["canRun"]==true);
        auto badGraph=wf;badGraph["graph"][2]["loops"]=11;assert(!engine::validChain(badGraph));
        badGraph=wf;badGraph["graph"][1]["parts"][0]["graph"][0]=repeat;assert(!engine::validChain(badGraph));
        badGraph=wf;badGraph["graph"][3]["arg"]="load";assert(!engine::validChain(badGraph));
        badGraph=wf;badGraph["graph"][0]["parts"][1]["graph"][0]["out"]="load";assert(!engine::validChain(badGraph));
        run->stop=true;assert(!ops::execute(repeat,vars,run,"5"));
        engine::chain=nullptr;
    }
    if(!pipe){
        desk::awake::Plan example;
        example.edit({{"index",0},{"enabled",true},{"mode",0}},desk::awake::now());
        example.edit({{"index",1},{"enabled",true},{"mode",1},{"minutes",45}},desk::awake::now());
        desk::awake::currentPlan=example;desk::awake::save();
        auto snapshot=dashboard::load(desk::awake::storage,dashboard::J::array());
        assert(!desk::awake::failedSave&&desk::awake::Plan::decode(snapshot,desk::awake::now()).json()==example.json());
        desk::awake::currentPlan={};
        namespace hist=desk::timeline;
        using dashboard::J;
        hist::init();assert(!hist::enabled&&hist::entries.empty());
        auto sampleAt=[](int t,int usage){return J::array({t,22,usage,2500,120,"Demo","one.exe",430,"two.exe",21});};
        J points=J::array({sampleAt(5,60),sampleAt(900,65),sampleAt(901,90),sampleAt(902,71)});
        hist::prune(points,1100);assert(points.size()==2&&points[1][2]==90);
        hist::prune(points,44100);assert(points.size()==1);
        hist::handle({{"op","enable"},{"value",true}});
        auto oldSample=sample;sample.memory=82;sample.cpu=41;
        hist::update(500);hist::update(1000);assert(hist::entries.size()==1);
        hist::handle({{"op","enable"},{"value",false}});
        hist::update(80000);assert(hist::entries.size()==1&&!hist::enabled);
        desk::busy=true;desk::accepted=tr(L"Clear saved resource history?",L"Очистить сохранённую историю нагрузки?");
        hist::handle({{"op","clear"}});desk::busy=false;
        assert(hist::entries.empty()&&stored(hist::keyName)==L"[]");sample=oldSample;
    }
    if(pipe){
        remember(desk::agent::accessKey,2);
        int result=desk::agent::run();
        assert(!RegOverridePredefKey(HKEY_CURRENT_USER,nullptr));RegCloseKey(testRoot);
        assert(!RegDeleteTreeW(HKEY_CURRENT_USER,branch.c_str()));
        return result;
    }
    {
        using dashboard::J;
        namespace api=desk::agent;
        api::Session client;
        J init={{"id",1},{"jsonrpc","2.0"},{"method","initialize"},{"params",{{"protocolVersion","2025-11-25"}}}};
        assert(client.respond(init).contains("error"));
        remember(api::accessKey,1);assert(client.respond(init)["result"].contains("serverInfo"));
        J msg={{"jsonrpc","2.0"},{"method","notifications/initialized"}};
        assert(client.respond(msg).is_null());
        msg["id"]=2;msg["method"]="tools/list";assert(client.respond(msg)["result"]["tools"].size()==1);
        remember(api::accessKey,2);assert(client.respond(msg)["result"]["tools"].size()==8);
        auto token=api::stamp();
        J args={{"name","Demo"},{"requestId","test-1"},{"revision",token},{"budgetMiB",512}};
        msg["method"]="tools/call";msg["params"]={{"name","pulse_propose_profile"},{"arguments",args}};
        assert(!client.respond(msg)["result"].contains("isError"));
        assert(client.respond(msg)["result"]["isError"]==true);
        assert(stored(desk::modes::storage).empty());
        api::handle({{"op","dismiss"},{"token",desk::modes::token("d",dashboard::utf(stored(api::boxKey)))}});
        assert(client.respond(msg)["result"]["isError"]==true);
        msg["params"]["arguments"]["requestId"]="test-2";msg["params"]["arguments"]["revision"]="stale";
        assert(client.respond(msg)["result"]["isError"]==true);
        msg["params"]["arguments"]["revision"]=token;msg["params"]["arguments"]["cmd"]="not permitted";
        assert(client.respond(msg)["result"]["isError"]==true);
        assert(stored(api::boxKey).empty());
        auto r=api::prepare("pulse_propose_rule",{{"name","Warn"},{"requestId","test-3"},{"revision",token},{"trigger","memory"},{"threshold",87}});
        assert(r["value"]["on"]==false&&r["value"]["a"]==2&&r["value"]["limit"]==87);
        J part={{"revision",token},{"name","Online"},{"requestId","part"},{"kind","wait"},{"gate","net"}};
        assert(api::prepare("pulse_propose_component",part)["value"]["gate"]=="net");
        J wf={{"revision",token},{"name","Branch"},{"requestId","wf"},{"trigger","resume"},{"startAt",0},
              {"steps",J::array({J{{"name","Network"},{"gate","net"},{"kind","wait"},{"okTo",1},{"failTo",2}},
                  J{{"name","Online"},{"kind","note"},{"okTo",-1}},J{{"name","Offline"},{"kind","note"},{"okTo",-1}}})}};
        auto proposal=api::prepare("pulse_propose_workflow",wf);
        assert(proposal["workflow"]==true&&proposal["value"]["on"]==false&&proposal["value"]["graph"].size()==3);
        auto refuse=[](const J& input){try{api::prepare("pulse_propose_workflow",input);return false;}catch(...){return true;}};
        for(auto bad:J::array({J{{"kind","script"}},J{{"args","test"}},J{{"okTo",0}},J{{"failTo",9}},J{{"okTo",-1}},J{{"timeout",0}}})){
            auto input=wf;input["steps"][0].update(bad);assert(refuse(input));
        }
        msg["params"]={{"name","pulse_propose_workflow"},{"arguments",wf}};
        remember(api::accessKey,1);assert(client.respond(msg)["result"]["isError"]==true);
        remember(api::accessKey,2);assert(!client.respond(msg)["result"].contains("isError"));
        assert(!stored(api::boxKey).empty()&&api::stamp()==token);
        api::handle({{"op","dismiss"},{"token",desk::modes::token("d",dashboard::utf(stored(api::boxKey)))}});
        wf["revision"]="stale";assert(refuse(wf));assert(stored(api::boxKey).empty());
        part["kind"]="script";bool rejected=false;
        try{api::prepare("pulse_propose_component",part);}catch(...){rejected=true;}
        assert(rejected);
        auto originalRules=stored(dashboard::ruleKey);
        storeText(dashboard::ruleKey,dashboard::dump(J::array({proposal.at("value")})));
        auto structure=api::invoke("pulse_inspect_workflow",J{{"index",0},{"revision",api::stamp()}},2);
        assert(structure.at("canNest")==true&&structure.at("steps").size()==3&&structure.dump().find("Online")==std::string::npos);
        auto base=proposal.at("value");
        J change={{"index",0},{"requestId","test-change"},{"revision",api::stamp()},{"copyAs","Check"},{"node",0},{"delay",7},
                  {"trigger","manual"},{"folders",J::array({"Work","Tests"})}};
        auto edited=api::prepare("pulse_revise_workflow",change);
        assert(edited["index"]==-1&&edited["value"]["on"]==false&&edited["value"]["t"]==7);
        assert(edited["value"]["graph"][0]["delay"]==7&&dashboard::load(dashboard::ruleKey,J::array())[0]==base);
        change["okTo"]=0;
        bool cycleRejected=false;try{api::prepare("pulse_revise_workflow",change);}catch(...){cycleRejected=true;}
        assert(cycleRejected);
        auto savedRuns=stored(desk::flow::runsKey);
        J trace=J::array({J::array({"1","ok",30}),J::array({"2","private",42}),J::array({"secret","ok",1})});
        storeText(desk::flow::runsKey,desk::dump(J::array({J{{"id",desk::flow::routeKey(base)},{"events",trace}}})));
        assert(api::inspect(J{{"index",0},{"revision",api::stamp()}}).at("trace").size()==1);
        storeText(desk::flow::runsKey,savedRuns);
        wf["revision"]=api::stamp();wf["index"]=0;
        auto replacement=api::prepare("pulse_propose_workflow",wf);
        assert(replacement.at("index")==0&&replacement.at("value").at("on")==false);
        storeText(dashboard::ruleKey,originalRules);
        remember(api::accessKey,0);
        assert(client.respond(msg)["error"]["code"]==-32001);
    }
    {
        namespace env=desk::modes;
        env::data=env::defaults();env::rawState.clear();
        env::persist(env::data);
        assert(env::initialState()==env::data);
        env::change(3);assert(env::active()==3);
        env::change(4,true,true);
        assert(env::active()==4&&env::initialState()["active"]==3);
        env::change(3,true);assert(env::active()==3);
        env::change(4,true,true);env::change(1);
        assert(env::active()==1&&env::temporary<0&&env::data["previous"]==3);
        auto stale=env::data;env::change(0);
        bool rejected=false;try{env::persist(stale);}catch(...){rejected=true;}
        assert(rejected&&env::active()==0&&stored(L"Sequence.v1").empty());
    }
    {
        using dashboard::J;
        desk::flow::steps=J::array();
        desk::library::dispatch({{"op","read"},{"ticket",1}} ,L"");
        auto steps=J::array({desk::flow::migration("distro","Demo","Demo","")});
        desk::library::dispatch({{"op","add"},{"ticket",2},{"label","Work"},{"revision",0},{"value",steps}},L"");
        auto data=dashboard::load(L"Library.v1/Sequence",J::object());
        assert(data["original"].empty()&&data["copies"][0]["value"]==steps);
        assert(stored(desk::flow::seqKey).empty()&&desk::flow::steps.empty());
        desk::library::dispatch({{"op","remove"},{"ticket",3},{"label","Work"},{"revision",1}},L"");
        assert(dashboard::load(L"Library.v1/Sequence",J::object()).at("copies").empty());
    }
    auto file=std::filesystem::absolute(L"build\\widget.exe").wstring();
    auto commandLine=desk::center::quotedArg(file);
    HKEY k{};
    assert(!RegCreateKeyExW(testRoot,desk::flow::runKey,0,nullptr,REG_OPTION_VOLATILE,KEY_ALL_ACCESS,nullptr,&k,nullptr));
    auto put=[&](const wstring& data){assert(!RegSetValueExW(k,L"Sample",0,REG_SZ,reinterpret_cast<const BYTE*>(data.c_str()),DWORD(2*data.size()+2)));};
    put(commandLine+L" --unsupported");
    HKEY approvals{};
    assert(!RegCreateKeyExW(testRoot,desk::flow::approvalPath(false).c_str(),0,nullptr,REG_OPTION_VOLATILE,KEY_ALL_ACCESS,nullptr,&approvals,nullptr));
    assert(desk::flow::writeApproval(L"Sample",false,file,false));
    assert(!desk::flow::readApproval(HKEY_CURRENT_USER,L"Sample",false).on());
    assert(!desk::flow::writeApproval(L"Sample",false,file,false));
    assert(desk::flow::writeApproval(L"Sample",false,file,true));
    assert(desk::flow::readApproval(HKEY_CURRENT_USER,L"Sample",false).on());
    std::array<BYTE,12> unknown{42};
    assert(!RegSetValueExW(approvals,L"Sample",0,REG_BINARY,unknown.data(),12));
    assert(!desk::flow::writeApproval(L"Sample",false,file,true));
    assert(!RegDeleteValueW(approvals,L"Sample"));
    RegCloseKey(approvals);
    assert(desk::flow::snapshotOf(L"Sample",false).is_null());
    put(commandLine);
    auto before=desk::flow::snapshotOf(L"Sample",false);assert(!before.is_null());
    assert(desk::flow::moveNative(before,false));
    assert(desk::flow::snapshotOf(L"Sample",false).is_null());
    assert(desk::flow::moveNative(before,true));
    assert(!desk::flow::moveNative(before,true)&&desk::flow::snapshotOf(L"Sample",false)==before);
    RegCloseKey(k);
    assert(!RegOverridePredefKey(HKEY_CURRENT_USER,nullptr));RegCloseKey(testRoot);
    assert(!RegDeleteTreeW(HKEY_CURRENT_USER,branch.c_str()));
    std::cout<<"Isolated HKCU round trip passed"<<std::endl;
    return 0;
}
int readCenter(){
    auto native=desk::flow::sources(dashboard::J::array());
    std::cout<<"Native entries "<<native["external"].size()<<" tasks "<<native["tasks"].size()<<std::endl;
    size_t statuses=0,toggles=0;
    for(auto& row:native["external"]){statuses+=row.contains("on");toggles+=row.value("canToggle",false);}
    std::cout<<"Known states "<<statuses<<" switches "<<toggles<<std::endl;
    auto data=desk::center::listOnline(dashboard::J::array());
    std::cout<<"Catalog records "<<data["items"].size()<<std::endl;
    auto inv=inspect();
    for(auto& d:inv.entries)if(bootName(d.name)){
        auto meta=desk::center::disk(d.name);
        std::cout<<"Disk identity "<<meta.contains("identity")<<" size "<<meta.contains("vhdMB")<<std::endl;
        if(!d.running)continue;
        auto script=desk::flow::hookProgram();
        auto end=script.rfind(L"if __name__");assert(end!=wstring::npos);
        script.resize(end);
        script+=L"assert render('','cron','/tmp/demo.sh','@daily').startswith('@daily')\nprint('ok')\"";
        auto probe=capture(systemFile(L"wsl.exe"),prefix(d.name)+L"python3 -I -c "+script,true,true,10000);
        std::cout<<"Embedded Python fixture "<<(probe&&!probe->empty()&&probe->front()==L"ok")<<std::endl;
        auto metrics=dashboard::linuxData(d.name,false,true);
        std::cout<<"Linux storage "<<metrics.contains("usedMB")<<" network "<<metrics.contains("bytes")<<std::endl;
        auto result=desk::center::perform({{"op","audit"},{"machine",dashboard::utf(d.name)}});
        std::cout<<"Audit rows "<<result["rows"].size()<<std::endl;
    }
    return data["items"].size()?0:1;
}
void awakeTests(){
    using dashboard::J;
    namespace a=desk::awake;
    constexpr long long t=1900000000;
    constexpr EXECUTION_STATE sys=ES_CONTINUOUS|ES_SYSTEM_REQUIRED;
    constexpr EXECUTION_STATE both=sys|ES_DISPLAY_REQUIRED;
    a::Plan p;
    assert(p.flags(t,true)==ES_CONTINUOUS);
    p.edit({{"index",0},{"enabled",true},{"mode",0}},t);
    assert(p.flags(t+60000000,true)==sys);
    p.edit({{"index",1},{"enabled",true},{"mode",1},{"minutes",5}},t);
    assert(p.flags(t,true)==both&&p.flags(t,false)==sys);
    auto restored=a::Plan::decode(p.json(),t+150);
    assert(restored.flags(t+299,true)==both&&restored.flags(t+300,true)==sys);
    assert(restored.expire(t+300)&&restored.rules[1].until==0&&!restored.expire(t+301));
    p.edit({{"index",0},{"enabled",false}},t+20);
    assert(p.flags(t+21,true)==both&&p.flags(t+300,true)==ES_CONTINUOUS);
    p.edit({{"index",0},{"enabled",true},{"mode",2},{"until",t+50}},t+30);
    assert(p.expire(t+50)&&p.flags(t+51,true)==both);
    p.edit({{"index",1},{"enabled",true},{"mode",0}},t+60);
    assert(p.flags(t+60000000,true)==both);
    p.edit({{"index",1},{"enabled",false}},t+90);
    assert(p.flags(t+90,true)==ES_CONTINUOUS);
    for(auto invalid:{0,-1,a::maxMinutes+1}){
        bool threw=false;
        try{p.edit({{"index",1},{"enabled",true},{"mode",1},{"minutes",invalid}},t);}catch(...){threw=true;}
        assert(threw&&p.flags(t,true)==ES_CONTINUOUS);
    }
    bool threw=false;
    try{p.edit({{"index",1},{"enabled",true},{"mode",2},{"until",t-1}},t);}catch(...){threw=true;}
    assert(threw);
    auto malformed=p.json();malformed[0]["until"]=-1;
    threw=false;try{a::Plan::decode(malformed,t);}catch(...){threw=true;}
    assert(threw);
}
void updateTests(){
    using dashboard::J;
    namespace app=desk::updates;
    J asset={{"name",app::fileName},{"size",1700000},{"state","uploaded"},
        {"browser_download_url","https://github.com/Lujker/wsl-pulse/releases/download/v1.12.4/WSL-Pulse-Setup-x64.exe"},
        {"digest","sha256:"+std::string(64,'a')}};
    J r={{"draft",false},{"prerelease",false},{"tag_name","v1.12.4"},{"assets",J::array({asset})}};
    assert(app::inspectRelease(r,"1.9.9")["phase"]=="available");
    for(auto v:{"1.9.0","1.10.0","1.11.0-preview.4","1.11.0-preview.5","1.11.0","1.12.1-preview.1","1.12.2-preview.1","1.12.2-preview.2","1.12.2-preview.3","1.12.2","1.12.3-preview.1","1.12.3-preview.8","1.12.3","1.12.4-preview.1"})assert(app::inspectRelease(r,v)["phase"]=="available");
    for(auto v:{"1.12.4","2.0.0-preview.1"})assert(app::inspectRelease(r,v)["phase"]=="current");
    auto rejected=[](J x){try{app::inspectRelease(x,"1.9.0");return false;}catch(...){return true;}};
    for(auto tag:{"v1.11.0-rc","v1.10","v1.11.0.1","v2/../a","v01.10.0"}){auto x=r;x["tag_name"]=tag;assert(rejected(x));}
    for(auto k:{"draft","prerelease"}){auto x=r;x[k]=true;assert(rejected(x));}
    for(auto k:{"browser_download_url","state","name","digest","size"}){auto x=r;x["assets"][0][k]="bad";assert(rejected(x));}
    auto x=r;x["assets"].push_back(asset);assert(rejected(x));
    auto path=std::filesystem::path("build")/"widget.exe";
    J expected={{"bytes",std::filesystem::file_size(path)},{"sha",dashboard::utf(desk::center::hashFile(path))}};
    assert(app::verified(path,expected));expected["sha"]=std::string(64,'0');assert(!app::verified(path,expected));
}
int stopTests(const wstring& distro){
    using namespace dashboard;
    namespace urgent=desk::emergency;
    HKEY hive{};DWORD created{};
    auto branch=L"Software\\PulseStopFixture-"+to_wstring(GetCurrentProcessId());
    assert(!RegCreateKeyExW(HKEY_CURRENT_USER,branch.c_str(),0,nullptr,REG_OPTION_VOLATILE,KEY_ALL_ACCESS,nullptr,&hive,&created));
    assert(created==REG_CREATED_NEW_KEY&&!RegOverridePredefKey(HKEY_CURRENT_USER,hive));
    HKEY fixtureKey{};
    assert(!RegCreateKeyExW(hive,pulse::key,0,nullptr,REG_OPTION_VOLATILE,KEY_ALL_ACCESS,nullptr,&fixtureKey,nullptr));
    RegCloseKey(fixtureKey);
    allowGuest=[](const wstring& name){return !guestBlocked(name);};
    Runtime rt;rt.config.name=L"Demo";rt.config.keep=rt.config.login=rt.config.recover=true;
    rt.armed=rt.relaunch=true;rt.pending=std::async(std::launch::deferred,[]{return Result{Run::Running};});
    urgent::holdRuntime(rt,true);
    assert(rt.paused()&&!rt.armed&&!rt.relaunch&&rt.superseded&&rt.config.keep&&rt.config.login);
    assert(Runtime::heldAt(stored(L"Hold/Demo"),L"another-boot",0));
    Runtime fresh;fresh.config=rt.config;fresh.arm(true,1);assert(!fresh.armed);
    assert(!capture(systemFile(L"cmd.exe"),L"wsl.exe -d Demo --exec /usr/bin/true",true,true));
    fresh.resume();assert(!fresh.paused()&&fresh.armed&&!guestBlocked(L"Demo"));
    blockGuest(L"docker-desktop",true);assert(launchBlocked(L"C:\\Demo\\Docker Desktop.exe"));
    clearGuest(L"docker-desktop");assert(!launchBlocked(L"C:\\Demo\\Docker Desktop.exe"));
    struct SimulatedHost {
        mutable std::atomic_int docker{0},boots{0};
        mutable wstring submitted;
        bool unknown=false;
        bool stopDocker()const{++docker;return true;}
        bool submit(const wstring& cmd)const{submitted=cmd;return true;}
        Output running()const{if(unknown)return {};return std::vector<wstring>{};}
        bool active()const{return false;}
        bool pauseBoot(const wstring&)const{++boots;return false;}
    } fake;
    auto both=urgent::execute({L"",true,true,{L"Demo"}},true,fake);
    assert(both.confirmed&&both.bootErrors.size()==1&&fake.boots==1&&fake.docker==1&&fake.submitted==L"wsl.exe --shutdown");
    assert(urgent::execute({L"",false,true},false,fake).confirmed&&fake.docker==2&&fake.submitted==L"wsl.exe --terminate docker-desktop");
    fake.unknown=true;
    assert(!urgent::execute({L"",true,false},false,fake).confirmed&&fake.docker==2&&fake.submitted==L"wsl.exe --shutdown");
    assert(urgent::command({L"",true,true})==L"wsl.exe --shutdown");
    assert(urgent::command({L"--shutdown"}).empty()&&urgent::command({L"docker-desktop"}).empty());
    assert(urgent::command({L"Example"})==L"wsl.exe --terminate Example");
    assert(!tickToken("1.2")&&!tickToken("1;exit")&&tickToken("42")&&linuxVerb("unknown",0,L"").empty());
    {
        namespace c=desk::center;
        std::istringstream headers("HTTP/1.1 302 Found\r\nContent-Length: 21\r\n\r\nHTTP/2 200\r\ncontent-length: 45678\r\n\r\n");
        assert(c::contentLength(headers)==45678);
        wchar_t self[4096]{};assert(GetModuleFileNameW(nullptr,self,4096)>0);
        std::filesystem::path tempPath;
        {
            c::Scratch temp;tempPath=temp.dir;
            c::progress.begin();c::progress.set("download");
            auto ticket=c::progress.snapshot().at("transfer").get<ULONGLONG>();
            assert(!c::progress.cancel(ticket-1));
            auto fetch=std::async(std::launch::async,[&]{return c::receive(temp.dir/L"image.wsl",L"https://example.org/test",true,self);});
            for(int i=0;i<80&&c::progress.snapshot().at("bytes")==0;i++)Sleep(50);
            assert(c::progress.snapshot().at("bytes")>0);
            assert(c::progress.cancel(ticket)&&!c::progress.cancel(ticket));
            assert(fetch.get()=="cancelled"&&!c::progress.seal());
            assert(std::filesystem::file_size(temp.dir/L"image.wsl")>0);
            c::progress.begin();assert(!c::progress.cancel(ticket));
            c::progress.sample(2000,8000);assert(c::progress.snapshot()["percent"]==25);
            assert(c::progress.seal()&&!c::progress.cancel(ticket+1));
            c::progress.set("");
        }
        assert(!std::filesystem::exists(tempPath));
        std::cout<<"Transfer progress, scoped cancel, cleanup, stale request and registration boundary passed"<<std::endl;
        c::OutputMeter meter;
        string text="Downloading: test 27.";
        meter.accept(text.data(),text.size());meter.accept("4%",2);
        assert(c::progress.snapshot()["stage"]=="download"&&c::progress.snapshot()["percent"]==27);
        meter.accept("Installing:",11);assert(c::progress.snapshot()["percent"]==-1);
        c::OutputMeter local;
        wstring chunk=L"Загрузка 100%\rУстановка 31,8%";
        auto raw=reinterpret_cast<const char*>(chunk.data());
        local.accept(raw,9);local.accept(raw+9,chunk.size()*2-9);
        assert(c::progress.snapshot()["stage"]=="install"&&c::progress.snapshot()["percent"]==31);
        c::progress.set("setup");
        assert(c::execute(systemFile(L"cmd.exe"),L"cmd.exe /d /u /c echo Installing: 53%",true));
        assert(c::progress.snapshot()["stage"]=="install"&&c::progress.snapshot()["percent"]==53);
        c::progress.set("");
    }
    assert(desk::equipment::verifiedSlots(L"msi",L"b460m-a pro",1)==2);
    assert(desk::equipment::verifiedSlots(L"MSI",L"B460M-A PRO (MS-7C88)",2)==2);
    assert(!desk::equipment::verifiedSlots(L"Unknown",L"Unknown",2));
    assert(!desk::equipment::verifiedSlots(L"MSI",L"B460M-A PRO",4));
    assert(desk::admin::permitted(desk::admin::Services,desk::admin::Action::Restart));
    assert(!desk::admin::permitted(desk::admin::Scheduled,desk::admin::Action::Restart));
    if(distro.empty()){
        wchar_t path[MAX_PATH]{};GetModuleFileNameW(nullptr,path,MAX_PATH);
        std::vector<std::shared_ptr<Handle>> children;
        for(int i=0;i<2;i++){
            wstring cmd=L"widget.exe --pulse-child";
            STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
            assert(CreateProcessW(path,cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi));
            CloseHandle(pi.hThread);children.push_back(std::make_shared<Handle>(pi.hProcess));
            FILETIME birth{},finish{},k{},u{};assert(GetProcessTimes(pi.hProcess,&birth,&finish,&k,&u));
            auto id=std::format("p{}-{}",pi.dwProcessId,value(birth));
            assert(!changeProcess(id+"0",pi.dwProcessId,true));
            assert(changeProcess(id,pi.dwProcessId,false,"priority",1));
            assert(GetPriorityClass(pi.hProcess)==BELOW_NORMAL_PRIORITY_CLASS);
            ULONG_PTR affinity{},system{};
            assert(GetProcessAffinityMask(pi.hProcess,&affinity,&system));
            if(GetActiveProcessorGroupCount()==1)assert(changeProcess(id,pi.dwProcessId,false,"affinity",0,affinity&(~affinity+1)));
            assert(changeProcess(id,pi.dwProcessId,false)&&held.contains(id));
            assert(changeProcess(id,pi.dwProcessId,false)&&!held.contains(id));
        }
        for(auto& h:children){
            auto pid=GetProcessId(h->value);FILETIME birth{},finish{},k{},u{};
            assert(GetProcessTimes(h->value,&birth,&finish,&k,&u));
            assert(changeProcess(std::format("p{}-{}",pid,value(birth)),pid,true));
            assert(WaitForSingleObject(h->value,3000)==WAIT_OBJECT_0);
        }
        assert(!changeProcess("p0-0",0,true));
        auto hw=desk::equipment::scan();
        std::cout<<"Hardware: modules "<<hw["ram"]["modules"]<<" firmware "<<hw["ram"]["reported"]<<" verified "<<hw["ram"]["slots"]<<std::endl;
    }else{
        // Opt in only with a uniquely named disposable distro containing the matching marker.
        assert(distro.starts_with(L"PulseLab123-")&&distro.size()==44&&bootName(distro));
        auto exe=systemFile(L"wsl.exe");
        auto marker=capture(exe,prefix(distro)+L"cat /etc/pulse-test",true,true);
        assert(marker&&marker->size()==1&&marker->front()==distro);
        auto proc=std::async(std::launch::async,[&]{
            return capture(exe,prefix(distro)+L"sh -c \"sleep 73 & sleep 74 & sleep 75 & wait\"",true,true,30000);
        });
        Sleep(650);
        auto data=linuxData(distro,false,false);
        std::vector<std::pair<DWORD,string>> ids;
        for(auto& p:data.at("procs"))if(p.at("exe")=="sleep"&&tickToken(p.at("token")))ids.emplace_back(p.at("pid"),p.at("token"));
        std::cout<<"WSL fixture workers "<<ids.size()<<std::endl;
        assert(ids.size()==3);ids.pop_back();
        assert(linuxBatch(distro,{{ids.front().first,"0"}},"kill").empty());
        assert(linuxBatch(distro,ids,"priority",1).size()==2);
        assert(linuxBatch(distro,ids,"affinity",0,L"0").size()==2);
        assert(linuxBatch(distro,ids,"suspend").size()==2&&linuxBatch(distro,ids,"resume").size()==2);
        assert(linuxBatch(distro,ids,"kill").size()==2);
        Sleep(100);assert(linuxBatch(distro,ids,"kill").empty());
        blockGuest(distro,true);
        auto stopped=urgent::run({distro,false,false},false);
        assert(stopped.confirmed&&!runningNow(distro));
        assert(!capture(exe,prefix(distro)+L"true",true,true)&&!runningNow(distro));
        proc.wait();std::cout<<"Live disposable WSL stop and anti-relaunch passed"<<std::endl;
    }
    assert(!RegOverridePredefKey(HKEY_CURRENT_USER,nullptr));RegCloseKey(hive);
    assert(!RegDeleteTreeW(HKEY_CURRENT_USER,branch.c_str()));
    std::cout<<"Stop controls passed"<<std::endl;return 0;
}
int main(int argc,char** argv) {
    if(argc==2&&std::string(argv[1])=="--download-fixture"){
        char block[8192]{};DWORD written=0;
        for(int i=0;i<200;++i){
            if(!WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),block,sizeof(block),&written,nullptr))return 1;
            Sleep(40);
        }
        return 0;
    }
    if(argc==2&&std::string(argv[1])=="--manifest-smoke"){
        namespace c=desk::center;
        c::Scratch temp;c::progress.begin();
        auto file=temp.dir/L"catalog.json";
        auto err=c::receive(file,L"https://raw.githubusercontent.com/microsoft/WSL/master/distributions/DistributionInfo.json",true);
        if(err.size()){std::cerr<<err<<std::endl;return 2;}
        std::ifstream in(file,std::ios::binary);
        auto manifest=dashboard::J::parse(in);
        auto kali=c::microsoftImage(manifest,"kali-linux");
        if(!kali.contains("sha")||!kali.contains("url"))return 3;
        auto measured=c::progress.snapshot();
        if(measured["bytes"]!=std::filesystem::file_size(file))return 4;
        std::cout<<"Microsoft catalog only: "<<measured.dump()<<std::endl;
        return 0;
    }
    if(argc==2&&std::string(argv[1])=="--event-child"){Sleep(5000);return 0;}
    if(argc==2&&std::string(argv[1])=="--pulse-child"){Sleep(30000);return 0;}
    if(argc==2&&std::string(argv[1])=="--stop-test")return stopTests(L"");
    if(argc==3&&std::string(argv[1])=="--stop-fixture")return stopTests(dashboard::wide(argv[2]));
    if(argc==3&&std::string(argv[1])=="--install-check"){
        // Live inventory and real folder probes only. Never dispatch or run an installer.
        dashboard::J request={{"op","install"},{"name",argv[2]},{"path",""}};
        auto used=desk::center::checkTarget(request);
        if(used.value("issue","")!="taken"||used.value("suggest","").empty())return 2;
        request["name"]=used.at("suggest");
        auto fresh=desk::center::checkTarget(request);
        if(fresh.at("issue")!="")return 3;
        auto existing=desk::center::disk(dashboard::wide(argv[2]));
        if(!existing.contains("location"))return 4;
        request["path"]=existing.at("location");
        if(desk::center::checkTarget(request).at("issue")!="owned")return 5;
        std::cout<<"Existing name refused, available suggestion "<<request["name"]<<", original storage protected"<<std::endl;
        return 0;
    }
    if(argc==2&&std::string(argv[1])=="--validate-workflow"){
        std::string line;
        if(!std::getline(std::cin,line)||line.size()>48000)return 2;
        auto item=dashboard::J::parse(line,nullptr,false);
        if(!desk::flow::validChain(item))return 3;
        item["on"]=true;
        return desk::flow::validChain(item)?0:4;
    }
    if(argc==2&&std::string(argv[1])=="--setup-smoke"){
        dashboard::J requestDelete={{"op","delete"},{"backup",""},{"machine","Lab"},{"match","Lab"},{"withoutBackup",true}};
        if(!desk::center::deleteWithoutBackup(requestDelete))return 3;
        for(auto patch:{dashboard::J{{"op","move"}},dashboard::J{{"match","lab"}},dashboard::J{{"backup","invalid"}},dashboard::J{{"withoutBackup",false}}}){
            auto bad=requestDelete;bad.update(patch);if(desk::center::deleteWithoutBackup(bad))return 4;
        }
        requestDelete.erase("backup");if(desk::center::deleteWithoutBackup(requestDelete))return 5;
        namespace wizard=desk::firstRun;
        auto t=wizard::tools();
        bool platform=wizard::availableWSL();
        std::cout<<"Setup probe: WSL "<<platform<<" WinGet "<<!t.winget.empty()<<" Docker Desktop "<<!t.docker.empty()<<std::endl;
        if(!platform)return 1;
        auto images=desk::center::listOnline(dashboard::J::array()).at("items");
        auto request=wizard::command(t,"distribution",true,L"Ubuntu",images);
        std::cout<<"Microsoft images "<<images.size()<<" Ubuntu command available "<<!request.file.empty()<<std::endl;
        return request.file.empty()?2:0;
    }
    if(argc==3&&std::string(argv[1])=="--mock-admin")
        return desk::admin::serve(dashboard::wide(argv[2]),[](const desk::admin::Request& r,HANDLE)->DWORD{
            assert(desk::admin::valid(r)&&wstring(r.name)==L"Fixture");
            return ERROR_CANCELLED;
        });
    if(argc==2&&std::string(argv[1])=="--cache-smoke"){
        namespace a=desk::archive;
        DWORD pid=GetCurrentProcessId();
        auto path=std::filesystem::absolute(L"build")/(L"chart-fixture-"+std::to_wstring(pid)+L".dat");
        assert(!std::filesystem::exists(path));
        Handle mapping(CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(graphs::Ring),graphs::channel(pid).c_str()));
        assert(mapping.value&&GetLastError()!=ERROR_ALREADY_EXISTS);
        auto ring=static_cast<graphs::Ring*>(MapViewOfFile(mapping.value,FILE_MAP_WRITE,0,0,sizeof(graphs::Ring)));assert(ring);
        const auto now=graphs::now();
        for(int i=0;i<17000;++i){
            graphs::Point point{now-i*graphs::spacing,{float(i%90),9,2,1,1,31,20,11,16,10,1,1,31,-1}};
            ring->write(point);
        }
        auto& service=desk::admin::persistent::state;
        service.owned=service.running=true;service.pid=pid;
        a::initialized=true;a::openFile(path);assert(a::file.value);
        auto begin=GetTickCount64();a::copy(begin,true);auto imported=GetTickCount64()-begin;
        assert(a::boot&&a::collect(900).size()>=175);
        a::detach();UnmapViewOfFile(ring);mapping.reset();a::file.reset();
        a::local=std::make_unique<graphs::Ring>();begin=GetTickCount64();a::openFile(path);
        auto warm=a::encode(a::collect(900),900,true,false,false);auto preload=GetTickCount64()-begin;
        assert(!warm.empty()&&a::collect(86400).size()==17000);
        begin=GetTickCount64();
        auto all=a::encode(a::collect(86400),86400,true,true,false);
        auto duration=GetTickCount64()-begin;
        auto envelope=dashboard::J::parse(dashboard::utf(all));
        assert(envelope["graphCache"]["rows"].size()==17000&&envelope["graphCache"]["rows"].back()[0]==now);
        a::cleared=now;assert(a::collect(86400).empty());
        a::file.reset();assert(DeleteFileW(path.c_str()));
        std::cout<<"Aggregate sensor cache (17000 rows) import "<<imported<<" ms, reopen + 15 min "<<preload<<" ms, full encode "<<duration<<" ms"<<std::endl;
        return 0;
    }
    if(argc==2&&std::string(argv[1])=="--hardware-smoke"){
        dashboard::Sampler overview;
        auto initial=overview.read(false,3);
        assert(initial["rows"].empty()&&!initial["leaders"].empty()&&initial["volumes"].is_array());
        auto silent=overview.read(false);
        assert(!silent.contains("leaders")&&!silent.contains("volumes"));
        Sleep(5100);
        auto active=overview.read(false,3);
        assert(active["rows"].empty()&&!active["leaders"].empty());
        std::cout<<"Overview sensors: ";
        for(auto& p:active.at("leaders")){
            assert(!p.contains("path")&&!p.contains("pid")&&p.at("value")>=0);
            std::cout<<p.at("key")<<" ";
        }
        std::cout<<active.at("volumes").size()<<" fixed volumes"<<std::endl;
        auto info=desk::equipment::scan();
        std::cout<<"Detected CPU packages "<<info["cpu"].size()<<", memory modules "<<info["ram"]["modules"]<<" / "<<info["ram"]["slots"]<<", disks "<<info["disks"].size()<<", adapters "<<info["network"].size()<<", GPUs "<<info["gpu"].size()<<std::endl;
        for(auto& d:info["disks"])std::cout<<d["media"]<<" "<<d["bus"]<<", letters "<<d.at("letters").get<std::string>().size()/3<<std::endl;
        return info["cpu"].empty()||info["disks"].empty()||info["gpu"].empty()||!info["ram"]["modules"].get<int>();
    }
    {
        auto t=graphs::now();auto b=t/graphs::spacing;
        auto ring=std::make_unique<graphs::Ring>();
        auto point=graphs::capture(dashboard::J{{"cpu",28},{"total",16.0},{"memory",7.5},{"gpu",52},{"up",0.125}},t);
        assert(point.valid(t)&&!point.valid(t+graphs::day));
        ring->write(point);
        auto first=ring->read(b,t);
        assert(first.time==t&&first.values[1]==7.5f&&first.values[2]==-1&&first.values[5]==52);
        auto packed=desk::archive::pack(first);
        assert(packed.size()==15&&packed[3].is_null()&&packed[5]==0.125);
        point.time+=graphs::day;ring->write(point);
        assert(!ring->read(b,t).time&&ring->read(b+graphs::capacity,point.time).time==point.time);
        point.values[0]=101;assert(!point.valid(point.time));
        point.values[0]=NAN;assert(!point.valid(point.time));
    }
    awakeTests();
    updateTests();
    if(argc==2&&std::string(argv[1])=="--awake-smoke"){
        // Use the fixture thread only. No settings are written or power plans changed.
        constexpr EXECUTION_STATE sys=ES_CONTINUOUS|ES_SYSTEM_REQUIRED;
        auto& powerPlan=desk::awake::currentPlan;
        {
            using namespace desk;
            assert(awake::choice(5200)["enabled"]==false&&awake::choice(5211)["mode"]==0);
            assert(awake::choice(5216)["minutes"]==240&&awake::choice(5202)["index"]==0);
            auto popup=CreatePopupMenu();awake::menuItems(popup);
            assert(GetMenuItemCount(popup)==2&&GetMenuItemCount(GetSubMenu(popup,1))==9);
            assert((GetMenuState(GetSubMenu(popup,0),5200,MF_BYCOMMAND)&MF_CHECKED)!=0);
            auto& item=powerPlan.rules[1];item.mode=1;item.minutes=15;
            auto time=awake::now();item.until=time+900;awake::lastTime=0;awake::updateMenu();
            assert(awake::title(1,time).ends_with(L"00:15:00"));
            assert((GetMenuState(GetSubMenu(popup,1),5212,MF_BYCOMMAND)&MF_CHECKED)!=0);
            item={};awake::root=nullptr;DestroyMenu(popup);
            admin::Request req{};req.previous=3;wcscpy_s(req.name,L"Example");
            assert(admin::valid(req)&&admin::peer(GetCurrentProcess())&&admin::protectedName(L"RpcSs"));
            req.action=admin::Action::RunOff;assert(!admin::valid(req));
            req.action=admin::Action::Manual;req.previous=1;assert(!admin::valid(req));
        }
        desk::awake::unlocked=true;
        powerPlan.rules[0].until=-1;
        desk::awake::refresh();
        assert(!desk::awake::failedRequest&&SetThreadExecutionState(sys)==sys);
        powerPlan.rules[1].until=-1;
        desk::awake::refresh();
        assert(!desk::awake::failedRequest&&SetThreadExecutionState(sys|ES_DISPLAY_REQUIRED)==(sys|ES_DISPLAY_REQUIRED));
        desk::awake::session(false);
        assert(SetThreadExecutionState(sys)==sys);
        desk::awake::stop();
        assert(SetThreadExecutionState(ES_CONTINUOUS)==ES_CONTINUOUS);
        std::cout<<"Awake requests, lock transition and cleanup passed"<<std::endl;
        return 0;
    }
    if(argc==2&&std::string(argv[1])=="--check-release"){
        try{
            auto info=desk::updates::check();
            std::cout<<info.at("phase")<<" "<<info.at("tag")<<std::endl;
            return 0;
        }catch(...){return 1;}
    }
    centerTests();
    if(argc==2&&std::string(argv[1])=="--test-stdio")return isolatedMigration(true);
    if(argc==2&&std::string(argv[1])=="--migration-test")return isolatedMigration();
    if(argc==2&&std::string(argv[1])=="--read-center")return readCenter();
    if(argc==2&&std::string(argv[1])=="--read-feeds"){
        dashboard::J feeds=dashboard::J::array();
        for(auto& src:desk::center::suggestions)feeds.push_back({{"url",desk::center::api(src)},{"on",true}});
        auto data=desk::center::listOnline(feeds);
        int n=0;
        for(auto& row:data["items"])if(row.contains("sha")){
            ++n;std::cout<<row["title"]<<" · "<<row["bytes"]<<std::endl;
        }
        return n==2?0:1;
    }
    graphicsTests();
    ruleTests();
    libraryTests();
    modeTests();
    if(argc==2&&std::string(argv[1])=="--dashboard-smoke")return liveDashboard();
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
    if(argc==2&&std::string(argv[1])=="--tile-fixture"){
        russian=true;compact=false;
        prefs=Preferences{};prefs.mask=63;
        sample.cpu=31;sample.memory=66;sample.total=16ull<<30;sample.available=5500ull<<20;
        sample.network=Traffic{420000,17600};
        auto images=desk::tileImages(0);
        assert(images["segments"].size()==6&&images["segments"][4][3]==1&&images["segments"][5][3]==2);
        std::ofstream("build/tile-fixture.json")<<dashboard::J{{"layout",desk::options()},{"tileImages",images}};
        return 0;
    }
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
            auto imageSet=desk::tileImages(1);
            assert(imageSet["tile"]==1&&imageSet["cardWidth"]==(compact?264:367));
            assert(imageSet["strip"].get<std::string>().starts_with("iVBOR")&&imageSet["card"].get<std::string>().starts_with("iVBOR"));
            assert(imageSet["width"]==bandWidth&&imageSet["segments"].size()==band.size());
            assert(desk::tileImages(6).is_null()&&desk::tileImages(-1).is_null());
            assert(current==0&&miniUI.hit(MAKELPARAM(24*dpi/96,(compact?96:259)*dpi/96))==Machines);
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
