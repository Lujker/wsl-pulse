// Fixed, interactive operations shared by both privileged backends.
enum class Action : DWORD { Start, Stop, Auto, Delayed, Manual, Disable, RunOn, RunOff, Scheme, LinkOn, LinkOff, TaskOn, TaskOff, Restart };
struct Request {
    Action action{};
    DWORD previous{},delayed{},x86{},ru{};
    HWND owner{};
    wchar_t name[256]{},target[1024]{};
};
bool startupAction(Action a){return a==Action::RunOn||a==Action::RunOff||(a>=Action::LinkOn&&a<=Action::TaskOff);}
constexpr wchar_t serviceId[]=L"WslPulsePrivileged";
constexpr wchar_t endpoint[]=L"\\\\.\\pipe\\WSLPulse-Manual-v1";
constexpr wchar_t preference[]=L"PersistentAdmin.v1";
constexpr wchar_t scopeKey[]=L"AdminScope.v1";
constexpr DWORD maskAll=31;
enum Scope : DWORD { Services=1, ServiceBoot=2, MachineRun=4, Power=8, Scheduled=16 };
DWORD scopeFor(Action a){
    return (a<=Action::Stop||a==Action::Restart)?Services:a<=Action::Disable?ServiceBoot:a==Action::Scheme?Power:a>=Action::TaskOn?Scheduled:MachineRun;
}
bool permitted(DWORD mask,Action a){return mask<=maskAll&&a<=Action::Restart&&(mask&scopeFor(a))!=0;}
wstring guidText(const GUID& guid){
    wchar_t text[48]{};StringFromGUID2(guid,text,48);return text;
}
wstring activePlan(){
    GUID* guid=nullptr;
    if(PowerGetActiveScheme(nullptr,&guid)!=ERROR_SUCCESS||!guid)return {};
    auto id=guidText(*guid);LocalFree(guid);return id;
}
struct Scheme {wstring id,title;GUID guid;};
std::vector<Scheme> plans(){
    std::vector<Scheme> result;
    for(ULONG i=0;i<128;++i){
        GUID guid{};DWORD len=sizeof(guid);
        if(PowerEnumerate(nullptr,nullptr,nullptr,ACCESS_SCHEME,i,reinterpret_cast<BYTE*>(&guid),&len))break;
        wchar_t name[512]{};len=sizeof(name)-sizeof(wchar_t);
        auto id=guidText(guid);
        if(PowerReadFriendlyName(nullptr,&guid,nullptr,nullptr,reinterpret_cast<BYTE*>(name),&len))name[0]=0;
        result.push_back({id,*name?wstring(name):id,guid});
    }
    return result;
}
bool confirm(const Request&,const wstring&,HANDLE);
bool valid(const Request& r){
    if(r.action>Action::Restart||r.name[255]||r.target[1023]||r.x86>1||r.delayed>1||r.ru>1)return false;
    wstring n=r.name;
    if(n.empty()||n.find_first_of(L"/\\")!=wstring::npos)return false;
    for(auto c:n)if(c<32||(c>=0x202a&&c<=0x202e)||(c>=0x2066&&c<=0x2069))return false;
    if(r.action==Action::Scheme)return !r.x86&&!r.previous&&!r.delayed&&n.size()==38&&wcslen(r.target)==38;
    if(r.action>=Action::LinkOn&&r.x86)return false;
    if(startupAction(r.action))return n.size()<180&&n.find_first_of(L":*?\"<>|")==wstring::npos&&r.target[0]&&r.previous==0&&!r.delayed;
    return !r.x86&&!r.target[0]&&r.previous>=2&&r.previous<=4;
}
wstring caption(Action a,bool ru){
    const wchar_t* en[]={L"Start service",L"Stop service",L"Automatic start",L"Delayed automatic start",L"Manual start",L"Disable service",L"Enable at sign-in for all users",L"Disable at sign-in for all users",L"Switch Windows power plan",L"Enable shared shortcut",L"Disable shared shortcut",L"Enable startup task",L"Disable startup task",L"Restart service"};
    const wchar_t* names[]={L"Запустить службу",L"Остановить службу",L"Автоматический запуск",L"Отложенный запуск",L"Ручной запуск",L"Отключить службу",L"Включить при входе для всех пользователей",L"Отключить при входе для всех пользователей",L"Сменить схему питания Windows",L"Включить общий ярлык",L"Отключить общий ярлык",L"Включить задачу планировщика",L"Отключить задачу планировщика",L"Перезапустить службу"};
    return (ru?names:en)[size_t(a)];
}
bool protectedName(const wstring& id){
    for(auto n:{serviceId,L"RpcSs",L"DcomLaunch",L"RpcEptMapper",L"SamSs",L"LSM",L"Power",L"EventLog",L"PlugPlay",
        L"BFE",L"MpsSvc",L"WinDefend",L"SecurityHealthService",L"wscsvc",L"WdNisSvc",L"Sense",L"Appinfo",L"Schedule",L"ProfSvc"})
        if(!_wcsicmp(n,id.c_str()))return true;
    return false;
}
DWORD execute(const Request& r,HANDLE parent){
    if(!valid(r))return ERROR_INVALID_DATA;
    auto a=r.action;
    if(a==Action::Scheme){
        for(auto& scheme:plans())if(scheme.id==r.name&&scheme.id!=r.target){
            if(activePlan()!=r.target)return ERROR_REVISION_MISMATCH;
            if(!confirm(r,scheme.title,parent))return ERROR_CANCELLED;
            if(activePlan()!=r.target)return ERROR_REVISION_MISMATCH;
            return PowerSetActiveScheme(nullptr,&scheme.guid);
        }
        return ERROR_INVALID_PARAMETER;
    }
    if(a==Action::TaskOn||a==Action::TaskOff){
        struct Com {
            HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
            ~Com(){if(SUCCEEDED(hr))CoUninitialize();}
        } com;
        if(FAILED(com.hr)&&com.hr!=RPC_E_CHANGED_MODE)return ERROR_NOT_READY;
        bool on=a==Action::TaskOn;
        auto t=flow::existingTask(r.name);
        if(t.revision!=r.target||t.enabled==on)return ERROR_REVISION_MISMATCH;
        if(!confirm(r,t.image,parent))return ERROR_CANCELLED;
        t=flow::existingTask(r.name);
        if(t.revision!=r.target||t.enabled==on)return ERROR_REVISION_MISMATCH;
        auto hr=t.task->put_Enabled(on?VARIANT_TRUE:VARIANT_FALSE);
        if(FAILED(hr))return HRESULT_CODE(hr);
        VARIANT_BOOL status{};
        return SUCCEEDED(t.task->get_Enabled(&status))&&((status==VARIANT_TRUE)==on)?0:ERROR_WRITE_FAULT;
    }
    if(startupAction(a)){
        bool link=a==Action::LinkOn||a==Action::LinkOff;
        bool on=a==Action::RunOn||a==Action::LinkOn;
        auto value=wstring(r.name)+(link?L".lnk":L"");
        auto matches=[&]{
            auto old=flow::readApproval(HKEY_LOCAL_MACHINE,value,link,r.x86!=0);
            return old.writable()&&old.on()!=on&&(link?flow::commonLink(r.name):flow::machineApp(r.name,r.x86!=0))==r.target;
        };
        if(!matches())return ERROR_REVISION_MISMATCH;
        if(!confirm(r,wstring(link?L"StartupFolder\n":r.x86?L"HKLM · Run32\n":L"HKLM · Run\n")+r.target,parent))return ERROR_CANCELLED;
        if(!matches())return ERROR_REVISION_MISMATCH;
        std::array<BYTE,12> bytes{};bytes[0]=on?2:3;
        if(!on){FILETIME t{};GetSystemTimeAsFileTime(&t);memcpy(bytes.data()+4,&t,sizeof(t));}
        auto rc=RegSetKeyValueW(HKEY_LOCAL_MACHINE,flow::approvalPath(link,r.x86!=0).c_str(),value.c_str(),REG_BINARY,bytes.data(),DWORD(bytes.size()));
        if(rc)return rc;
        return flow::readApproval(HKEY_LOCAL_MACHINE,value,link,r.x86!=0).bytes==bytes?0:ERROR_WRITE_FAULT;
    }
    if(protectedName(r.name))return ERROR_ACCESS_DENIED;
    ServiceHandle scm{OpenSCManagerW(nullptr,nullptr,SC_MANAGER_CONNECT)};
    if(!scm.h)return GetLastError();
    DWORD access=a==Action::Restart?(SERVICE_START|SERVICE_STOP):a==Action::Start?SERVICE_START:a==Action::Stop?SERVICE_STOP:SERVICE_CHANGE_CONFIG;
    ServiceHandle svc{OpenServiceW(scm.h,r.name,access|SERVICE_QUERY_CONFIG|SERVICE_QUERY_STATUS)};
    if(!svc.h)return GetLastError();
    alignas(QUERY_SERVICE_CONFIGW) BYTE buffer[8192]{};DWORD len{};
    auto cfg=reinterpret_cast<QUERY_SERVICE_CONFIGW*>(buffer);
    auto matches=[&]{
        SERVICE_LAUNCH_PROTECTED_INFO protection{};
        SERVICE_DELAYED_AUTO_START_INFO delay{};
        SERVICE_STATUS status{};
        if(!QueryServiceConfigW(svc.h,cfg,sizeof(buffer),&len)||!(cfg->dwServiceType&SERVICE_WIN32)||
           cfg->dwStartType!=r.previous||!QueryServiceStatus(svc.h,&status)||
           !QueryServiceConfig2W(svc.h,SERVICE_CONFIG_LAUNCH_PROTECTED,reinterpret_cast<BYTE*>(&protection),sizeof(protection),&len)||
           protection.dwLaunchProtected)return false;
        if(a==Action::Start)return status.dwCurrentState==SERVICE_STOPPED&&r.previous!=SERVICE_DISABLED;
        if(a==Action::Stop||a==Action::Restart)return (a!=Action::Restart||r.previous!=SERVICE_DISABLED)&&status.dwCurrentState==SERVICE_RUNNING&&(status.dwControlsAccepted&SERVICE_ACCEPT_STOP);
        return r.previous!=2||(QueryServiceConfig2W(svc.h,SERVICE_CONFIG_DELAYED_AUTO_START_INFO,reinterpret_cast<BYTE*>(&delay),sizeof(delay),&len)&&bool(delay.fDelayedAutostart)==bool(r.delayed));
    };
    if(!matches())return ERROR_REVISION_MISMATCH;
    if(!confirm(r,cfg->lpDisplayName?cfg->lpDisplayName:L"",parent))return ERROR_CANCELLED;
    if(!matches())return ERROR_REVISION_MISMATCH;
    SERVICE_STATUS state{};
    if(a==Action::Restart){
        if(!ControlService(svc.h,SERVICE_CONTROL_STOP,&state))return GetLastError();
        for(int i=0;i<100&&state.dwCurrentState==SERVICE_STOP_PENDING;i++){
            Sleep(100);if(!QueryServiceStatus(svc.h,&state))return GetLastError();
        }
        if(state.dwCurrentState!=SERVICE_STOPPED)return ERROR_TIMEOUT;
        return StartServiceW(svc.h,0,nullptr)?0:GetLastError();
    }
    if(a==Action::Start)return StartServiceW(svc.h,0,nullptr)?0:GetLastError();
    if(a==Action::Stop)return ControlService(svc.h,SERVICE_CONTROL_STOP,&state)?0:GetLastError();
    DWORD mode=a==Action::Disable?4:a==Action::Manual?3:2;
    auto change=[&](DWORD type){return ChangeServiceConfigW(svc.h,SERVICE_NO_CHANGE,type,SERVICE_NO_CHANGE,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr);};
    if(mode!=r.previous&&!change(mode))return GetLastError();
    if(mode==2){
        SERVICE_DELAYED_AUTO_START_INFO delay{a==Action::Delayed};
        if(!ChangeServiceConfig2W(svc.h,SERVICE_CONFIG_DELAYED_AUTO_START_INFO,&delay)){
            auto rc=GetLastError();if(mode!=r.previous&&!change(r.previous))return ERROR_PARTIAL_COPY;return rc;
        }
    }
    return 0;
}
