// The dashboard, scheduler, rules and MCP always stay at normal integrity.
// A same-account, same-image worker accepts fixed manual operations only.
namespace admin {
using center::require;
#include "admin_actions.hpp"
bool confirm(const Request& r,const wstring& detail,HANDLE parent){
    auto msg=caption(r.action,r.ru)+L"?\n\n"+r.name+L"\n"+detail;
    return MessageBoxW(r.owner,msg.c_str(),r.ru?L"WSL Pulse · Администратор":L"WSL Pulse · Administrator",
        MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING|MB_SETFOREGROUND)==IDYES&&WaitForSingleObject(parent,0)==WAIT_TIMEOUT;
}
wstring imageOf(HANDLE process){
    wchar_t file[32768]{};DWORD count=32768;
    return QueryFullProcessImageNameW(process,0,file,&count)?file:L"";
}
bool peer(HANDLE parent){
    Handle token;alignas(TOKEN_USER) BYTE bytes[512]{};DWORD size{};LPWSTR text{};
    auto mine=imageOf(GetCurrentProcess());
    if(mine.empty()||mine!=imageOf(parent)||!OpenProcessToken(parent,TOKEN_QUERY,&token.value)||
       !GetTokenInformation(token.value,TokenUser,bytes,sizeof(bytes),&size)||
       !ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(bytes)->User.Sid,&text))return false;
    bool same=userSid()==text;LocalFree(text);return same;
}
wstring channel(const wstring& id){return L"\\\\.\\pipe\\WSLPulse-"+id;}
template<class ManualOperation> int serve(const wstring& id,ManualOperation operationFn){
    GUID parsed{};
    if(id.size()!=38||FAILED(CLSIDFromString(id.c_str(),&parsed)))return 1;
    Handle pipe(CreateFileW(channel(id).c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,
        SECURITY_SQOS_PRESENT|SECURITY_IDENTIFICATION,0));
    ULONG pid{};
    if(pipe.value==INVALID_HANDLE_VALUE||!GetNamedPipeServerProcessId(pipe.value,&pid))return 2;
    Handle parent(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid));
    if(!parent.value||!peer(parent.value))return 3;
    DWORD size{},result{};
    if(!WriteFile(pipe.value,&result,sizeof(result),&size,nullptr))return 4;
    Request r{};
    while(ReadFile(pipe.value,&r,sizeof(r),&size,nullptr)&&size==sizeof(r)){
        DWORD owner{};
        if(!GetWindowThreadProcessId(r.owner,&owner)||owner!=pid||WaitForSingleObject(parent.value,0)!=WAIT_TIMEOUT)return 5;
        try{result=operationFn(r,parent.value);}catch(...){result=ERROR_INVALID_DATA;}
        if(!WriteFile(pipe.value,&result,sizeof(result),&size,nullptr))break;
    }
    return 0;
}

int worker(const wstring& options){
    if(!IsUserAnAdmin())return 1;
    return serve(options.substr(wstring(L"--pulse-admin ").size()),execute);
}

Handle server,child;
bool active=false,waiting=false;
ULONGLONG deadline{};
Request current{};
void publish();
void close();
#include "persistent.hpp"
DWORD effective(){
    return persistent::linked?persistent::scope&persistent::state.granted:persistent::scope;
}
void publish(){
    if(!primary.ready)return;
    const auto& info=persistent::state;
    J list=J::array();
    if(active&&(effective()&Power))for(auto& p:plans())list.push_back({{"id",utf(p.id)},{"title",utf(p.title)}});
    primary.send({{"admin",{{"active",active},{"starting",bool(child.value)&&!active},{"pending",waiting||bool(persistent::installer.value)},
        {"service",waiting&&(current.action<=Action::Disable||current.action==Action::Restart)?utf(current.name):""},
        {"linked",persistent::linked},{"enabled",persistent::enabled},{"mask",persistent::scope},{"effective",effective()},
        {"installed",info.installed},{"owned",info.owned},{"running",info.running},{"compatible",info.compatible},{"auto",info.automatic},
        {"error",info.error},{"granted",info.granted},{"plans",list},{"plan",list.empty()?"":utf(activePlan())}}}});
}
void close(){
    server.reset();child.reset();active=false;waiting=false;deadline=0;
}
void end(const wstring& text){
    close();publish();record(L"UAC",text);
}
bool listenFor(const wstring& id){
    server.value=CreateNamedPipeW(channel(id).c_str(),PIPE_ACCESS_DUPLEX|FILE_FLAG_FIRST_PIPE_INSTANCE,
        PIPE_TYPE_MESSAGE|PIPE_READMODE_MESSAGE|PIPE_NOWAIT|PIPE_REJECT_REMOTE_CLIENTS,1,8192,8192,0,nullptr);
    return server.value!=INVALID_HANDLE_VALUE;
}
void toggle(bool on){
    if(waiting||persistent::installer.value)return notice(tr(L"Finish the pending action first",L"Сначала завершите действие"));
    if(!child.value&&persistent::state.owned&&(!on||persistent::state.usable())){
        persistent::manage({{"op","remember"},{"on",on}});return;
    }
    if(!on){end(tr(L"Administrator mode off",L"Режим администратора выключен"));return;}
    if(child.value||IsUserAnAdmin())return;
    if(!persistent::scope)return notice(tr(L"Select permissions first",L"Сначала выберите разрешения"));
    wchar_t id[48]{};GUID guid{};
    auto error=tr(L"Could not enable administrator mode",L"Не удалось включить режим администратора");
    if(FAILED(CoCreateGuid(&guid))||!StringFromGUID2(guid,id,48))return end(error);
    if(!listenFor(id))return end(error);
    auto file=imageOf(GetCurrentProcess()),params=wstring(L"--pulse-admin ")+id;
    SHELLEXECUTEINFOW info{sizeof(info)};info.fMask=SEE_MASK_NOCLOSEPROCESS|SEE_MASK_NOASYNC|SEE_MASK_FLAG_NO_UI;
    info.hwnd=window;info.lpVerb=L"runas";info.lpFile=file.c_str();info.lpParameters=params.c_str();info.nShow=SW_SHOWNORMAL;
    if(file.empty()||!ShellExecuteExW(&info)||!info.hProcess)
        return end(GetLastError()==ERROR_CANCELLED?tr(L"UAC cancelled",L"Запрос UAC отменён"):error);
    child.value=info.hProcess;deadline=GetTickCount64()+15000;publish();
}
void completeAction(DWORD result){
    waiting=false;publish();nextScm=0;
    if(startupAction(current.action))flow::refresh();
    wstring labelText=current.name;
    if(current.action==Action::Scheme)for(auto& p:plans())if(p.id==labelText)labelText=p.title;
    auto text=caption(current.action,russian)+L" · "+labelText+L" · ";
    if(!result)text+=current.action<=Action::Stop?tr(L"Request accepted",L"Запрос принят"):tr(L"OK",L"Готово");
    else if(result==ERROR_CANCELLED)text+=tr(L"Cancelled",L"Отменено");
    else if(result==ERROR_ACCESS_DENIED)text+=tr(L"Access denied",L"Нет доступа");
    else if(result==ERROR_REVISION_MISMATCH)text+=tr(L"Protected or changed. Refresh.",L"Защищено или состояние изменилось. Обновите список.");
    else text+=wstring(tr(L"Windows error ",L"Ошибка Windows "))+to_wstring(result);
    record(L"Windows",text);
}
void tick(){
    persistent::poll();
    if(done(persistent::response)){completeAction(persistent::response.get());return;}
    if(!child.value)return;
    auto error=tr(L"Administrator session ended. Check permissions and account.",L"Сеанс администратора завершён. Проверьте права и учётную запись.");
    if(WaitForSingleObject(child.value,0)!=WAIT_TIMEOUT||(!active&&GetTickCount64()>=deadline))return end(error);
    if(!active){
        if(!ConnectNamedPipe(server.value,nullptr)){
            auto rc=GetLastError();if(rc==ERROR_PIPE_LISTENING)return;
            if(rc!=ERROR_PIPE_CONNECTED&&rc!=ERROR_NO_DATA)return end(error);
        }
        ULONG pid{};if(!GetNamedPipeClientProcessId(server.value,&pid)||pid!=GetProcessId(child.value))return end(error);
    }
    DWORD size{},result{};
    if(!PeekNamedPipe(server.value,nullptr,0,nullptr,&size,nullptr))return end(error);
    if(!size)return;
    if(size!=sizeof(result)||!ReadFile(server.value,&result,sizeof(result),&size,nullptr)||size!=sizeof(result))return end(error);
    if(!active){active=true;publish();record(L"UAC",tr(L"Administrator mode on",L"Режим администратора включён"));return;}
    if(!waiting)return end(error);
    completeAction(result);
}
void submit(Request r){
    r.owner=window;r.ru=russian;
    if(!active||waiting||!valid(r)||flow::running||job.valid()||startupJob.valid()||center::task.valid())return notice(tr(L"Unavailable or busy",L"Недоступно или занято"));
    if(persistent::installer.value||!permitted(effective(),r.action))
        return notice(tr(L"Check Settings → Permissions",L"Проверьте Настройки → Разрешения"));
    if(persistent::linked){
        persistent::response=std::async(std::launch::async,persistent::invoke,r,persistent::state.pid);
        current=r;waiting=true;publish();return;
    }
    DWORD written{};
    if(!WriteFile(server.value,&r,sizeof(r),&written,nullptr)||written!=sizeof(r))return end(tr(L"Connection lost",L"Соединение потеряно"));
    current=r;waiting=true;publish();
}
void service(const J& row,Action a){
    Request r{};r.action=a;r.previous=row.at("mode");r.delayed=row.value("delayed",false);
    auto name=wide(row.at("id"));
    if(protectedName(name))return notice(tr(L"Protected service",L"Защищённая служба"));
    if(name.size()>=256)return;
    wcscpy_s(r.name,name.c_str());submit(r);
}
void manual(const J& j){
    if(!active||waiting)return;
    if(j.at("op")=="scheme"){
        auto target=wide(j.at("id"));auto old=activePlan();
        if(old.empty()||utf(old)!=j.at("old").get<string>())return notice(tr(L"Refresh power plans",L"Обновите схемы питания"));
        for(auto& item:plans())if(item.id==target&&old!=target){
            Request r{};r.action=Action::Scheme;wcscpy_s(r.name,target.c_str());wcscpy_s(r.target,old.c_str());return submit(r);
        }
    }else if(j.at("op")=="service"){
        int mode=j.at("mode");require(mode>=2&&mode<=4);
        for(auto& row:nativeServices)if(row["id"]==j.at("name")&&row["mode"]==j.at("old"))
            return service(row,mode==4?Action::Disable:mode==3?Action::Manual:j.value("delayed",false)?Action::Delayed:Action::Auto);
    }else if(j.at("op")=="task"){
        auto name=wide(j.at("name"));require(flow::simpleName(name));
        auto task=flow::existingTask(name);
        bool on=j.at("on");
        require(!task.revision.empty()&&j.at("revision")==utf(task.revision)&&on!=task.enabled);
        Request r{};r.action=on?Action::TaskOn:Action::TaskOff;
        wcscpy_s(r.name,name.c_str());wcscpy_s(r.target,task.revision.c_str());
        flow::checkpoint("Task",name,!on,task.image);return submit(r);
    }else if(j.at("op")=="startup"){
        Request r{};r.action=j.at("on").get<bool>()?Action::RunOn:Action::RunOff;r.x86=j.at("x86").get<bool>();
        auto name=wide(j.at("name"));bool link=j.value("shared",false),on=j.at("on");
        require(flow::simpleName(name));
        if(link){
            require(!r.x86&&flow::readApproval(HKEY_CURRENT_USER,name+L".lnk",true).state==flow::Approval::State::Default);
            r.action=on?Action::LinkOn:Action::LinkOff;
        }
        auto path=link?flow::commonLink(name):flow::machineApp(name,r.x86!=0);
        require(!path.empty()&&path.size()<1024&&j.at("target")==utf(path));
        auto old=flow::readApproval(HKEY_LOCAL_MACHINE,name+(link?L".lnk":L""),link,r.x86!=0);
        require(old.writable()&&old.on()!=on);
        flow::checkpoint(link?"Common startup":r.x86?"HKLM · Run32":"HKLM · Run",name,!on,path);
        wcscpy_s(r.name,name.c_str());wcscpy_s(r.target,path.c_str());return submit(r);
    }
    notice(tr(L"Refresh the list",L"Обновите список"));
}
} // namespace admin
