#pragma once
#include "telemetry.hpp"
namespace dashboard {
struct PausedThreads {
    std::vector<std::shared_ptr<Handle>> threads;
    ~PausedThreads(){for(auto& t:threads)ResumeThread(t->value);}
};
inline std::map<string,std::unique_ptr<PausedThreads>> held;
inline bool ownProcess(HANDLE p) {
    BOOL critical=TRUE;
    if(!IsProcessCritical(p,&critical)||critical)return false;
    Handle token;
    if(!OpenProcessToken(p,TOKEN_QUERY,&token.value))return false;
    std::vector<BYTE> data(1024);
    DWORD size{};
    if(!GetTokenInformation(token.value,TokenUser,data.data(),DWORD(data.size()),&size))return false;
    wchar_t* sid{};
    if(!ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(data.data())->User.Sid,&sid))return false;
    bool same=userSid()==sid;LocalFree(sid);
    return same;
}
inline bool changeProcess(const string& id,DWORD pid,bool end,const string& op="",int level=0,ULONG_PTR mask=0) {
    bool tune=op=="priority"||op=="affinity";
    bool closeWindow=op=="close";
    if(!end&&!tune&&!closeWindow&&held.contains(id)){held.erase(id);return true;}
    DWORD session{},mine{};
    if(pid<=4||pid==GetCurrentProcessId()||!ProcessIdToSessionId(pid,&session)||
        !ProcessIdToSessionId(GetCurrentProcessId(),&mine)||session!=mine)return false;
    Handle h(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|(end?PROCESS_TERMINATE:tune?PROCESS_SET_INFORMATION:0),FALSE,pid));
    FILETIME birth{},finish{},k{},u{};
    if(!h.value||!GetProcessTimes(h.value,&birth,&finish,&k,&u)||
       id!=std::format("p{}-{}",pid,value(birth))||!ownProcess(h.value))return false;
    auto file=std::filesystem::path(pathOf(h.value)).filename().wstring();
    for(auto denied:{L"explorer.exe",L"WslPulse.exe",L"msedgewebview2.exe",L"wsl.exe",L"wslhost.exe",L"conhost.exe"})
        if(!_wcsicmp(file.c_str(),denied))return false;
    if(closeWindow){
        struct Request {DWORD pid;bool sent=false;} request{pid};
        EnumWindows([](HWND w,LPARAM arg)->BOOL{
            auto& req=*reinterpret_cast<Request*>(arg);DWORD owner{};
            GetWindowThreadProcessId(w,&owner);
            if(owner==req.pid&&IsWindowVisible(w)&&!GetWindow(w,GW_OWNER))
                req.sent|=PostMessageW(w,WM_CLOSE,0,0)!=FALSE;
            return TRUE;
        },reinterpret_cast<LPARAM>(&request));
        return request.sent;
    }
    if(op=="priority"){
        constexpr DWORD levels[]={IDLE_PRIORITY_CLASS,BELOW_NORMAL_PRIORITY_CLASS,NORMAL_PRIORITY_CLASS,ABOVE_NORMAL_PRIORITY_CLASS,HIGH_PRIORITY_CLASS};
        return level>=0&&level<5&&SetPriorityClass(h.value,levels[level]);
    }
    if(op=="affinity"){
        DWORD_PTR current{},system{};
        return mask&&GetActiveProcessorGroupCount()==1&&GetProcessAffinityMask(h.value,&current,&system)&&
            !(mask&~system)&&SetProcessAffinityMask(h.value,mask);
    }
    if(end){bool ok=TerminateProcess(h.value,1)!=0;if(ok)held.erase(id);return ok;}
    Handle list(CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0));
    THREADENTRY32 e{sizeof(e)};
    if(!Thread32First(list.value,&e))return false;
    auto pause=std::make_unique<PausedThreads>();
    do {
        if(e.th32OwnerProcessID!=pid)continue;
        auto t=std::make_shared<Handle>(OpenThread(THREAD_SUSPEND_RESUME|THREAD_QUERY_LIMITED_INFORMATION,FALSE,e.th32ThreadID));
        if(!t->value||GetProcessIdOfThread(t->value)!=pid||SuspendThread(t->value)==DWORD(-1))return false;
        pause->threads.push_back(t);
    }while(Thread32Next(list.value,&e));
    if(pause->threads.empty())return false;
    held[id]=std::move(pause);return true;
}
inline bool tickToken(const string& token){
    return !token.empty()&&token.size()<=20&&token.find_first_not_of("0123456789")==string::npos;
}
inline wstring linuxVerb(const string& op,int level,const wstring& cpus){
    if(op=="priority"&&level>=0&&level<5){
        constexpr int nice[]={15,5,0,-5,-10};
        return L"/usr/bin/renice -n "+to_wstring(nice[level])+L" -p $p";
    }
    if(op=="affinity"&&!cpus.empty()&&cpus.size()<=190&&cpus.find_first_not_of(L"0123456789,")==wstring::npos)
        return L"/usr/bin/taskset -apc "+cpus+L" $p";
    if(op=="kill")return L"kill -KILL $p";
    if(op=="close")return L"kill -TERM $p";
    if(op=="suspend")return L"kill -STOP $p";
    if(op=="resume")return L"kill -CONT $p";
    return {};
}
// Only validated numbers enter this fixed shell program. Group by distro so
// a batch of hundreds of PIDs needs just one guest operation per distro.
inline std::set<DWORD> linuxBatch(const wstring& machine,const std::vector<std::pair<DWORD,string>>& targets,
                                  const string& op,int level=0,const wstring& cpus=L"",bool root=false){
    std::set<DWORD> ok;
    auto verb=linuxVerb(op,level,cpus);
    if(!eligible(machine)||guestBlocked(machine)||verb.empty()||!runningNow(machine))return ok;
    wstring args;
    for(auto& [pid,token]:targets)if(pid>1&&pid<=4194304&&tickToken(token))
        args+=L" "+to_wstring(pid)+L":"+wide(token);
    if(args.empty()||args.size()>30000)return ok;
    auto cmd=L"wsl.exe -d "+machine+(root?L" -u root":L"")+L" --exec /bin/sh -c \"for pair do p=${pair%:*}; born=${pair#*:}; "
        L"read -r x < /proc/$p/stat || continue; x=${x##*) }; set -- $x; "
        L"test x${20} = x$born || continue; ("+verb+L") >/dev/null && echo $p; done; exit 0\" pulse"+args;
    auto linesOut=capture(systemFile(L"wsl.exe"),cmd,true,true,15000);
    if(linesOut)for(auto& line:*linesOut)ok.insert(wcstoul(line.c_str(),nullptr,10));
    return ok;
}
inline bool signalLinux(const wstring& machine,DWORD pid,const string& token,bool end,bool resume) {
    return linuxBatch(machine,{{pid,token}},end?"kill":resume?"resume":"suspend").contains(pid);
}
}
