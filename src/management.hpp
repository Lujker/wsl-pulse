#pragma once
#include "rules.hpp"
#include <winsvc.h>
#include <set>
#pragma comment(lib,"advapi32.lib")

namespace dashboard {
struct ServiceHandle {
    SC_HANDLE h;
    ~ServiceHandle(){if(h)CloseServiceHandle(h);}
};
// Read metadata from a local executable only. Never return the command line or its arguments.
inline wstring executableOf(wstring command){
    wchar_t expanded[32768]{};
    auto len=ExpandEnvironmentStringsW(command.c_str(),expanded,32768);
    if(!len||len>32768)return {};
    command=expanded;
    auto first=command.find_first_not_of(L" \t");
    if(first==wstring::npos)return {};
    command.erase(0,first);
    if(command.starts_with(L"\"")){
        auto end=command.find(L'"',1);if(end==wstring::npos)return {};
        command=command.substr(1,end-1);
    }else{
        auto lower=command;CharLowerBuffW(lower.data(),DWORD(lower.size()));
        auto end=lower.find(L".exe");if(end==wstring::npos)return {};
        if(end+4<lower.size()&&lower[end+4]!=L' '&&lower[end+4]!=L'\t')return {};
        command.resize(end+4);
    }
    if(!localApp(command))return {};
    return command;
}
struct ServiceImages {
    std::map<wstring,string> images;
    std::map<string,string> batch;
    void append(J& row,const wstring& path){
        if(path.empty())return;
        auto name=std::filesystem::path(path).filename().wstring();
        row["exe"]=utf(name);
        if(!_wcsicmp(name.c_str(),L"svchost.exe"))return;
        if(!images.contains(path)&&images.size()<512)images[path]=appIcon(path);
        if(auto it=images.find(path);it!=images.end()&&!it->second.empty()){
            auto id=utf(path);
            row["image"]=id;batch[id]=it->second;
        }
    }
};
inline J windowsServices(){
    Apartment thread;
    static ServiceImages icons;
    icons.batch.clear();
    ServiceHandle scm{OpenSCManagerW(nullptr,nullptr,SC_MANAGER_ENUMERATE_SERVICE|SC_MANAGER_CONNECT)};
    if(!scm.h)return nullptr;
    J rows=J::array();
    std::vector<BYTE> buffer(256*1024),config(8192);
    DWORD resume=0,needed{},count{};
    for(;;){
        BOOL complete=EnumServicesStatusExW(scm.h,SC_ENUM_PROCESS_INFO,SERVICE_WIN32,SERVICE_STATE_ALL,
            buffer.data(),DWORD(buffer.size()),&needed,&count,&resume,nullptr);
        if(!complete&&(GetLastError()!=ERROR_MORE_DATA||!count))return nullptr;
        auto list=reinterpret_cast<ENUM_SERVICE_STATUS_PROCESSW*>(buffer.data());
        for(DWORD i=0;i<count;++i){
            auto& svc=list[i];auto& status=svc.ServiceStatusProcess;
            ServiceHandle detail{OpenServiceW(scm.h,svc.lpServiceName,SERVICE_QUERY_CONFIG)};
            auto cfg=reinterpret_cast<QUERY_SERVICE_CONFIGW*>(config.data());
            DWORD mode=detail.h&&QueryServiceConfigW(detail.h,cfg,DWORD(config.size()),&needed)?cfg->dwStartType:99;
            wstring path=mode==99?L"":executableOf(cfg->lpBinaryPathName?cfg->lpBinaryPathName:L"");
            J dependencies=J::array();
            if(mode!=99&&cfg->lpDependencies)for(auto p=cfg->lpDependencies;*p;p+=wcslen(p)+1)dependencies.push_back(utf(p));
            string description;
            if(detail.h&&QueryServiceConfig2W(detail.h,SERVICE_CONFIG_DESCRIPTION,config.data(),DWORD(config.size()),&needed)){
                auto text=reinterpret_cast<SERVICE_DESCRIPTIONW*>(config.data())->lpDescription;
                if(text&&text[0]!=L'@')description=utf(text);
            }
            rows.push_back({{"deps",dependencies},{"description",description},{"id",utf(svc.lpServiceName)},{"name",utf(svc.lpDisplayName)},
                {"pid",status.dwProcessId},{"state",status.dwCurrentState},{"mode",mode},
                {"stop",bool(status.dwControlsAccepted&SERVICE_ACCEPT_STOP)}});
            if((mode==SERVICE_AUTO_START||mode==SERVICE_DEMAND_START)&&!path.empty()){
                wchar_t dir[MAX_PATH]{};auto chars=GetWindowsDirectoryW(dir,MAX_PATH);
                if(chars&&chars<MAX_PATH&&_wcsnicmp(dir,path.c_str(),chars)){
                    ServiceHandle writable{OpenServiceW(scm.h,svc.lpServiceName,SERVICE_CHANGE_CONFIG)};
                    rows.back()["changeable"]=writable.h!=nullptr;
                }
            }
            if(mode==SERVICE_AUTO_START){
                SERVICE_DELAYED_AUTO_START_INFO delayed{};
                if(QueryServiceConfig2W(detail.h,SERVICE_CONFIG_DELAYED_AUTO_START_INFO,reinterpret_cast<LPBYTE>(&delayed),sizeof(delayed),&needed))
                    rows.back()["delayed"]=delayed.fDelayedAutostart!=FALSE;
            }
            icons.append(rows.back(),path);
        }
        if(complete)return {{"rows",std::move(rows)},{"icons",icons.batch}};
    }
}
inline wstring windowsControl(wstring name,bool start,bool ru,bool restart=false){
    ServiceHandle scm{OpenSCManagerW(nullptr,nullptr,SC_MANAGER_CONNECT)};
    ServiceHandle svc{scm.h?OpenServiceW(scm.h,name.c_str(),restart?(SERVICE_START|SERVICE_STOP|SERVICE_QUERY_STATUS):start?SERVICE_START:SERVICE_STOP):nullptr};
    SERVICE_STATUS state{};
    if(svc.h&&restart){
        if(!ControlService(svc.h,SERVICE_CONTROL_STOP,&state))return name+L" · Windows "+to_wstring(GetLastError());
        for(int i=0;i<100&&state.dwCurrentState==SERVICE_STOP_PENDING;i++){
            Sleep(100);if(!QueryServiceStatus(svc.h,&state))break;
        }
        if(state.dwCurrentState!=SERVICE_STOPPED)return name+L" · Windows "+to_wstring(ERROR_TIMEOUT);
        start=true;
    }
    if(svc.h&&(start?StartServiceW(svc.h,0,nullptr):ControlService(svc.h,SERVICE_CONTROL_STOP,&state)))
        return name+(ru?L" · Запрос принят":L" · Request accepted");
    auto code=GetLastError();
    if(code==ERROR_ACCESS_DENIED)return name+(ru?L" · Недостаточно прав":L" · Access denied");
    return name+L" · Windows "+to_wstring(code);
}
inline wstring shortcutExe(const std::filesystem::path& path,bool metadataOnly=false){
    ComPtr<IShellLinkW> link;ComPtr<IPersistFile> file;
    if(FAILED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&link)))||
       FAILED(link.As(&file))||FAILED(file->Load(path.c_str(),STGM_READ)))return {};
    wchar_t target[MAX_PATH]{},args[2048]{};
    // Never replay command lines or silently strip required shortcut arguments.
    if(link->GetPath(target,MAX_PATH,nullptr,SLGP_RAWPATH)!=S_OK||
       (!metadataOnly&&(FAILED(link->GetArguments(args,2048))||*args)))return {};
    return target;
}
inline J appCatalog(bool startupOnly=false,const J& managed=J::array()){
    Apartment apt;
    namespace fs=std::filesystem;
    J apps=J::array(),external=J::array();
    std::set<wstring> seen;
    auto startupInfo=[&](const wstring& name,const string& source,const wstring& command){
        J row={{"name",utf(name)},{"source",source}};
        auto path=executableOf(command);
        if(!path.empty()){
            row["png"]=appIcon(path);row["publisher"]=appName(path,L"CompanyName");
            row["exe"]=utf(std::filesystem::path(path).filename().wstring());
        }
        external.push_back(std::move(row));
    };
    auto add=[&](const wstring& path,bool running){
        if(!localApp(path)||apps.size()>=750)return;
        auto id=path;CharLowerBuffW(id.data(),DWORD(id.size()));
        if(id.ends_with(L"\\wslpulse.exe")||!seen.insert(id).second)return;
        auto title=appName(path);
        apps.push_back({{"name",title.empty()?utf(fs::path(path).stem().wstring()):title},
            {"path",utf(path)},{"publisher",appName(path,L"CompanyName")},{"running",running},{"png",appIcon(path)}});
    };
    if(startupOnly){
        for(auto& row:managed)if(row.is_object()&&row.contains("path")&&row["path"].is_string())
            add(wide(row["path"]),false);
    }else{
        Handle processes(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0));
        PROCESSENTRY32W entry{sizeof(entry)};
        if(Process32FirstW(processes.value,&entry))do{
            DWORD session{};
            if(!ProcessIdToSessionId(entry.th32ProcessID,&session)||!session)continue;
            Handle proc(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,entry.th32ProcessID));
            if(proc.value)add(pathOf(proc.value),true);
        }while(Process32NextW(processes.value,&entry));
    }
    for(auto folder:{&FOLDERID_Programs,&FOLDERID_CommonPrograms,&FOLDERID_Startup,&FOLDERID_CommonStartup}){
        bool startup=folder==&FOLDERID_Startup||folder==&FOLDERID_CommonStartup;
        if(startupOnly&&!startup)continue;
        PWSTR dir{};
        if(FAILED(SHGetKnownFolderPath(*folder,0,nullptr,&dir)))continue;
        std::error_code ec;
        fs::recursive_directory_iterator it(dir,fs::directory_options::skip_permission_denied,ec);
        CoTaskMemFree(dir);
        for(int n=0;!ec&&it!=fs::recursive_directory_iterator()&&n<3000;++n,it.increment(ec)){
            auto path=it->path();
            if(startup||it.depth()>5||(GetFileAttributesW(path.c_str())&FILE_ATTRIBUTE_REPARSE_POINT))it.disable_recursion_pending();
            if(!it->is_regular_file(ec)||path.filename()==L"desktop.ini")continue;
            if(startup){
                auto target=!_wcsicmp(path.extension().c_str(),L".lnk")?shortcutExe(path,true):path.wstring();
                startupInfo(path.stem().wstring(),folder==&FOLDERID_Startup?"Startup":"Common startup",target);
                external.back()["file"]=utf(path.filename().wstring());
            }
            else if(!_wcsicmp(path.extension().c_str(),L".lnk"))add(shortcutExe(path),false);
        }
    }
    for(int viewIndex=0;viewIndex<3;viewIndex++){
        auto root=viewIndex==0?HKEY_CURRENT_USER:HKEY_LOCAL_MACHINE;
        HKEY run{};
        if(RegOpenKeyExW(root,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,KEY_QUERY_VALUE|(viewIndex==2?KEY_WOW64_32KEY:0),&run))continue;
        for(DWORD i=0;i<512;++i){
            wchar_t name[512]{};DWORD len=512;
            auto rc=RegEnumValueW(run,i,name,&len,nullptr,nullptr,nullptr,nullptr);
            if(rc==ERROR_NO_MORE_ITEMS)break;
            if(!rc&&len){
                wchar_t value[4096]{};DWORD bytes=sizeof(value);
                if(RegGetValueW(run,nullptr,name,RRF_RT_REG_SZ|RRF_RT_REG_EXPAND_SZ|RRF_NOEXPAND,nullptr,value,&bytes))value[0]=0;
                startupInfo(name,viewIndex==0?"HKCU · Run":viewIndex==1?"HKLM · Run":"HKLM · Run32",value);
            }
        }
        RegCloseKey(run);
    }
    return {{"apps",apps},{"external",external}};
}
inline constexpr wchar_t startupKey[]=L"StartupApps.v1";
inline bool validEntry(const J& e){
    try{
        return e.is_object()&&e.size()==3&&e.at("on").is_boolean()&&e.at("delay").is_number_integer()&&
            e["delay"]>=0&&e["delay"]<=3600&&e.at("path").get<string>().size()<2048&&
            e["path"].get<string>().find('\0')==string::npos&&localApp(wide(e.at("path")));
    }catch(...){return false;}
}
}
