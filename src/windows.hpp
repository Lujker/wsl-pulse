#pragma once
#include "startup.hpp"
#include <shellapi.h>
#include <taskschd.h>
#include <wrl/client.h>
#include <comdef.h>
#include <sddl.h>
#include <wintrust.h>
#include <softpub.h>
#include <urlmon.h>
#pragma comment(lib,"taskschd.lib")
#pragma comment(lib,"comsuppw.lib")
#pragma comment(lib,"oleaut32.lib")
#pragma comment(lib,"wintrust.lib")
#pragma comment(lib,"crypt32.lib")
#pragma comment(lib,"urlmon.lib")

namespace pulse {
using Microsoft::WRL::ComPtr;
inline bool eligible(const wstring& s) {
    return validMachine(s) && _wcsicmp(s.c_str(),L"docker-desktop") &&
        _wcsicmp(s.c_str(),L"docker-desktop-data");
}
inline bool bootName(const wstring& s) {
    return eligible(s) && s.size()<=80 &&
        s.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.")==wstring::npos;
}
inline wstring userSid() {
    Handle token;
    if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token.value)) return {};
    alignas(TOKEN_USER) BYTE bytes[512];DWORD size{};
    LPWSTR text{};
    if(!GetTokenInformation(token.value,TokenUser,bytes,sizeof(bytes),&size) ||
        !ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(bytes)->User.Sid,&text)) return {};
    wstring sid=text;LocalFree(text);return sid;
}
inline wstring bootTask(const wstring& name) {return L"WSL Pulse - "+userSid()+L" - "+name;}
inline wstring bootCommand(const wstring& name) {return L"-d "+name+L" --exec /bin/sleep infinity";}
inline ComPtr<ITaskService> scheduler() {
    ComPtr<ITaskService> s;
    if(FAILED(CoCreateInstance(CLSID_TaskScheduler,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&s))) ||
       FAILED(s->Connect(_variant_t(),_variant_t(),_variant_t(),_variant_t()))) return {};
    return s;
}
inline bool sameWindowsPath(const wstring& path,const wstring& expected) {
    return !expected.empty() && path.size()==expected.size() &&
        CompareStringOrdinal(path.data(),int(path.size()),expected.data(),int(expected.size()),TRUE)==CSTR_EQUAL;
}
inline bool owned(ITaskDefinition* def,const wstring& name) {
    ComPtr<IActionCollection> actions;ComPtr<IAction> action;ComPtr<IExecAction> exec;
    _bstr_t path,args,source;
    ComPtr<IRegistrationInfo> meta;
    long count{};
    return SUCCEEDED(def->get_RegistrationInfo(&meta)) && SUCCEEDED(meta->get_Source(source.GetAddress())) &&
        source==_bstr_t(L"WSL Pulse / boot 1") && SUCCEEDED(def->get_Actions(&actions)) &&
        SUCCEEDED(actions->get_Count(&count)) && count==1 && SUCCEEDED(actions->get_Item(1,&action)) &&
        SUCCEEDED(action.As(&exec)) && SUCCEEDED(exec->get_Path(path.GetAddress())) &&
        SUCCEEDED(exec->get_Arguments(args.GetAddress())) && path.length() && sameWindowsPath(path.GetBSTR(),systemFile(L"wsl.exe")) &&
        args==_bstr_t(bootCommand(name).c_str());
}
struct Scheduled {
    wstring path,target;
    bool enabled=false,ours=false;
};
inline wstring directTarget(wstring args) {
    int argc=0;
    auto argv=CommandLineToArgvW((L"wsl.exe "+args).c_str(),&argc);
    wstring name;
    if(argv) {
        for(int i=1;i<argc;++i) {
            wstring arg=argv[i];
            if(arg==L"--exec" || arg==L"-e" || arg==L"--") break;
            if((arg==L"-d" || arg==L"--distribution") && i+1<argc) {name=argv[i+1];break;}
        }
        LocalFree(argv);
    }
    return eligible(name)?name:L"";
}
inline void scanFolder(ITaskFolder* folder,std::vector<Scheduled>& result,int depth=0) {
    ComPtr<IRegisteredTaskCollection> tasks;long n=0;
    if(SUCCEEDED(folder->GetTasks(TASK_ENUM_HIDDEN,&tasks))) tasks->get_Count(&n);
    for(long i=1;i<=n;++i) {
        ComPtr<IRegisteredTask> task;ComPtr<ITaskDefinition> def;
        ComPtr<IActionCollection> actions;_bstr_t path;VARIANT_BOOL on=VARIANT_FALSE;
        if(FAILED(tasks->get_Item(_variant_t(i),&task)) || FAILED(task->get_Path(path.GetAddress())) ||
           !path.length() || FAILED(task->get_Definition(&def)) || FAILED(def->get_Actions(&actions))) continue;
        task->get_Enabled(&on);
        long total=0;actions->get_Count(&total);
        for(long j=1;j<=total;++j) {
            ComPtr<IAction> action;ComPtr<IExecAction> exec;_bstr_t exe,args;
            if(FAILED(actions->get_Item(j,&action)) || FAILED(action.As(&exec)) ||
               FAILED(exec->get_Path(exe.GetAddress())) || !exe.length()) continue;
            exec->get_Arguments(args.GetAddress());
            wstring cmd=exe.GetBSTR(),params=args.length()?args.GetBSTR():L"",title=path.GetBSTR();
            auto leaf=cmd.substr(cmd.find_last_of(L"\\/")+1);
            bool direct=!_wcsicmp(leaf.c_str(),L"wsl.exe") || !_wcsicmp(leaf.c_str(),L"wsl");
            auto hint=title+L" "+params;
            CharLowerBuffW(hint.data(),DWORD(hint.size()));
            if(!direct && hint.find(L"wsl")==wstring::npos) continue;
            auto name=direct?directTarget(params):L"";
            bool own=!name.empty() && title==L"\\"+bootTask(name) && owned(def.Get(),name);
            result.push_back({title,name,on==VARIANT_TRUE,own});break;
        }
    }
    if(depth>=6) return;
    ComPtr<ITaskFolderCollection> children;
    if(FAILED(folder->GetFolders(0,&children)) || FAILED(children->get_Count(&n))) return;
    for(long i=1;i<=n;++i) {
        ComPtr<ITaskFolder> child;
        if(FAILED(children->get_Item(_variant_t(i),&child))) continue;
        _bstr_t p;
        if(SUCCEEDED(child->get_Path(p.GetAddress())) && p==_bstr_t(L"\\Microsoft")) continue;
        scanFolder(child.Get(),result,depth+1);
    }
}
inline std::optional<std::vector<Scheduled>> findSchedules() {
    Apartment init;
    auto s=scheduler();ComPtr<ITaskFolder> folder;
    if(!s || FAILED(s->GetFolder(_bstr_t(L"\\"),&folder))) return {};
    std::vector<Scheduled> result;
    scanFolder(folder.Get(),result);
    return result;
}
// Only the current account and a fixed, non-elevated Windows executable.
// No imported actions, command strings, scripts or credentials reach registration.
inline bool bootDefinition(ITaskService* s,const wstring& name,int delay,ComPtr<ITaskDefinition>& def) {
    if(!bootName(name) || delay<0 || delay>300 || userSid().empty()) return false;
    ComPtr<IRegistrationInfo> metadata;ComPtr<IPrincipal> who;
    ComPtr<ITaskSettings> cfg;ComPtr<ITriggerCollection> triggers;ComPtr<ITrigger> trigger;
    ComPtr<IBootTrigger> boot;ComPtr<IActionCollection> actions;ComPtr<IAction> act;ComPtr<IExecAction> exec;
    return SUCCEEDED(s->NewTask(0,&def)) &&
        SUCCEEDED(def->get_RegistrationInfo(&metadata)) && SUCCEEDED(metadata->put_Source(_bstr_t(L"WSL Pulse / boot 1"))) &&
        SUCCEEDED(def->get_Principal(&who)) && SUCCEEDED(who->put_UserId(_bstr_t(userSid().c_str()))) &&
        SUCCEEDED(who->put_RunLevel(TASK_RUNLEVEL_LUA)) && SUCCEEDED(who->put_LogonType(TASK_LOGON_S4U)) &&
        SUCCEEDED(def->get_Settings(&cfg)) && SUCCEEDED(cfg->put_ExecutionTimeLimit(_bstr_t(L"PT0S"))) &&
        SUCCEEDED(cfg->put_DisallowStartIfOnBatteries(VARIANT_FALSE)) && SUCCEEDED(cfg->put_StopIfGoingOnBatteries(VARIANT_FALSE)) &&
        SUCCEEDED(cfg->put_MultipleInstances(TASK_INSTANCES_IGNORE_NEW)) &&
        SUCCEEDED(def->get_Triggers(&triggers)) && SUCCEEDED(triggers->Create(TASK_TRIGGER_BOOT,&trigger)) &&
        SUCCEEDED(trigger.As(&boot)) && SUCCEEDED(boot->put_Delay(_bstr_t((L"PT"+std::to_wstring(delay)+L"S").c_str()))) &&
        SUCCEEDED(def->get_Actions(&actions)) && SUCCEEDED(actions->Create(TASK_ACTION_EXEC,&act)) &&
        SUCCEEDED(act.As(&exec)) && SUCCEEDED(exec->put_Path(_bstr_t(systemFile(L"wsl.exe").c_str()))) &&
        SUCCEEDED(exec->put_Arguments(_bstr_t(bootCommand(name).c_str())));
}
// An explicit switch handles a linked WSL boot task only. The previous definition
// stays in Task Scheduler, disabled. Never run or edit the imported action.
inline int switchBoot(ITaskService* service,ITaskFolder* folder,const wstring& name,bool undo) {
    auto task=stored(L"ManagedTask");
    if(stored(L"ManagedDistribution")!=name || task.empty() || task.size()>160 ||
       task.find_first_of(L"/\\\r\n")!=wstring::npos || task==bootTask(name)) return 10;
    auto hint=task;CharLowerBuffW(hint.data(),DWORD(hint.size()));
    if(hint.find(L"wsl")==wstring::npos) return 11;
    ComPtr<IRegisteredTask> previous,current;
    ComPtr<ITaskDefinition> old;
    ComPtr<IPrincipal> who;
    ComPtr<ITriggerCollection> triggers;
    _bstr_t account;
    TASK_LOGON_TYPE logon{};
    TASK_STATE state{};
    if(FAILED(folder->GetTask(_bstr_t(task.c_str()),&previous)) ||
       FAILED(previous->get_Definition(&old)) || FAILED(old->get_Principal(&who)) ||
       FAILED(who->get_UserId(account.GetAddress())) || !account.length() ||
       FAILED(who->get_LogonType(&logon)) || logon!=TASK_LOGON_S4U ||
       FAILED(previous->get_State(&state)) || state!=(undo?TASK_STATE_DISABLED:TASK_STATE_READY) ||
       FAILED(old->get_Triggers(&triggers))) return 12;
    BYTE sid[SECURITY_MAX_SID_SIZE]{};wchar_t domain[256]{};
    DWORD len=sizeof(sid),cap=256;SID_NAME_USE type{};
    if(account!=_bstr_t(userSid().c_str())) {
        LPWSTR text{};
        if(!LookupAccountNameW(nullptr,account,sid,&len,domain,&cap,&type) || type!=SidTypeUser ||
           !ConvertSidToStringSidW(sid,&text)) return 13;
        bool same=userSid()==text;LocalFree(text);if(!same) return 13;
    }
    long count=0;bool boot=false;
    if(FAILED(triggers->get_Count(&count))) return 14;
    for(long i=1;i<=count;++i) {
        ComPtr<ITrigger> trigger;TASK_TRIGGER_TYPE2 kind{};
        if(FAILED(triggers->get_Item(i,&trigger)) || FAILED(trigger->get_Type(&kind))) return 14;
        if(kind==TASK_TRIGGER_BOOT) boot=true;
    }
    if(!boot) return 14;
    _bstr_t id(bootTask(name).c_str());
    bool exists=SUCCEEDED(folder->GetTask(id,&current));
    if(exists!=undo) return 15;
    if(undo) {
        ComPtr<ITaskDefinition> def;
        if(FAILED(current->get_Definition(&def)) || !owned(def.Get(),name)) return 16;
    }
    bool ru=setting(L"Russian",0)!=0;
    wstring msg=task+L"\n"+bootTask(name)+L"\n\n";
    if(undo) msg+=ru?L"Включить прежнюю задачу и удалить загрузочную задачу Pulse?":L"Enable the previous task and remove the Pulse boot task?";
    else msg+=ru?L"Создать и проверить задачу Pulse, затем отключить первую задачу без удаления?":L"Create and test the Pulse task, then disable the first task without deleting it?";
    if(MessageBoxW(nullptr,msg.c_str(),L"WSL Pulse",MB_OKCANCEL|MB_DEFBUTTON2|MB_ICONWARNING|MB_SETFOREGROUND)!=IDOK) return 17;
    if(undo) {
        if(FAILED(previous->put_Enabled(VARIANT_TRUE))) return 18;
        if(FAILED(folder->DeleteTask(id,0))) {previous->put_Enabled(VARIANT_FALSE);return 19;}
        return 0;
    }
    ComPtr<ITaskDefinition> next;
    if(!bootDefinition(service,name,0,next) ||
       FAILED(folder->RegisterTaskDefinition(id,next.Get(),TASK_CREATE,_variant_t(userSid().c_str()),
           _variant_t(),TASK_LOGON_S4U,_variant_t(),&current))) return 20;
    ComPtr<IRunningTask> test;
    bool ok=SUCCEEDED(current->Run(_variant_t(),&test)) && test;
    if(ok) {
        Sleep(5000);
        ok=SUCCEEDED(test->Refresh()) && SUCCEEDED(test->get_State(&state)) && state==TASK_STATE_RUNNING;
    }
    if(ok && SUCCEEDED(previous->get_State(&state)) && state==TASK_STATE_READY &&
        SUCCEEDED(previous->put_Enabled(VARIANT_FALSE))) return 0;
    if(test) test->Stop();
    folder->DeleteTask(id,0);
    return 21;
}
// Change only this account's exact Pulse boot action. Never adopt a task
// by display name, or re-enable tasks that were disabled by someone else.
inline bool setBootHold(const wstring& name,bool hold){
    if(!bootName(name))return true;
    auto mark=L"BootPaused/"+name;
    if(!hold&&stored(mark)!=L"yes")return true;
    Apartment apt;
    auto service=scheduler();ComPtr<ITaskFolder> folder;ComPtr<IRegisteredTask> task;
    if(!service||FAILED(service->GetFolder(_bstr_t(L"\\"),&folder)))return false;
    auto hr=folder->GetTask(_bstr_t(bootTask(name).c_str()),&task);
    if(hr==HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)){if(!hold)storeText(mark,L"");return true;}
    ComPtr<ITaskDefinition> def;
    VARIANT_BOOL on{};
    if(FAILED(hr)||FAILED(task->get_Definition(&def))||!owned(def.Get(),name)||FAILED(task->get_Enabled(&on)))return false;
    if(hold&&on==VARIANT_FALSE)return true;
    if(FAILED(task->put_Enabled(hold?VARIANT_FALSE:VARIANT_TRUE)))return false;
    storeText(mark,hold?L"yes":L"");
    return true;
}
inline int bootHelper(const wstring& options) {
    Apartment init;
    std::wistringstream in(options);wstring flag,sid,name,extra;int delay{};
    if(!(in>>flag>>sid>>name>>delay) || in>>extra || flag!=L"--pulse-boot" || !IsUserAnAdmin() ||
        sid!=userSid() || !bootName(name) || delay< -5 || delay>300) return 1;
    auto s=scheduler();ComPtr<ITaskFolder> folder;
    if(!s || FAILED(s->GetFolder(_bstr_t(L"\\"),&folder))) return 2;
    if(delay==-4||delay==-5)return setBootHold(name,delay==-4)?0:11;
    if(delay==-2 || delay==-3) return switchBoot(s.Get(),folder.Get(),name,delay==-3);
    ComPtr<IRegisteredTask> old,registered;
    _bstr_t id(bootTask(name).c_str());
    bool exists=SUCCEEDED(folder->GetTask(id,&old));
    if(exists) {
        ComPtr<ITaskDefinition> original;
        if(FAILED(old->get_Definition(&original)) || !owned(original.Get(),name)) return 3;
    }
    if(delay==-1) return exists && SUCCEEDED(folder->DeleteTask(id,0))?0:4;
    ComPtr<ITaskDefinition> def;
    if(!bootDefinition(s.Get(),name,delay,def)) return 5;
    return SUCCEEDED(folder->RegisterTaskDefinition(id,def.Get(),exists?TASK_UPDATE:TASK_CREATE,
        _variant_t(sid.c_str()),_variant_t(),TASK_LOGON_S4U,_variant_t(),&registered))?0:6;
}
inline bool changeBoot(HWND owner,const wstring& name,int delay) {
    wchar_t file[MAX_PATH]{};
    if(!bootName(name) || !GetModuleFileNameW(nullptr,file,MAX_PATH)) return false;
    auto args=L"--pulse-boot "+userSid()+L" "+name+L" "+std::to_wstring(delay);
    SHELLEXECUTEINFOW request{sizeof(request)};
    request.fMask=SEE_MASK_NOCLOSEPROCESS|SEE_MASK_NOASYNC;
    request.hwnd=owner;request.lpVerb=L"runas";request.lpFile=file;request.lpParameters=args.c_str();
    request.lpDirectory=nullptr;request.nShow=SW_NORMAL;
    if(!ShellExecuteExW(&request)) return false;
    Handle process(request.hProcess);DWORD result{};
    return WaitForSingleObject(process.value,INFINITE)==WAIT_OBJECT_0 && GetExitCodeProcess(process.value,&result) && result==0;
}

#pragma comment(lib,"version.lib")
inline bool microsoftAutologon(const wstring& path,HANDLE file) {
    WINTRUST_FILE_INFO info{sizeof(info)};info.pcwszFilePath=path.c_str();info.hFile=file;
    WINTRUST_DATA data{sizeof(data)};
    data.dwUIChoice=WTD_UI_NONE;data.dwUnionChoice=WTD_CHOICE_FILE;data.pFile=&info;
    data.dwStateAction=WTD_STATEACTION_VERIFY;
    data.dwProvFlags=WTD_REVOCATION_CHECK_CHAIN_EXCLUDE_ROOT;
    GUID policy=WINTRUST_ACTION_GENERIC_VERIFY_V2;
    bool ok=WinVerifyTrust(nullptr,&policy,&data)==ERROR_SUCCESS;
    if(ok) {
        auto provider=WTHelperProvDataFromStateData(data.hWVTStateData);
        auto signer=provider?WTHelperGetProvSignerFromChain(provider,0,FALSE,0):nullptr;
        auto cert=signer?WTHelperGetProvCertFromChain(signer,0):nullptr;
        wchar_t publisher[256]{};
        ok=cert && cert->pCert && CertGetNameStringW(cert->pCert,CERT_NAME_ATTR_TYPE,0,
            const_cast<char*>(szOID_ORGANIZATION_NAME),publisher,256) && !wcscmp(publisher,L"Microsoft Corporation");
    }
    data.dwStateAction=WTD_STATEACTION_CLOSE;
    WinVerifyTrust(nullptr,&policy,&data);
    if(!ok) return false;
    DWORD dummy=0,size=GetFileVersionInfoSizeW(path.c_str(),&dummy);
    if(!size || size>1048576) return false;
    std::vector<BYTE> bytes(size);LPVOID raw{};UINT length{};
    if(!GetFileVersionInfoW(path.c_str(),0,size,bytes.data()) ||
       !VerQueryValueW(bytes.data(),L"\\VarFileInfo\\Translation",&raw,&length) || length<4) return false;
    auto codes=static_cast<WORD*>(raw);wchar_t field[80]{};
    swprintf_s(field,L"\\StringFileInfo\\%04x%04x\\ProductName",codes[0],codes[1]);
    return VerQueryValueW(bytes.data(),field,&raw,&length) && length &&
        !wcscmp(static_cast<wchar_t*>(raw),L"Sysinternals Autologon");
}
inline bool autologon(HWND owner,bool verifyOnly=false) {
    Apartment init;
    wchar_t temp[MAX_PATH]{},id[48]{};GUID guid{};
    auto n=GetTempPathW(MAX_PATH,temp);
    if(!n || n>=MAX_PATH || FAILED(CoCreateGuid(&guid)) || !StringFromGUID2(guid,id,48)) return false;
    wstring dir=wstring(temp)+id,path=dir+L"\\Autologon64.exe";
    if(!CreateDirectoryW(dir.c_str(),nullptr)) return false;
    bool ok=false;
    if(SUCCEEDED(URLDownloadToFileW(nullptr,L"https://live.sysinternals.com/Autologon64.exe",path.c_str(),0,nullptr))) {
        Handle lock(CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr));
        if(lock.value!=INVALID_HANDLE_VALUE && microsoftAutologon(path,lock.value)) {
            if(verifyOnly) ok=true;
            else {
                SHELLEXECUTEINFOW open{sizeof(open)};
                open.fMask=SEE_MASK_NOCLOSEPROCESS|SEE_MASK_NOASYNC;
                open.hwnd=owner;open.lpFile=path.c_str();open.lpDirectory=dir.c_str();open.nShow=SW_NORMAL;
                if(ShellExecuteExW(&open)) {
                    Handle child(open.hProcess);
                    ok=child.value && WaitForSingleObject(child.value,INFINITE)==WAIT_OBJECT_0;
                }
            }
        }
    }
    DeleteFileW(path.c_str());RemoveDirectoryW(dir.c_str());
    return ok;
}
}
