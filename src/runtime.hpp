#pragma once
#include "windows.hpp"
#include <future>
#include <format>
#include <winhttp.h>
#pragma comment(lib,"winhttp.lib")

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
            (link.empty() || !active()) && services.size()<=profileLimit && parsePlan(serialize(services),true).size()==services.size() &&
            std::all_of(services.begin(),services.end(),[](auto& step){return step.action==Change::Start && addressable(step.unit);});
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
        p.services=parsePlan(text.substr(b+1),true);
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
inline bool guestBlocked(const wstring& name){
    auto tag=stored(L"StopBarrier/"+name);
    return tag==L"manual"||(!tag.empty()&&tag==bootStamp());
}
inline void blockGuest(const wstring& name,bool manual){
    auto tag=manual?L"manual":bootStamp();
    storeText(L"StopBarrier/"+name,tag);
    storeText(L"Hold/"+name,tag);
}
inline void clearGuest(const wstring& name){
    storeText(L"StopBarrier/"+name,L"");
    storeText(L"Hold/"+name,L"");
}
inline void recordEvent(const wstring& machine,const wstring& event) {
    SYSTEMTIME t;GetLocalTime(&t);
    auto entry=std::format(L"{:02}/{:02} {:02}:{:02}:{:02}  {}  ·  {}",t.wDay,t.wMonth,t.wHour,t.wMinute,t.wSecond,machine,event);
    auto recent=lines(stored(L"StartupHistory"));
    for(auto& c:entry)if(c==L'\n'||c==L'\r')c=L' ';
    if(entry.size()>1600)entry.resize(1600);
    for(size_t i=0;i<std::min<size_t>(recent.size(),199)&&entry.size()+recent[i].size()<320000;++i)entry+=L"\n"+recent[i];
    storeText(L"StartupHistory",entry);
}
// cat blocks on a private pipe. Closing this process's writer sends EOF without
// touching other WSL clients or leaving an orphaned infinite sleep.
struct Lease {
    Handle input,process;
    bool alive() const {return process.value && WaitForSingleObject(process.value,0)==WAIT_TIMEOUT;}
    bool hold(const wstring& name) {
        if(!eligible(name) || guestBlocked(name) || process.value) return false;
        SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
        Handle reader;
        if(!CreatePipe(&reader.value,&input.value,&sa,0) || !SetHandleInformation(input.value,HANDLE_FLAG_INHERIT,0)) return false;
        Handle sink(CreateFileW(L"NUL",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,0,nullptr));
        if(sink.value==INVALID_HANDLE_VALUE) return false;
        STARTUPINFOW si{};si.cb=sizeof(si);si.dwFlags=STARTF_USESTDHANDLES;
        si.hStdInput=reader.value;si.hStdError=si.hStdOutput=sink.value;
        auto cmd=L"wsl.exe -d "+name+L" --exec /bin/cat";
        PROCESS_INFORMATION pi{};
        if(guestBlocked(name)||!CreateProcessW(systemFile(L"wsl.exe").c_str(),cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,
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
inline bool economy(const Policy& p) {
    return stored(L"Economy/"+p.name)==bootStamp() &&
        std::any_of(p.services.begin(),p.services.end(),[](auto& step){return step.optional;});
}
inline Plan required(const Policy& p) {
    auto list=p.services;
    if(economy(p)) std::erase_if(list,[](auto& s){return s.optional;});
    return list;
}
using States=std::map<wstring,wstring>;
inline States queryStates(const wstring& machine,const Plan& plan) {
    States states;
    if(!eligible(machine) || !runningNow(machine)) return {};
    for(bool user:{true,false}) {
        auto cmd=prefix(machine)+L"systemctl "+(user?L"--user ":L"--system ")+
            L"show --no-pager --property=ActiveState --value --";
        std::vector<wstring> ids;
        for(auto& step:plan) if(step.unit.user==user) {
            if(!addressable(step.unit)) return {};
            ids.push_back(step.unit.id());cmd+=L" "+step.unit.name;
        }
        if(ids.empty()) continue;
        auto out=capture(systemFile(L"wsl.exe"),cmd,true,true,12000);
        if(!out || out->size()!=ids.size()) continue;
        for(size_t i=0;i<ids.size();++i) states[ids[i]]=out->at(i);
    }
    return states;
}
inline bool servicesReady(const Policy& p) {
    auto plan=required(p);
    if(plan.empty()) return true;
    auto states=queryStates(p.name,plan);
    return std::all_of(plan.begin(),plan.end(),[&](auto& step){return states[step.unit.id()]==L"active";});
}
inline Plan missingSteps(const Plan& plan,const States& states) {
    Plan out;
    for(auto& step:plan) {
        auto it=states.find(step.unit.id());
        if(it==states.end() || (it->second!=L"active" && it->second!=L"activating")) out.push_back(step);
    }
    return out;
}
inline bool profileHttp(DWORD port) {
    if(!port || port>65535) return false;
    auto close=[](HINTERNET h){if(h) WinHttpCloseHandle(h);};
    using Http=std::unique_ptr<void,decltype(close)>;
    Http session(WinHttpOpen(L"WSL Pulse",WINHTTP_ACCESS_TYPE_NO_PROXY,nullptr,nullptr,0),close);
    if(!session || !WinHttpSetTimeouts(session.get(),1500,1500,1800,1800)) return false;
    Http connection(WinHttpConnect(session.get(),L"127.0.0.1",INTERNET_PORT(port),0),close);
    if(!connection) return false;
    Http request(WinHttpOpenRequest(connection.get(),L"GET",L"/",nullptr,nullptr,nullptr,0),close);
    DWORD policy=WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_AUTHENTICATION|WINHTTP_DISABLE_COOKIES;
    DWORD status{},n=sizeof(status);
    return request && WinHttpSetOption(request.get(),WINHTTP_OPTION_DISABLE_FEATURE,&policy,sizeof(policy)) &&
        WinHttpSendRequest(request.get(),nullptr,0,nullptr,0,0,0) && WinHttpReceiveResponse(request.get(),nullptr) &&
        WinHttpQueryHeaders(request.get(),WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&status,&n,nullptr)
        && status==200;
}
inline bool profileListener(const Policy& p,DWORD port) {
    if(!port || port>65535 || !runningNow(p.name)) return false;
    auto linesOut=capture(systemFile(L"wsl.exe"),prefix(p.name)+L"ss -H -ltn sport = :"+std::to_wstring(port),true,true);
    if(!linesOut) return false;
    auto endpoint=L"127.0.0.1:"+std::to_wstring(port);
    for(auto& row:*linesOut) if(row.find(endpoint)!=wstring::npos) return true;
    return false;
}
// Optional, read-only snapshot from a local network monitor. Bits describe
// endpoint checks, not service states. Ignore stale samples and future timestamps.
inline bool recentSample(Number now,Number stamp) {
    return stamp && stamp<=now && now-stamp<=90ULL*10000000;
}
inline std::optional<DWORD> networkChecks() {
    auto root=L"SOFTWARE\\WSL Pulse\\Network\\"+userSid();
    DWORD flags{},size=sizeof(flags);
    if(RegGetValueW(HKEY_LOCAL_MACHINE,root.c_str(),L"Flags",RRF_RT_REG_DWORD,nullptr,&flags,&size)!=ERROR_SUCCESS) return {};
    Number stamp{};size=sizeof(stamp);
    if(RegGetValueW(HKEY_LOCAL_MACHINE,root.c_str(),L"Stamp",RRF_RT_REG_QWORD,nullptr,&stamp,&size)!=ERROR_SUCCESS) return {};
    wchar_t status[32]{};size=sizeof(status);
    if(RegGetValueW(HKEY_LOCAL_MACHINE,root.c_str(),L"Status",RRF_RT_REG_SZ,nullptr,status,&size)!=ERROR_SUCCESS ||
       wcscmp(status,L"Active")) return {};
    FILETIME now{};GetSystemTimeAsFileTime(&now);
    if(!recentSample(value(now),stamp)) return {};
    return flags;
}
inline Output profileReport(const Policy& p,bool ru) {
    if(!runningNow(p.name)) return std::vector<wstring>{p.name+(ru?L" · Выкл.":L" · Off")};
    auto states=queryStates(p.name,p.services);
    std::vector<wstring> out{p.name+(economy(p)?(ru?L" · Экономия":L" · Eco"):(ru?L" · Обычный":L" · Normal"))};
    for(auto& s:p.services) {
        auto& state=states[s.unit.id()];
        out.push_back((state.empty()?L"?":state==L"active"?L"+":L"-")+s.unit.id());
    }
    auto web=setting((L"HttpPort/"+p.name).c_str(),0),listener=setting((L"Listener/"+p.name).c_str(),0);
    if(web) out.push_back((profileHttp(web)?L"+HTTP ":L"-HTTP ")+std::to_wstring(web));
    if(listener) out.push_back((profileListener(p,listener)?L"+TCP ":L"-TCP ")+std::to_wstring(listener));
    auto reverse=setting((L"ReversePort/"+p.name).c_str(),0);
    if(reverse) out.push_back((profileListener(p,reverse)?L"+TCP ":L"-TCP ")+std::to_wstring(reverse));
    if(setting((L"NetworkChecks/"+p.name).c_str(),0)) {
        auto flags=networkChecks();
        auto check=[&](DWORD bits,const wchar_t* label){
            out.push_back(wstring(!flags?L"?":(*flags&bits)==bits?L"+":L"-")+label);
        };
        check(3,L"SSH · LAN");
        check(4,ru?L"HTTP · приложение":L"HTTP · app");
        check(8,ru?L"HTTPS · через прокси":L"HTTPS · via proxy");
    }
    return out;
}
// Stop timers before their dependencies. Restore only previously active units on failure.
inline bool stopGroup(const Policy& p,bool optionalOnly) {
    if(!p.valid() || !p.link.empty() || IsUserAnAdmin() || Policy::read(p.name).encode()!=p.encode()) return false;
    auto states=queryStates(p.name,p.services);
    if(states.size()!=p.services.size()) return false;
    Plan stop,restore;
    for(auto& step:p.services) {
        if(optionalOnly && !step.optional) continue;
        auto& state=states[step.unit.id()];
        if(state==L"inactive" || state==L"failed") continue;
        if(state!=L"active") return false;
        stop.push_back({step.unit,Change::Stop});restore.push_back(step);
    }
    auto rank=[](const Step& s){return s.unit.name.ends_with(L".timer")?0:s.unit.user?1:2;};
    std::stable_sort(stop.begin(),stop.end(),[&](auto& a,auto& b){return rank(a)<rank(b);});
    auto done=executePlan(p.name,stop);
    bool ok=done.done==stop.size();
    if(ok && optionalOnly) {
        auto now=queryStates(p.name,p.services);
        for(auto& step:p.services) {
            auto& status=now[step.unit.id()];
            if(step.optional?(status!=L"inactive" && status!=L"failed"):status!=L"active") ok=false;
        }
        auto http=setting((L"HttpPort/"+p.name).c_str(),0),tcp=setting((L"Listener/"+p.name).c_str(),0);
        auto reverse=setting((L"ReversePort/"+p.name).c_str(),0);
        if((http && !profileHttp(http)) || (tcp && !profileListener(p,tcp)) ||
           (reverse && !profileListener(p,reverse))) ok=false;
    }
    if(ok && !optionalOnly) {
        ok=capture(systemFile(L"wsl.exe"),prefix(p.name)+L"sync",true,true,30000).has_value() &&
            capture(systemFile(L"wsl.exe"),L"wsl.exe --terminate "+p.name,true,true,60000).has_value();
    }
    if(!ok && runningNow(p.name)) executePlan(p.name,restore);
    return ok;
}
inline Result startRuntime(Policy p,bool health,const std::set<wstring>& omit) {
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
    const auto revision=p.encode();
    std::erase_if(p.services,[&](const auto& step){return step.optional&&omit.contains(step.unit.id());});
    if(p.services.empty()) return result;
    if(health && servicesReady(p)) return result;
    if(!health) {
        for(int i=0;i<60;++i) {
            if(!runningNow(p.name)) return {Run::Failed};
            auto ready=capture(systemFile(L"wsl.exe"),prefix(p.name)+L"systemctl --user is-active default.target",true,true);
            if(ready && !ready->empty() && ready->front()==L"active") break;
            Sleep(1000);
        }
    }
    if(!health || p.recover) {
        if(Policy::read(p.name).encode()!=revision) return {Run::Conflict};
        auto plan=required(p);
        auto missing=missingSteps(plan,queryStates(p.name,plan));
        auto done=executePlan(p.name,missing);
        if(done.done!=missing.size()) {
            result.state=Run::Unhealthy;result.detail=done.failed;return result;
        }
    }
    if(!servicesReady(p)) result.state=Run::Unhealthy;
    return result;
}
struct Runtime {
    Policy config;
    Run state=Run::Idle;
    bool armed=false,relaunch=false;
    ULONGLONG due=0;
    bool superseded=false;
    unsigned failures=0;
    std::shared_ptr<Lease> lease;
    std::future<Result> pending;
    static unsigned long long clockSeconds() {
        FILETIME now{}; GetSystemTimeAsFileTime(&now);
        return (ULONGLONG(now.dwHighDateTime)<<32 | now.dwLowDateTime)/10000000;
    }
    static bool heldAt(const wstring& tag,const wstring& boot,ULONGLONG now) {
        return tag==L"manual" || (!tag.empty()&&tag==boot) ||
            (tag.starts_with(L"until:")&&_wcstoui64(tag.c_str()+6,nullptr,10)>now);
    }
    bool paused() const {return guestBlocked(config.name)||heldAt(stored(L"Hold/"+config.name),bootStamp(),clockSeconds());}
    void holdFor(int minutes) {
        storeText(L"Hold/"+config.name,minutes<0?L"manual":minutes==0?bootStamp():
            L"until:"+std::to_wstring(clockSeconds()+60ull*minutes));
    }
    void checkExpiry() {
        if(armed || pending.valid())return;
        auto tag=stored(L"Hold/"+config.name);
        if(tag.starts_with(L"until:")&&!heldAt(tag,bootStamp(),clockSeconds()))resume();
    }
    void arm(bool signIn,ULONGLONG now) {
        if(paused()) {state=Run::Paused;return;}
        if(stored(L"Hold/"+config.name).starts_with(L"until:")){resume();return;}
        if(config.keep || (signIn && config.login)) {
            armed=true;state=Run::Pending;due=now+1000*config.delay;
        }
    }
    void suspend(bool release,bool restart=false) {
        relaunch=restart;
        armed=false;lease.reset();state=Run::Paused;
        storeText(L"Hold/"+config.name,bootStamp());
        if(release) {
            state=Run::Stopping;
            pending=std::async(std::launch::async,[name=config.name,policy=config]()->Result {
                if(!eligible(name) || IsUserAnAdmin()) return {Run::Failed};
                auto list=query(true);
                if(!list) return {Run::Failed};
                if(std::find(list->begin(),list->end(),name)==list->end()) return {Run::Paused};
                return {stopGroup(policy,false)?Run::Paused:Run::Failed};
            });
        }
    }
    void resume() {
        clearGuest(config.name);state=Run::Pending;armed=true;due=0;failures=0;
    }
    static unsigned retrySeconds(unsigned failures) {return 15u<<std::min(failures,4u);}
};
}
