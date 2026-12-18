#pragma once
#include "telemetry.hpp"

namespace dashboard {
inline constexpr wchar_t ruleKey[]=L"Rules.v1";
inline bool localApp(const wstring& path) {
    return path.size()>6&&path[1]==L':'&&path[2]==L'\\'&&
        path.find_first_of(L"\"\r\n")==wstring::npos&&!_wcsicmp(path.c_str()+path.size()-4,L".exe")&&
        GetDriveTypeW(path.substr(0,3).c_str())==DRIVE_FIXED&&GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES;
}
inline Plan service(const J& rule) {
    auto name=wide(rule.value("unit",""));
    auto p=parsePlan(L"0"+name);
    if(p.size()!=1||p.front().unit.id()!=name)return {};
    return p;
}
inline int winState(const string& id){
    if(id.empty()||id.size()>1024||id.find_first_of("\\/")!=string::npos||id.find('\0')!=string::npos)return -1;
    auto scm=OpenSCManagerW(nullptr,nullptr,SC_MANAGER_CONNECT);
    if(!scm)return -1;
    auto serviceHandle=OpenServiceW(scm,wide(id).c_str(),SERVICE_QUERY_STATUS);
    CloseServiceHandle(scm);
    if(!serviceHandle)return -1;
    SERVICE_STATUS state{};
    bool ok=QueryServiceStatus(serviceHandle,&state)!=FALSE;
    CloseServiceHandle(serviceHandle);
    if(!ok||!(state.dwServiceType&SERVICE_WIN32))return -1;
    return state.dwCurrentState==SERVICE_RUNNING?1:state.dwCurrentState==SERVICE_STOPPED?0:-1;
}
inline bool validRule(const J& r) {
    try {
        auto check=[&](const char* k,int lo,int hi){
            return r.at(k).is_number_integer()&&r.at(k)>=lo&&r.at(k)<=hi;
        };
        if(!r.is_object()||!r.at("on").is_boolean()||r.dump().size()>(r.contains("graph")?48000u:4096u)||
           !check("t",0,7)||!check("a",0,6)||!check("next",-1,6)||!check("c",0,4)||
           !check("limit",1,100)||!check("script",0,2)||
           r.at("name").get<string>().empty())return false;
        int t=r["t"],c=r["c"],a=r["a"],b=r["next"];
        if(t==7&&(!r.contains("graph")||!r.value("windows",false)||c!=0))return false;
        bool unit=t==2||c==3||a==1||b==1;
        if(r.value("windows",false)){
            if(r.at("machine")!=""||t==6||(c!=0&&c!=2&&c!=3)||a<1||a>3||(b!=-1&&(b<1||b>3)))return false;
            if(unit){
                auto id=r.at("unit").get<string>();
                if(id.empty()||id.size()>1024||id.find_first_of("\\/\r\n")!=string::npos||id.find('\0')!=string::npos)return false;
            }
        }else if(!eligible(wide(r.at("machine")))||(unit&&service(r).empty()))return false;
        if(t==1){
            auto clock=r.at("time").get<string>();
            if(clock.size()!=5||clock[2]!=':'||clock.find_first_not_of("0123456789:")!=string::npos||
               clock.find_last_of(':')!=2||clock.find(':')!=2||clock.substr(0,2)>"23"||clock.substr(3)>"59")return false;
        }
        auto app=wide(r.value("app",""));
        if((a==3||b==3)&&!localApp(app))return false;
        auto watched=r.value("triggerApp",r.value("app",""));
        if(t==4&&(watched.empty()||watched.size()>1024))return false;
        return true;
    } catch(...) {return false;}
}
struct Event {
    bool first=true,up=false,app=false,pressure=false;
    int serviceActive=-1;
    ULONGLONG cooldown{};
    string clock;
};
inline bool eventMatches(const J& r,Event& last,bool login,bool wake,bool up,bool app,int memory,int active,const string& minute,ULONGLONG now) {
    // Manual workflows have no automatic source, including the first sign-in tick.
    if(r.at("t")==7)return false;
    const bool pressure=memory>r.at("limit").get<int>();
    const bool fired[]={last.first&&login,minute==r.value("time","")&&minute!=last.clock,
        active==0&&last.serviceActive==1,!last.first&&pressure&&!last.pressure,
        !last.first&&app&&!last.app,wake,!last.first&&!last.up&&up};
    const bool cond[]={true,!up,memory>r.at("limit").get<int>(),active==0,up};
    last.first=false;last.up=up;last.app=app;last.pressure=pressure;last.clock=minute;
    if(active>=0)last.serviceActive=active;
    if(!fired[r.at("t").get<int>()]||!cond[r.at("c").get<int>()]||now<last.cooldown)return false;
    last.cooldown=now+60000;
    return true;
}
inline bool appRunning(const wstring& app) {
    Handle h(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0));
    PROCESSENTRY32W e{sizeof(e)};
    if(!Process32FirstW(h.value,&e))return false;
    auto file=std::filesystem::path(app).filename().wstring();
    do{
        if(_wcsicmp(e.szExeFile,file.c_str()))continue;
        if(app==file)return true;
        Handle proc(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,e.th32ProcessID));
        if(proc.value&&!_wcsicmp(app.c_str(),pathOf(proc.value).c_str()))return true;
    }while(Process32NextW(h.value,&e));
    return false;
}
inline int activeState(const J& r){
    if(r.value("windows",false))return winState(r.at("unit"));
    auto plan=service(r);
    if(plan.empty())return -1;
    auto states=queryStates(wide(r.at("machine")),plan);
    auto state=states[plan[0].unit.id()];
    return state==L"active"?1:(state==L"inactive"||state==L"failed")?0:-1;
}
inline bool launchBlocked(const wstring& path){
    auto leaf=std::filesystem::path(path).filename().wstring();
    if(!_wcsicmp(leaf.c_str(),L"Docker Desktop.exe")||!_wcsicmp(leaf.c_str(),L"docker.exe"))return guestBlocked(L"docker-desktop");
    if(!_wcsicmp(leaf.c_str(),L"wsl.exe")){
        auto list=query(false);
        return !list||std::any_of(list->begin(),list->end(),guestBlocked);
    }
    return false;
}
inline bool launchApp(const wstring& app){
    if(launchBlocked(app))return false;
    if(!localApp(app))return false;
    STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
    wstring args=L"\""+app+L"\"";
    if(!CreateProcessW(app.c_str(),args.data(),nullptr,nullptr,FALSE,0,nullptr,
        std::filesystem::path(app).parent_path().c_str(),&si,&pi))return false;
    CloseHandle(pi.hThread);CloseHandle(pi.hProcess);return true;
}
inline wstring homeArchiveFolder(){
    PWSTR folder{};
    if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&folder)))return {};
    wstring dir=wstring(folder)+L"\\WSL Pulse\\Backups";CoTaskMemFree(folder);
    return dir;
}
inline wstring script(int kind,const Policy& p,bool ru) {
    if(!eligible(p.name)||!runningNow(p.name))return L"WSL offline";
    if(kind==1){
        static std::mutex lock;
        std::unique_lock gate(lock,std::try_to_lock);
        auto dir=homeArchiveFolder();
        if(!gate.owns_lock()||dir.empty())return L"Backup failed";
        if(!CreateDirectoryW(dir.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS)return L"Backup failed";
        SYSTEMTIME tm{};GetLocalTime(&tm);
        auto finalPath=dir+L"\\"+(bootName(p.name)?p.name:L"home")+std::format(L"~{:04}{:02}{:02}-{:02}{:02}{:02}.tar.gz",tm.wYear,tm.wMonth,tm.wDay,tm.wHour,tm.wMinute,tm.wSecond);
        auto path=finalPath+L".partial";
        if(GetFileAttributesW(finalPath.c_str())!=INVALID_FILE_ATTRIBUTES)return L"Backup failed";
        auto dst=capture(systemFile(L"wsl.exe"),prefix(p.name)+L"wslpath -a \""+path+L"\"",true,true);
        if(!dst||dst->size()!=1||dst->front().empty()||dst->front()[0]!='/'||
            dst->front().find_first_of(L"\"\r\n")!=wstring::npos||GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES)return L"Backup failed";
        auto res=capture(systemFile(L"wsl.exe"),prefix(p.name)+L"tar -czf \""+dst->front()+L"\" -C /home .",true,true,900000);
        return res&&MoveFileW(path.c_str(),finalPath.c_str())?finalPath:L"Backup incomplete";
    }
    auto report=kind==2?capture(systemFile(L"wsl.exe"),prefix(p.name)+L"ss -H -lntu",true,true):profileReport(p,ru);
    if(!report)return L"Check failed";
    wstring text;
    for(auto& line:*report){if(!text.empty())text+=L" · ";text+=line;if(text.size()>1100)break;}
    return text.empty()?L"No results":text;
}
}
