// Optional, explicitly installed Windows service. Only a fixed embedded image
// is deployed. Neither command-line paths nor per-user configuration supply code.
namespace persistent {
struct State {
    bool installed{},owned{},compatible{},running{},automatic{};
    DWORD pid{},granted{},error{};
    bool usable()const{return owned&&compatible&&running&&automatic&&pid;}
    bool operator==(const State&)const=default;
};
wstring directory(){
    wchar_t path[MAX_PATH]{};DWORD len=sizeof(path);
    if(RegGetValueW(HKEY_LOCAL_MACHINE,L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion",L"ProgramFilesDir",RRF_RT_REG_SZ,nullptr,path,&len)||!path[0])return {};
    return wstring(path)+L"\\WSL Pulse Privileged";
}
wstring clientHash(){
    static const auto digest=center::hashFile(imageOf(GetCurrentProcess()));
    return digest;
}
wstring prefix(){
    auto folder=directory();auto sid=userSid();
    if(folder.empty()||sid.empty())return {};
    return L"\""+folder+L"\\WslPulseService.exe\" --service "+sid+L" ";
}
State inspect(){
    State s;
    ServiceHandle scm{OpenSCManagerW(nullptr,nullptr,SC_MANAGER_CONNECT)};
    if(!scm.h){s.error=GetLastError();return s;}
    ServiceHandle svc{OpenServiceW(scm.h,serviceId,SERVICE_QUERY_CONFIG|SERVICE_QUERY_STATUS)};
    if(!svc.h){auto rc=GetLastError();if(rc!=ERROR_SERVICE_DOES_NOT_EXIST)s.error=rc;return s;}
    s.installed=true;
    SERVICE_STATUS_PROCESS status{};DWORD len{};
    alignas(QUERY_SERVICE_CONFIGW) BYTE buffer[8192]{};
    auto cfg=reinterpret_cast<QUERY_SERVICE_CONFIGW*>(buffer);
    if(!QueryServiceStatusEx(svc.h,SC_STATUS_PROCESS_INFO,reinterpret_cast<BYTE*>(&status),sizeof(status),&len)||
       !QueryServiceConfigW(svc.h,cfg,sizeof(buffer),&len)){s.error=GetLastError();return s;}
    auto base=prefix();wstring cmd=cfg->lpBinaryPathName;
    if(base.empty()||!cmd.starts_with(base)||cfg->dwServiceType!=SERVICE_WIN32_OWN_PROCESS)return s;
    std::wistringstream in(cmd.substr(base.size()));wstring hash,extra;
    if(!(in>>hash>>s.granted)||in>>extra||!center::checksum(hash)||!s.granted||s.granted>maskAll)return s;
    s.owned=true;s.compatible=clientHash()==hash;s.automatic=cfg->dwStartType==SERVICE_AUTO_START;
    s.running=status.dwCurrentState==SERVICE_RUNNING;s.pid=status.dwProcessId;
    return s;
}
bool protectedFolder(const wstring& path){
    auto attrs=GetFileAttributesW(path.c_str());
    if(attrs==INVALID_FILE_ATTRIBUTES||!(attrs&FILE_ATTRIBUTE_DIRECTORY)||(attrs&FILE_ATTRIBUTE_REPARSE_POINT))return false;
    PSID ownerSid{};PSECURITY_DESCRIPTOR sd{};PACL acl{};
    auto rc=GetNamedSecurityInfoW(const_cast<LPWSTR>(path.c_str()),SE_FILE_OBJECT,OWNER_SECURITY_INFORMATION|DACL_SECURITY_INFORMATION,
        &ownerSid,nullptr,&acl,nullptr,&sd);
    if(rc)return false;
    auto trusted=[](PSID sid){return sid&&(IsWellKnownSid(sid,WinBuiltinAdministratorsSid)||IsWellKnownSid(sid,WinLocalSystemSid));};
    bool ok=trusted(ownerSid)&&acl;
    for(DWORD i=0;ok&&i<acl->AceCount;i++){
        void* entry{};if(!GetAce(acl,i,&entry)){ok=false;break;}
        auto ace=static_cast<ACCESS_ALLOWED_ACE*>(entry);
        if(ace->Header.AceType!=ACCESS_ALLOWED_ACE_TYPE||
            (!trusted(&ace->SidStart)&&(ace->Mask&~(FILE_GENERIC_READ|FILE_GENERIC_EXECUTE))))ok=false;
    }
    LocalFree(sd);return ok;
}
DWORD stage(const wstring& file){
    auto resource=FindResourceW(nullptr,MAKEINTRESOURCEW(103),RT_RCDATA);
    auto bytes=resource?SizeofResource(nullptr,resource):0;
    auto src=resource?LockResource(LoadResource(nullptr,resource)):nullptr;
    if(!bytes||!src)return ERROR_RESOURCE_DATA_NOT_FOUND;
    Handle out(CreateFileW(file.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
    if(out.value==INVALID_HANDLE_VALUE)return GetLastError();
    DWORD wrote{};
    if(!WriteFile(out.value,src,bytes,&wrote,nullptr)||wrote!=bytes||!FlushFileBuffers(out.value)){
        out.reset();DeleteFileW(file.c_str());return ERROR_WRITE_FAULT;
    }
    return 0;
}
DWORD transition(SC_HANDLE svc,bool start){
    SERVICE_STATUS state{};
    if(!QueryServiceStatus(svc,&state))return GetLastError();
    DWORD goal=start?SERVICE_RUNNING:SERVICE_STOPPED;
    if(state.dwCurrentState==goal)return 0;
    if(start){if(!StartServiceW(svc,0,nullptr))return GetLastError();}
    else if(state.dwCurrentState!=SERVICE_STOP_PENDING&&!ControlService(svc,SERVICE_CONTROL_STOP,&state))return GetLastError();
    for(int i=0;i<120;++i){
        Sleep(100);
        if(!QueryServiceStatus(svc,&state))return GetLastError();
        if(state.dwCurrentState==goal)return 0;
        if(start&&state.dwCurrentState==SERVICE_STOPPED)return state.dwWin32ExitCode?state.dwWin32ExitCode:ERROR_SERVICE_NOT_ACTIVE;
    }
    return ERROR_TIMEOUT;
}
bool lifecycle(const wstring& op){return op==L"install"||op==L"update"||op==L"remove"||op==L"start"||op==L"stop";}
DWORD setup(const wstring& options){
    std::wistringstream in(options);wstring arg,op,sid,extra;DWORD grant{};
    if(!IsUserAnAdmin()||!(in>>arg>>op>>sid>>grant)||in>>extra||arg!=L"--pulse-service"||!lifecycle(op)||
       sid!=userSid()||!grant||grant>maskAll)return ERROR_INVALID_PARAMETER;
    auto state=inspect();if(state.error)return state.error;
    bool fresh=op==L"install";
    if(fresh?state.installed:!state.owned)return ERROR_ACCESS_DENIED;
    auto folder=directory(),file=folder+L"\\WslPulseService.exe";
    auto hash=clientHash(),base=prefix();
    if(folder.empty()||base.empty()||!center::checksum(hash))return ERROR_INVALID_DATA;
    ServiceHandle scm{OpenSCManagerW(nullptr,nullptr,SC_MANAGER_CONNECT|(fresh?SC_MANAGER_CREATE_SERVICE:0))};
    if(!scm.h)return GetLastError();
    constexpr DWORD access=SERVICE_START|SERVICE_STOP|SERVICE_QUERY_STATUS|SERVICE_CHANGE_CONFIG|DELETE;
    // The update path reads the previous command and boot mode for rollback.
    ServiceHandle svc{fresh?nullptr:OpenServiceW(scm.h,serviceId,op==L"update"?access|SERVICE_QUERY_CONFIG:access)};
    if(!fresh&&!svc.h)return GetLastError();
    if(fresh){
        PSECURITY_DESCRIPTOR sd{};
        if(!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"O:BAG:BAD:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;FRFX;;;BU)",SDDL_REVISION_1,&sd,nullptr))return GetLastError();
        SECURITY_ATTRIBUTES sa{sizeof(sa),sd,FALSE};
        bool made=CreateDirectoryW(folder.c_str(),&sa)!=FALSE;auto error=GetLastError();LocalFree(sd);
        if(!made&&error!=ERROR_ALREADY_EXISTS)return error;
    }
    if(!protectedFolder(folder))return ERROR_ACCESS_DENIED;
    if(op==L"start")return state.compatible?transition(svc.h,true):ERROR_REVISION_MISMATCH;
    if(op==L"stop")return transition(svc.h,false);
    if(op==L"remove"){
        if(auto rc=transition(svc.h,false))return rc;
        if(!DeleteService(svc.h))return GetLastError();
        if(!DeleteFileW(file.c_str())&&GetLastError()!=ERROR_FILE_NOT_FOUND)return GetLastError();
        RemoveDirectoryW(folder.c_str());return 0;
    }
    GUID id{};if(FAILED(CoCreateGuid(&id)))return ERROR_GEN_FAILURE;
    auto temp=folder+L"\\"+guidText(id),backup=temp+L".old";
    if(auto rc=stage(temp))return rc;
    auto cmd=base+hash+L" "+to_wstring(grant);
    if(fresh){
        if(!MoveFileW(temp.c_str(),file.c_str())){auto e=GetLastError();DeleteFileW(temp.c_str());return e;}
        svc.h=CreateServiceW(scm.h,serviceId,L"WSL Pulse Service",access,SERVICE_WIN32_OWN_PROCESS,SERVICE_AUTO_START,
            SERVICE_ERROR_NORMAL,cmd.c_str(),nullptr,nullptr,nullptr,nullptr,nullptr);
        if(!svc.h){auto e=GetLastError();DeleteFileW(file.c_str());RemoveDirectoryW(folder.c_str());return e;}
        SERVICE_DESCRIPTIONW desc{const_cast<LPWSTR>(L"WSL Pulse: handles confirmed manual Windows service, startup and power plan changes.")};
        ChangeServiceConfig2W(svc.h,SERVICE_CONFIG_DESCRIPTION,&desc);
        return transition(svc.h,true);
    }
    alignas(QUERY_SERVICE_CONFIGW) BYTE oldData[8192]{};DWORD len{};
    auto old=reinterpret_cast<QUERY_SERVICE_CONFIGW*>(oldData);
    DWORD rc=QueryServiceConfigW(svc.h,old,sizeof(oldData),&len)?transition(svc.h,false):GetLastError();
    if(rc){DeleteFileW(temp.c_str());return rc;}
    auto configure=[&](const wchar_t* command,DWORD boot){
        return ChangeServiceConfigW(svc.h,SERVICE_NO_CHANGE,boot,SERVICE_NO_CHANGE,command,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr);
    };
    if(!ReplaceFileW(file.c_str(),temp.c_str(),backup.c_str(),0,nullptr,nullptr)){
        auto error=GetLastError();DeleteFileW(temp.c_str());if(state.running)transition(svc.h,true);return error;
    }
    rc=configure(cmd.c_str(),SERVICE_AUTO_START)?transition(svc.h,true):GetLastError();
    if(rc){
        if(!MoveFileExW(backup.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING)||!configure(old->lpBinaryPathName,old->dwStartType))
            return ERROR_PARTIAL_COPY;
        if(state.running)transition(svc.h,true);
    }else DeleteFileW(backup.c_str());
    return rc;
}
// Called only after the interactive uninstaller has asked to remove the service.
DWORD uninstall(){
    auto info=inspect();
    if(info.error)return info.error;
    if(!info.owned)return 0;
    auto params=L"--pulse-service remove "+userSid()+L" "+to_wstring(info.granted);
    if(IsUserAnAdmin())return setup(params);
    auto file=imageOf(GetCurrentProcess());
    SHELLEXECUTEINFOW request{sizeof(request)};
    request.fMask=SEE_MASK_NOCLOSEPROCESS|SEE_MASK_NOASYNC;
    request.lpVerb=L"runas";request.lpFile=file.c_str();request.lpParameters=params.c_str();request.nShow=SW_SHOWNORMAL;
    if(!ShellExecuteExW(&request))return GetLastError();
    Handle process(request.hProcess);DWORD result{};
    if(!process.value||WaitForSingleObject(process.value,INFINITE)!=WAIT_OBJECT_0||!GetExitCodeProcess(process.value,&result))
        return ERROR_GEN_FAILURE;
    if(!result)remember(preference,0);
    return result;
}
State state;
bool enabled{},linked{};
DWORD scope=maskAll;
ULONGLONG nextProbe{};
Handle installer;
wstring requested;
std::future<DWORD> response;
bool bound(const State& info,bool want,DWORD mask){
    return want&&info.usable()&&mask&&mask<=maskAll&&(mask&info.granted)!=0;
}
#include "broker_client.hpp"
DWORD invoke(Request request,DWORD pid){return invokeAt(endpoint,request,pid);}
void init(){
    scope=setting(scopeKey,15)&maskAll;
    enabled=setting(preference,0)==1;
    state=inspect();linked=bound(state,enabled,scope);active=linked;
    nextProbe=GetTickCount64()+6000;
}
void updateLink(){
    linked=!child.value&&bound(state,enabled,scope);
    if(!child.value)active=linked;
}
void setEnabled(bool value){
    if(value){
        remember(scopeKey,scope);
        if(setting(scopeKey,0)!=scope){notice(tr(L"Could not save permissions",L"Не удалось сохранить разрешения"));return;}
    }
    remember(preference,value?1:0);enabled=setting(preference,0)==1;
    if(enabled!=value)notice(tr(L"Could not save permission",L"Не удалось сохранить разрешение"));
    updateLink();
}
void manage(const J& j){
    if(waiting||installer.value||(child.value&&(!active||j.at("op")!="install"&&j.at("op")!="refresh"&&j.at("op")!="scope")))return notice(tr(L"Finish the current session first",L"Сначала завершите текущий сеанс"));
    auto op=wide(j.at("op"));
    if(op==L"refresh"){state=inspect();updateLink();publish();return;}
    if(op==L"scope"){
        require(modes::integer(j.at("mask"),0,maskAll));DWORD mask=j.at("mask");
        remember(scopeKey,mask);scope=setting(scopeKey,0)&maskAll;
        updateLink();publish();return;
    }
    state=inspect();
    if(op==L"remember"){
        bool on=j.at("on").get<bool>();
        if(on&&!bound(state,true,scope)){publish();return notice(tr(L"Check service and permissions",L"Проверьте службу и разрешения"));}
        setEnabled(on);publish();
        record(L"WSL Pulse Service",on?tr(L"Enabled",L"Включено"):tr(L"Off",L"Выключено"));return;
    }
    require(lifecycle(op)&&!state.error&&(op==L"install"?!state.installed:state.owned));
    bool install=op==L"install"||op==L"update";
    DWORD grant=install?scope:state.granted;
    if(!grant)return notice(tr(L"Select at least one permission",L"Выберите хотя бы одно разрешение"));
    auto prompt=install?tr(L"Authorize selected manual operations for this Windows account after restart? The service starts with Windows.",
        L"Разрешить выбранные ручные действия для этой учётной записи после перезагрузки? Служба будет запускаться вместе с Windows."):
        op==L"remove"?tr(L"Stop and remove the privileged service?",L"Остановить и удалить привилегированную службу?"):
        op==L"start"?tr(L"Start the service?",L"Запустить службу?"):tr(L"Stop the service until restarted?",L"Остановить службу до следующего запуска?");
    wstring details=prompt;
    if(install){
        if(grant&Services)details+=tr(L"\n• Start and stop services",L"\n• Запуск и остановка служб");
        if(grant&ServiceBoot)details+=tr(L"\n• Change service startup",L"\n• Тип запуска служб");
        if(grant&MachineRun)details+=tr(L"\n• All-user startup",L"\n• Автозагрузка для всех пользователей");
        if(grant&Scheduled)details+=tr(L"\n• Enable or disable existing startup tasks",L"\n• Включение и отключение существующих задач автозапуска");
        if(grant&Power)details+=tr(L"\n• Windows power plans",L"\n• Схемы питания Windows");
    }
    if(!approve(details))return;
    auto file=imageOf(GetCurrentProcess());
    auto params=L"--pulse-service "+op+L" "+userSid()+L" "+to_wstring(grant);
    SHELLEXECUTEINFOW info{sizeof(info)};info.fMask=SEE_MASK_NOCLOSEPROCESS|SEE_MASK_NOASYNC|SEE_MASK_FLAG_NO_UI;
    info.hwnd=window;info.lpVerb=L"runas";info.lpFile=file.c_str();info.lpParameters=params.c_str();info.nShow=SW_SHOWNORMAL;
    if(file.empty()||!ShellExecuteExW(&info)||!info.hProcess){
        auto error=GetLastError();publish();
        return notice(error==ERROR_CANCELLED?tr(L"UAC cancelled",L"Запрос UAC отменён"):tr(L"Unable to manage service",L"Не удалось изменить службу"));
    }
    requested=op;installer.value=info.hProcess;publish();
}
void poll(){
    if(installer.value){
        if(WaitForSingleObject(installer.value,0)==WAIT_TIMEOUT)return;
        DWORD code{};
        if(!GetExitCodeProcess(installer.value,&code))code=GetLastError();
        installer.reset();state=inspect();
        if(!code){
            if(requested==L"install"||requested==L"update"){
                if(child.value&&state.usable())close();
                remember(scopeKey,scope);setEnabled(true);
            }
            if(requested==L"remove")setEnabled(false);
        }
        updateLink();publish();
        record(L"WSL Pulse Service",requested+(code?wstring(tr(L" · Windows error ",L" · Ошибка Windows "))+to_wstring(code):tr(L" · OK",L" · Готово")));
    }
    auto now=GetTickCount64();
    if(now<nextProbe||waiting||child.value||(!enabled&&!primary.visible()))return;
    nextProbe=now+8000;
    auto info=inspect();
    if(info!=state){state=info;updateLink();publish();}
}
} // namespace persistent
