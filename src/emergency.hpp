// Runs independently of the normal work queue. No service stop, sync, or UI-thread waits.
namespace emergency {
struct Request {
    wstring target;
    bool all=false,docker=false;
    std::vector<wstring> machines;
    wstring label() const {return all?(docker?L"WSL + Docker Desktop":L"WSL"):docker?L"Docker Desktop":target;}
};
struct Result {
    wstring label;
    bool confirmed=false;
    std::vector<wstring> bootErrors;
};
std::vector<std::future<Result>> jobs;
std::set<wstring> external;
std::set<wstring> bootErrors;
std::set<wstring> stopping;
std::vector<std::future<std::pair<wstring,bool>>> bootJobs;
void scheduleBoot(const wstring& m,bool hold){
    if(!bootName(m)||(!hold&&stored(L"BootPaused/"+m).empty()&&!bootErrors.contains(m)&&bootJobs.empty()))return;
    bootJobs.emplace_back(std::async(std::launch::async,[m,hold]{return std::make_pair(m,setBootHold(m,hold));}));
}
wstring command(const Request& req){
    if(req.all)return L"wsl.exe --shutdown";
    if(!eligible(req.target))return {};
    return L"wsl.exe --terminate "+req.target;
}
void holdRuntime(Runtime& rt,bool manual){
    rt.armed=false;rt.relaunch=false;rt.superseded=rt.pending.valid();
    rt.state=Run::Paused;rt.lease.reset();
    blockGuest(rt.config.name,manual);
}
bool desktopActive(){
    return appRunning(L"com.docker.backend.exe")||appRunning(L"Docker Desktop.exe");
}
bool dockerStop(const wstring& cli){
    if(!desktopActive())return true;
    return !cli.empty()&&capture(cli,L"docker.exe desktop stop --force --detach",true,true,6500).has_value();
}
struct Platform {
    bool stopDocker()const{return dockerStop(workspace::dockerClient());}
    bool submit(const wstring& cmd)const{return !cmd.empty()&&capture(systemFile(L"wsl.exe"),cmd,true,true,15000).has_value();}
    Output running()const{return query(true);}
    bool active()const{return desktopActive();}
    bool pauseBoot(const wstring& m)const{return setBootHold(m,true);}
};
template<class Host>
Result execute(const Request& req,bool manual,const Host& host){

    Result result{req.label()};
    std::future<bool> docker;
    if(req.docker)docker=std::async(std::launch::async,[&host]{return host.stopDocker();});
    bool submitted=true;
    if(req.all||!req.docker)submitted=host.submit(command(req));
    else if(req.docker)host.submit(L"wsl.exe --terminate docker-desktop");
    if(req.docker){
        bool dockerAccepted=docker.get();
        submitted=dockerAccepted&&submitted;
    }
    if(manual)for(auto& m:req.machines)if(!host.pauseBoot(m))result.bootErrors.push_back(m);
    // Desktop's status subcommand can fail once it has exited. Check both the
    // backend and the guest without waking Docker or opening a Linux session.
    for(int i=0;i<12;++i){
        auto list=host.running();
        bool gone=list&&(req.all?list->empty():req.docker?
            std::find(list->begin(),list->end(),L"docker-desktop")==list->end():
            std::find(list->begin(),list->end(),req.target)==list->end());
        if(req.docker&&host.active())gone=false;
        if(gone){result.confirmed=true;break;}
        if(!list||!submitted)break;
        Sleep(250);
    }
    return result;
}
Result run(Request req,bool manual){return execute(req,manual,Platform{});}
void stop(const J& j,bool trayRequest=false){
    auto scope=j.at("scope").get<string>();
    if(scope!="all"&&scope!="both"&&scope!="docker"&&scope!="one")return;
    Request req;
    req.all=scope=="all"||scope=="both";req.docker=scope=="both"||scope=="docker";
    if(scope=="one"){
        req.target=wide(j.at("machine"));
        if(!available(req.target))return;
    }
    bool manual=setting(L"ManualStop",1)!=0;
    auto text=req.label()+tr(L"\nForce stop now? Unsaved changes may be lost.",L"\nЗавершить сейчас? Несохранённые данные могут быть потеряны.")+
        (manual?tr(L"\nPulse will pause automatic starts until manual start.",L"\nАвтозапуск Pulse на паузе до ручного запуска."):
                tr(L"\nPulse will pause until reboot.",L"\nПауза Pulse до перезагрузки."));
    if(setting(L"ConfirmEmergency",1)&&!trayRequest&&!approve(text))return;
    if(stopping.contains(req.label()))return;
    if(!req.docker||req.all)for(auto& [m,rt]:runtimes)if(req.all||m==req.target){
        req.machines.push_back(m);
        holdRuntime(rt,manual);
        external.erase(m);
        std::erase_if(queue,[&](auto& e){return e.first.value("machine","")==utf(m);});
        std::erase_if(suspended,[&](auto& it){return it.second.machine==m;});
        for(auto& [id,t]:console::sessions)if(t->machine==m)t->stop=true;
        if(workspace::machine==m)workspace::scan.cancel=true;
    }
    if(req.docker||req.all)blockGuest(L"docker-desktop",manual);
    if(flow::running&&flow::cursor<flow::planSteps().size()){
        auto& step=flow::planSteps().at(flow::cursor);
        auto m=wide(step.value("machine",""));
        if((!m.empty()&&guestBlocked(m))||(step.value("kind","")=="app"&&
            (req.docker||req.all)&&std::filesystem::path(wide(step.value("name",""))).filename()==L"Docker Desktop.exe"))
            flow::cancelled=true;
    }
    stopping.insert(req.label());
    jobs.emplace_back(std::async(std::launch::async,run,req,manual));
    recordEvent(req.label(),tr(L"Force stop requested",L"Принудительная остановка запрошена"));
    nextScan=nextLinux=nextMetrics=0;
    notice(req.label()+tr(L" · Stopping…",L" · Завершение…"));
}
void tick(){
    std::erase_if(jobs,[](auto& f){
        if(!done(f))return false;
        auto r=f.get();stopping.erase(r.label);
        auto msg=r.label+(r.confirmed?tr(L" · Stopped",L" · Остановлено"):
            tr(L" · Stop not confirmed. Check external launchers.",L" · Остановка не подтверждена. Проверьте внешние запуски."));
        for(auto& m:r.bootErrors)bootErrors.insert(m);
        if(!r.bootErrors.empty())msg+=tr(L" Boot task requires permission.",L" Нужны права на задачу загрузки.");
        recordEvent(r.label,msg);
        if(primary.visible())notice(msg);else balloon(msg);
        nextScan=nextMetrics=0;scanScheduler();return true;
    });
    std::erase_if(bootJobs,[](auto& f){
        if(!done(f))return false;
        auto [m,ok]=f.get();
        if(ok&&stored(L"BootPaused/"+m)==L"yes"&&stored(L"Hold/"+m)!=L"manual"){
            // A rapid manual start overtook a pending scheduler update.
            ok=setBootHold(m,false);
        }
        if(!ok){bootErrors.insert(m);record(m,tr(L"Boot task needs permission",L"Нужны права на задачу загрузки"));}
        else bootErrors.erase(m);
        scanScheduler();return true;
    });
    if(!stopping.empty()||!inventory.known)return;
    for(auto& d:inventory.entries){
        if(!d.running||!guestBlocked(d.name)){external.erase(d.name);continue;}
        if(auto it=runtimes.find(d.name);it!=runtimes.end()&&it->second.pending.valid())continue;
        if(external.insert(d.name).second)
            recordEvent(d.name,tr(L"Running during pause. Check external startup sources.",L"Работает во время паузы. Проверьте внешние источники запуска."));
    }
}
}
void emergencyMenu(int id){
    J req={{"cmd","emergency"},{"scope",id==5232?"docker":"one"}};
    if(id>=5300){
        auto i=size_t(id-5300);
        if(i>=inventory.entries.size())return;
        req["machine"]=utf(inventory.entries[i].name);
    }
    if(!setting(L"ConfirmEmergency",1)){emergency::stop(req,true);return;}
    if(!show(0))return;
    primary.inbox.push_back(req);
    if(ready)PostMessageW(window,WM_APP+89,0,0);
}
