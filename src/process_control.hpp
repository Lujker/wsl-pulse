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
inline bool changeProcess(const string& id,DWORD pid,bool end) {
    if(!end&&held.contains(id)){held.erase(id);return true;}
    DWORD session{},mine{};
    if(pid<=4||pid==GetCurrentProcessId()||!ProcessIdToSessionId(pid,&session)||
        !ProcessIdToSessionId(GetCurrentProcessId(),&mine)||session!=mine)return false;
    Handle h(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|(end?PROCESS_TERMINATE:0),FALSE,pid));
    FILETIME birth{},finish{},k{},u{};
    if(!h.value||!GetProcessTimes(h.value,&birth,&finish,&k,&u)||
       id!=std::format("p{}-{}",pid,value(birth))||!ownProcess(h.value))return false;
    auto file=std::filesystem::path(pathOf(h.value)).filename().wstring();
    for(auto denied:{L"explorer.exe",L"WslPulse.exe",L"msedgewebview2.exe",L"wsl.exe",L"wslhost.exe",L"conhost.exe"})
        if(!_wcsicmp(file.c_str(),denied))return false;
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
inline bool signalLinux(const wstring& machine,DWORD pid,const string& token,bool end,bool resume) {
    if(!eligible(machine)||!runningNow(machine)||pid<2||pid>4194304)return false;
    auto exe=systemFile(L"wsl.exe"),cmd=prefix(machine);
    auto check=capture(exe,cmd+L"env LC_ALL=C ps -p "+to_wstring(pid)+L" -o lstart=",true,true);
    if(!check||check->size()!=1)return false;
    auto time=check->front();std::erase(time,L' ');
    if(utf(time)!=token)return false;
    auto verb=end?L"TERM":resume?L"CONT":L"STOP";
    return capture(exe,cmd+L"kill -"+verb+L" "+to_wstring(pid),true,true).has_value();
}
}
