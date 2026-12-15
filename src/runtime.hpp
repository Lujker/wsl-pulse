#pragma once
#include "windows.hpp"
#include <future>
#include <format>

namespace pulse {
struct Policy {
    wstring name;
    bool login=false,keep=false,recover=false;
    int delay=15;
    Plan services;
    wstring link;
    bool active() const {return login || keep;}
    bool valid() const {
        return eligible(name) && delay>=0 && delay<=300 && (!recover || keep) &&
            (link.empty() || !active()) && (services.empty() || (services.size()<=8 && safeForLogin(services)));
    }
    wstring encode() const {
        return std::to_wstring(int(login)+2*int(keep)+4*int(recover))+L" "+std::to_wstring(delay)+L"\n"+
            link+L"\n"+serialize(services);
    }
    static Policy decode(const wstring& machine,const wstring& text) {
        Policy p;p.name=machine;
        auto a=text.find(L'\n'),b=text.find(L'\n',a+1);
        if(a==wstring::npos || b==wstring::npos) return p;
        int bits{};
        if(!(std::wistringstream(text.substr(0,a))>>bits>>p.delay)) return p;
        p.login=(bits&1)!=0;p.keep=(bits&2)!=0;p.recover=(bits&4)!=0;
        p.link=text.substr(a+1,b-a-1);
        p.services=parsePlan(text.substr(b+1));
        if(!p.valid() || p.encode()!=text) {p=Policy{};p.name=machine;}
        return p;
    }
    static Policy read(const wstring& name) {
        auto data=stored(L"Runtime/"+name);
        Policy p=decode(name,data);
        if(data.empty()) {
            LoginJob old;old.load();
            if(old.enabled && old.machine==name && old.valid()) {
                p.login=true;p.delay=std::array{0,15,30,60}[std::min(setting(L"LoginDelay",1),3ul)];
                if(old.scenario) p.services=parsePlan(old.approved);
            }
        }
        auto managed=stored(L"ManagedDistribution");
        if(!managed.empty() && !_wcsicmp(name.c_str(),managed.c_str()) &&
            (data.empty() || stored(L"Takeover/"+name)!=stored(L"ManagedTask") || stored(L"ManagedTask").empty())) {
            p.login=p.keep=p.recover=false;p.link=stored(L"ManagedTask");
            if(p.link.empty()) p.link=L"External";
        }
        return p;
    }
    bool save() const {
        if(!valid()) return false;
        storeText(L"Runtime/"+name,encode());
        return stored(L"Runtime/"+name)==encode();
    }
};
inline wstring bootStamp() {
    DWORD id{},bytes=sizeof(id);
    if(RegGetValueW(HKEY_LOCAL_MACHINE,L"SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Memory Management\\PrefetchParameters",
        L"BootId",RRF_RT_REG_DWORD,nullptr,&id,&bytes)==ERROR_SUCCESS) return std::to_wstring(id);
    // Round the estimated boot time if the system has no Prefetch counter.
    FILETIME now{};GetSystemTimeAsFileTime(&now);
    static wstring token=std::to_wstring((value(now)/10000-GetTickCount64()+30000)/60000);
    return token;
}
inline void recordEvent(const wstring& machine,const wstring& event) {
    SYSTEMTIME t;GetLocalTime(&t);
    auto entry=std::format(L"{:02}/{:02} {:02}:{:02}:{:02}  {}  ·  {}",t.wDay,t.wMonth,t.wHour,t.wMinute,t.wSecond,machine,event);
    auto recent=lines(stored(L"StartupHistory"));
    for(size_t i=0;i<std::min<size_t>(recent.size(),39);++i) entry+=L"\n"+recent[i];
    storeText(L"StartupHistory",entry);
}
// cat blocks on a private pipe. Closing this process's writer sends EOF without
// touching other WSL clients or leaving an orphaned infinite sleep.
struct Lease {
    Handle input,process;
    bool alive() const {return process.value && WaitForSingleObject(process.value,0)==WAIT_TIMEOUT;}
    bool hold(const wstring& name) {
        if(!eligible(name) || process.value) return false;
        SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
        Handle reader;
        if(!CreatePipe(&reader.value,&input.value,&sa,0) || !SetHandleInformation(input.value,HANDLE_FLAG_INHERIT,0)) return false;
        Handle sink(CreateFileW(L"NUL",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,0,nullptr));
        if(sink.value==INVALID_HANDLE_VALUE) return false;
        STARTUPINFOW si{};si.cb=sizeof(si);si.dwFlags=STARTF_USESTDHANDLES;
        si.hStdInput=reader.value;si.hStdError=si.hStdOutput=sink.value;
        auto cmd=L"wsl.exe -d "+name+L" --exec /bin/cat";
        PROCESS_INFORMATION pi{};
        if(!CreateProcessW(systemFile(L"wsl.exe").c_str(),cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,
            nullptr,nullptr,&si,&pi)) return false;
        process.value=pi.hProcess;CloseHandle(pi.hThread);
        return WaitForSingleObject(process.value,500)==WAIT_TIMEOUT;
    }
};
enum class Run { Idle, Pending, Starting, Running, Paused, Stopped, Failed, Unhealthy, Conflict, Checking, Ready, Stopping };
struct Result {
    Run state=Run::Failed;
    std::shared_ptr<Lease> lease;
    wstring detail;
};
inline bool servicesReady(const Policy& p) {
    if(p.services.empty()) return true;
    if(!runningNow(p.name)) return false;
    auto cmd=prefix(p.name)+L"systemctl --user show --property=ActiveState --value --";
    for(auto& step:p.services) cmd+=L" "+step.unit.name;
    auto out=capture(systemFile(L"wsl.exe"),cmd,true,true);
    return out && out->size()==p.services.size() && std::all_of(out->begin(),out->end(),[](auto& v){return v==L"active";});
}
inline Result startRuntime(Policy p,bool health) {
    if(!p.valid() || !p.link.empty() || IsUserAnAdmin() || Policy::read(p.name).encode()!=p.encode()) return {Run::Conflict};
    auto inv=inspect();
    auto found=std::find_if(inv.entries.begin(),inv.entries.end(),[&](auto& d){return d.name==p.name;});
    if(!inv.known || found==inv.entries.end()) return {Run::Failed};
    if(!health && found->running && !p.keep && p.services.empty()) return {Run::Running};
    if(health && !found->running) return {Run::Stopped};
    Result result{Run::Running};
    if(!health && p.keep) {
        result.lease=std::make_shared<Lease>();
        if(!result.lease->hold(p.name)) return {Run::Failed};
    } else if(!found->running && !capture(systemFile(L"wsl.exe"),prefix(p.name)+L"true",true,true,30000)) return {Run::Failed};
    if(p.services.empty()) return result;
    if(health && servicesReady(p)) return result;
    if(!health) {
        for(int i=0;i<10;++i) {
            if(!runningNow(p.name)) return {Run::Failed};
            auto ready=capture(systemFile(L"wsl.exe"),prefix(p.name)+L"systemctl --user is-active default.target",true,true);
            if(ready && !ready->empty() && ready->front()==L"active") break;
            Sleep(1000);
        }
    }
    if(!health || p.recover) {
        if(Policy::read(p.name).encode()!=p.encode()) return {Run::Conflict};
        auto done=executePlan(p.name,p.services);
        if(done.done!=p.services.size()) {
            result.state=Run::Unhealthy;result.detail=done.failed;return result;
        }
    }
    if(!servicesReady(p)) result.state=Run::Unhealthy;
    return result;
}
struct Runtime {
    Policy config;
    Run state=Run::Idle;
    bool armed=false;
    ULONGLONG due=0;
    unsigned failures=0;
    std::shared_ptr<Lease> lease;
    std::future<Result> pending;
    bool paused() const {return stored(L"Hold/"+config.name)==bootStamp();}
    void arm(bool signIn,ULONGLONG now) {
        if(paused()) {state=Run::Paused;return;}
        if(config.keep || (signIn && config.login)) {
            armed=true;state=Run::Pending;due=now+1000*config.delay;
        }
    }
    void suspend(bool release) {
        armed=false;lease.reset();state=Run::Paused;
        storeText(L"Hold/"+config.name,bootStamp());
        if(release) {
            state=Run::Stopping;
            pending=std::async(std::launch::async,[name=config.name]()->Result {
                if(!eligible(name) || IsUserAnAdmin()) return {Run::Failed};
                auto list=query(true);
                if(!list) return {Run::Failed};
                if(std::find(list->begin(),list->end(),name)==list->end()) return {Run::Paused};
                return {capture(systemFile(L"wsl.exe"),L"wsl.exe --terminate "+name,true,true,30000)?Run::Paused:Run::Failed};
            });
        }
    }
    void resume() {
        storeText(L"Hold/"+config.name,L"");state=Run::Pending;armed=true;due=0;failures=0;
    }
    static unsigned retrySeconds(unsigned failures) {return 15u<<std::min(failures,4u);}
};
}
