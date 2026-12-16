// Standalone service: no dashboard, command interpreter, plugins or user scripts.
#include "metrics.hpp"
#include <windows.h>
#include <thread>
#include <shlobj.h>
#include <taskschd.h>
#include <wrl/client.h>
#include <comdef.h>
#pragma comment(lib,"taskschd.lib")
#pragma comment(lib,"shell32.lib")
#pragma comment(lib,"comsuppw.lib")
#pragma comment(lib,"oleaut32.lib")
#include <pdh.h>
#include <psapi.h>
#include <winioctl.h>
#include <cmath>
#pragma warning(push)
#pragma warning(disable:4459)
#include <json.hpp>
#pragma warning(pop)
#include "graph_ring.hpp"
#include <sddl.h>
#include <objbase.h>
#include <wtsapi32.h>
#include <powrprof.h>
#include <bcrypt.h>
#include <array>
#include <vector>
#include <filesystem>
#include <fstream>
#include <format>
#include <string>
#include <cwctype>
#include "version.h"

#include "boot_graphs.hpp"
namespace {
using std::wstring;
namespace fs=std::filesystem;
#include "sha.hpp"
struct Handle {
    HANDLE value;
    ~Handle(){if(value&&value!=INVALID_HANDLE_VALUE)CloseHandle(value);}
};
struct ServiceHandle {
    SC_HANDLE h;
    ~ServiceHandle(){if(h)CloseServiceHandle(h);}
};
wstring account,expected;
DWORD sessionId{},granted{};
HANDLE halt{};
SERVICE_STATUS_HANDLE statusHandle{};
namespace flow {
#include "approval.hpp"
#include "startup_guard.hpp"
// The service does not resolve shortcuts, follow user paths or execute startup entries.
// Match an existing machine entry and never replace the command or its arguments.
wstring machineApp(const wstring& name,bool x86){
    auto overrideKey=account+L"\\"+approvalPath(false,x86);
    DWORD size{};
    auto rc=RegGetValueW(HKEY_USERS,overrideKey.c_str(),name.c_str(),RRF_RT_ANY,nullptr,nullptr,&size);
    if(rc!=ERROR_FILE_NOT_FOUND&&rc!=ERROR_PATH_NOT_FOUND)return {};
    wchar_t cmd[4096]{};size=sizeof(cmd);
    DWORD flags=RRF_RT_REG_SZ|RRF_RT_REG_EXPAND_SZ|RRF_NOEXPAND|(x86?RRF_SUBKEY_WOW6432KEY:0);
    if(RegGetValueW(HKEY_LOCAL_MACHINE,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",name.c_str(),flags,nullptr,cmd,&size))return {};
    wchar_t expanded[32768]{};auto chars=ExpandEnvironmentStringsW(cmd,expanded,32768);
    if(!chars||chars>32768)return {};
    wstring path=expanded;path.erase(0,path.find_first_not_of(L" \t"));
    if(path.starts_with(L"\"")){
        auto end=path.find(L'"',1);if(end==wstring::npos)return {};
        path=path.substr(1,end-1);
    }else{
        auto low=path;CharLowerBuffW(low.data(),DWORD(low.size()));
        auto end=low.find(L".exe");if(end==wstring::npos)return {};
        if(end+4<path.size()&&path[end+4]!=L' '&&path[end+4]!=L'\t')return {};
        path.resize(end+4);
    }
    if(vendorEntry(name,path))return path;
    auto low=path+L" "+name;CharLowerBuffW(low.data(),DWORD(low.size()));
    for(auto marker:{L"wsl pulse",L"wslpulse",L"securityhealth",L"antivirus",L"defender",L"\\windows\\"})
        if(low.find(marker)!=wstring::npos)return {};
    if(path.size()<7||path.size()>230||!iswalpha(path[0])||path.substr(1,2)!=L":\\"||
       path.find_first_of(L"\r\n\"<>|?*/:",2)!=wstring::npos||path.find(L"..")!=wstring::npos||
       _wcsicmp(path.c_str()+path.size()-4,L".exe"))return {};
    return path;
}
}
#include "admin_actions.hpp"
DWORD userSetting(const wchar_t* key){
    DWORD value{},len=sizeof(value);
    return RegGetValueW(HKEY_USERS,(account+L"\\Software\\WSL Pulse").c_str(),key,RRF_RT_REG_DWORD,nullptr,&value,&len)?0:value;
}
bool authorized(const Request& r){
    return valid(r)&&userSetting(preference)==1&&permitted(granted,r.action)&&permitted(userSetting(scopeKey),r.action);
}
bool confirm(const Request& r,const wstring& detail,HANDLE client){
    auto text=caption(r.action,r.ru)+L"?\n\n"+r.name+L"\n"+detail;
    wstring title=r.ru?L"WSL Pulse · Подтверждение администратора":L"WSL Pulse · Confirm administrator action";
    DWORD answer{};
    return WTSSendMessageW(WTS_CURRENT_SERVER_HANDLE,sessionId,title.data(),DWORD(title.size()*2),
        text.data(),DWORD(text.size()*2),MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING,60,&answer,TRUE)&&
        answer==IDYES&&WaitForSingleObject(client,0)==WAIT_TIMEOUT&&WaitForSingleObject(halt,0)==WAIT_TIMEOUT&&authorized(r);
}
bool matches(HANDLE client){
    Handle token{};alignas(TOKEN_USER) BYTE info[1024]{};DWORD len{};LPWSTR text{};
    if(!OpenProcessToken(client,TOKEN_QUERY,&token.value)||
       !GetTokenInformation(token.value,TokenUser,info,sizeof(info),&len)||
       !ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(info)->User.Sid,&text))return false;
    bool same=account==text;LocalFree(text);if(!same)return false;
    if(!GetTokenInformation(token.value,TokenIntegrityLevel,info,sizeof(info),&len))return false;
    auto sid=reinterpret_cast<TOKEN_MANDATORY_LABEL*>(info)->Label.Sid;
    if(*GetSidSubAuthority(sid,*GetSidSubAuthorityCount(sid)-1)<SECURITY_MANDATORY_MEDIUM_RID)return false;
    wchar_t image[32768]{};len=32768;
    if(!QueryFullProcessImageNameW(client,0,image,&len))return false;
    fs::path file(image),part;
    if(!file.is_absolute()||_wcsicmp(file.filename().c_str(),L"WslPulse.exe")||
       file.root_name().wstring().size()!=2||GetDriveTypeW(file.root_path().c_str())!=DRIVE_FIXED)return false;
    for(auto& component:file){
        part/=component;
        if(part.has_root_directory()&&(GetFileAttributesW(part.c_str())&FILE_ATTRIBUTE_REPARSE_POINT))return false;
    }
    return hashFile(file)==expected;
}
DWORD processRequest(HANDLE pipe,const Request& r){
    ULONG pid{},session{};DWORD clientSession{};
    if(!authorized(r)||!GetNamedPipeClientProcessId(pipe,&pid)||!GetNamedPipeClientSessionId(pipe,&session)||
       !session||!ProcessIdToSessionId(pid,&clientSession)||clientSession!=session)return ERROR_ACCESS_DENIED;
    Handle client{OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid)};
    if(!client.value||!matches(client.value))return ERROR_ACCESS_DENIED;
    // HWNDs live in the interactive session, never dereference one in session zero.
    sessionId=session;
    return execute(r,client.value);
}
bool readable(HANDLE pipe){
    DWORD available{};
    for(int attempt=0;attempt<80;++attempt){
        if(!PeekNamedPipe(pipe,nullptr,0,nullptr,&available,nullptr))return false;
        if(available)return true;
        if(WaitForSingleObject(halt,25)!=WAIT_TIMEOUT)return false;
    }
    return false;
}
void serveOne(HANDLE pipe){
    Request r{};DWORD size{};
    if(!readable(pipe)||!ReadFile(pipe,&r,sizeof(r),&size,nullptr)||size!=sizeof(r))return;
    DWORD result=ERROR_INVALID_DATA;
    try{result=processRequest(pipe,r);}catch(...){}
    if(WriteFile(pipe,&result,sizeof(result),&size,nullptr))readable(pipe);
}
void report(DWORD state,DWORD error=0){
    SERVICE_STATUS status{};
    status.dwServiceType=SERVICE_WIN32_OWN_PROCESS;status.dwCurrentState=state;
    status.dwControlsAccepted=state==SERVICE_RUNNING?SERVICE_ACCEPT_STOP:0;
    status.dwWin32ExitCode=error;
    if(state==SERVICE_STOP_PENDING){status.dwWaitHint=70000;status.dwCheckPoint=1;}
    SetServiceStatus(statusHandle,&status);
}
void WINAPI control(DWORD code){
    if(code==SERVICE_CONTROL_STOP){report(SERVICE_STOP_PENDING);SetEvent(halt);}
}
HANDLE createEndpoint(const wchar_t* name){
    PSECURITY_DESCRIPTOR sd{};
    auto dacl=L"D:P(A;;GA;;;SY)(A;;0x0012008b;;;"+account+L")";
    if(!ConvertStringSecurityDescriptorToSecurityDescriptorW(dacl.c_str(),SDDL_REVISION_1,&sd,nullptr))return INVALID_HANDLE_VALUE;
    SECURITY_ATTRIBUTES sa{sizeof(sa),sd,FALSE};
    auto pipe=CreateNamedPipeW(name,PIPE_ACCESS_DUPLEX|FILE_FLAG_FIRST_PIPE_INSTANCE,
        PIPE_TYPE_MESSAGE|PIPE_READMODE_MESSAGE|PIPE_NOWAIT|PIPE_REJECT_REMOTE_CLIENTS,1,8192,8192,0,&sa);
    auto error=GetLastError();LocalFree(sd);SetLastError(error);return pipe;
}
void WINAPI run(DWORD,LPWSTR*){
    statusHandle=RegisterServiceCtrlHandlerW(serviceId,control);if(!statusHandle)return;
    Handle event{CreateEventW(nullptr,TRUE,FALSE,nullptr)};halt=event.value;
    if(!halt)return report(SERVICE_STOPPED,GetLastError());
    Handle pipe{createEndpoint(endpoint)};
    auto error=GetLastError();
    if(pipe.value==INVALID_HANDLE_VALUE)return report(SERVICE_STOPPED,error);
    report(SERVICE_RUNNING);
    std::jthread sampler;
    try{sampler=std::jthread([]{try{recorder::run(account,halt);}catch(...){}});}catch(...){}
    while(WaitForSingleObject(halt,250)==WAIT_TIMEOUT){
        if(!ConnectNamedPipe(pipe.value,nullptr)){
            auto rc=GetLastError();if(rc==ERROR_PIPE_LISTENING)continue;
            if(rc!=ERROR_PIPE_CONNECTED){DisconnectNamedPipe(pipe.value);continue;}
        }
        serveOne(pipe.value);DisconnectNamedPipe(pipe.value);
    }
    if(sampler.joinable())sampler.join();
    report(SERVICE_STOPPED);
}
}
int wmain(int argc,wchar_t** argv){
    if(argc!=5||wstring(argv[1])!=L"--service")return ERROR_INVALID_PARAMETER;
    account=argv[2];expected=argv[3];granted=wcstoul(argv[4],nullptr,10);
    if(!account.starts_with(L"S-1-")||account.find_first_not_of(L"S0123456789-")!=wstring::npos||
        expected.size()!=64||!granted||granted>maskAll)return ERROR_INVALID_PARAMETER;
    SERVICE_TABLE_ENTRYW table[]={{const_cast<LPWSTR>(serviceId),run},{nullptr,nullptr}};
    return StartServiceCtrlDispatcherW(table)?0:int(GetLastError());
}
