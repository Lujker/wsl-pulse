#pragma once
#include "operations.hpp"
#include <shlobj.h>

namespace pulse {
struct Apartment {
    HRESULT status=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    ~Apartment() {if(SUCCEEDED(status)) CoUninitialize();}
};

enum class LinkState { Absent, Owned, Conflict };
struct LoginLink {
    wstring path,exe;
    LinkState state=LinkState::Conflict;
    LoginLink() {
        wchar_t self[MAX_PATH]{};
        auto n=GetModuleFileNameW(nullptr,self,MAX_PATH);
        PWSTR folder{};
        if(!n || n>=MAX_PATH || FAILED(SHGetKnownFolderPath(FOLDERID_Startup,0,nullptr,&folder))) return;
        path=wstring(folder)+L"\\WSL Pulse.lnk";exe=self;
        CoTaskMemFree(folder);
        state=inspectLink();
    }
    LinkState inspectLink() const {
        if(path.empty()) return LinkState::Conflict;
        if(GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES)
            return GetLastError()==ERROR_FILE_NOT_FOUND?LinkState::Absent:LinkState::Conflict;
        IShellLinkW* link{};
        if(FAILED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&link))))
            return LinkState::Conflict;
        IPersistFile* file{};
        bool own=false;
        if(SUCCEEDED(link->QueryInterface(IID_PPV_ARGS(&file)))) {
            wchar_t target[MAX_PATH]{},args[512]{};
            own=SUCCEEDED(file->Load(path.c_str(),STGM_READ)) &&
                SUCCEEDED(link->GetPath(target,MAX_PATH,nullptr,SLGP_RAWPATH)) &&
                !_wcsicmp(target,exe.c_str()) && SUCCEEDED(link->GetArguments(args,512)) &&
                (!wcscmp(args,L"--login --widget") || !wcscmp(args,L"--tray --widget"));
            file->Release();
        }
        link->Release();
        return own?LinkState::Owned:LinkState::Conflict;
    }
    bool toggle() {
        if(path.empty() || inspectLink()!=state || state==LinkState::Conflict) return false;
        if(state==LinkState::Owned) {
            if(!DeleteFileW(path.c_str())) return false;
            state=LinkState::Absent;return true;
        }
        IShellLinkW* link{};
        if(FAILED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&link)))) return false;
        IPersistFile* file{};
        bool saved=false;
        if(SUCCEEDED(link->QueryInterface(IID_PPV_ARGS(&file)))) {
            saved=SUCCEEDED(link->SetPath(exe.c_str())) && SUCCEEDED(link->SetArguments(L"--login --widget")) &&
                SUCCEEDED(link->SetWorkingDirectory(exe.substr(0,exe.find_last_of(L'\\')).c_str())) &&
                SUCCEEDED(file->Save(path.c_str(),TRUE));
            file->Release();
        }
        link->Release();
        state=inspectLink();
        return saved && state==LinkState::Owned;
    }
};

inline bool safeForLogin(const Plan& plan) {
    return !plan.empty() && std::all_of(plan.begin(),plan.end(),[](auto& step) {
        return step.action==Change::Start && step.unit.user && addressable(step.unit);
    });
}
struct LoginJob {
    wstring machine,approved;
    DWORD scenario=0;
    bool enabled=false;
    bool valid() const {
        if(!validMachine(machine) || scenario>3 || !_wcsicmp(machine.c_str(),L"docker-desktop") ||
            !_wcsicmp(machine.c_str(),L"docker-desktop-data")) return false;
        auto managed=stored(L"ManagedDistribution");
        if(!managed.empty() && !_wcsicmp(managed.c_str(),machine.c_str())) return false;
        if(setting(L"LocalProfile",0) && managed.empty()) return false;
        if(!scenario) return true;
        return approved==stored(planKey(machine,int(scenario-1))) && safeForLogin(parsePlan(approved));
    }
    void load() {
        machine=stored(L"LoginMachine");scenario=setting(L"LoginScenario",0);
        if(scenario>3) scenario=0;
        approved=stored(L"LoginApproved");enabled=setting(L"LoginWSL",0)==1;
    }
    void save() const {
        remember(L"LoginWSL",0);
        storeText(L"LoginMachine",machine);
        remember(L"LoginScenario",scenario);
        storeText(L"LoginApproved",approved);
        if(enabled && valid()) remember(L"LoginWSL",1);
    }
};
enum class JobResult { None, Waiting, Starting, Complete, Skipped, Changed, Failed, Cancelled };
inline JobResult runLoginJob(LoginJob job) {
    if(!job.enabled || !job.valid() || IsUserAnAdmin()) return JobResult::Changed;
    auto inv=inspect();
    if(!inv.known) return JobResult::Failed;
    auto it=std::find_if(inv.entries.begin(),inv.entries.end(),[&](auto& d){return d.name==job.machine;});
    if(it==inv.entries.end()) return JobResult::Changed;
    if(it->running) return JobResult::Skipped;
    if(!capture(systemFile(L"wsl.exe"),prefix(job.machine)+L"true",true,true,30000)) return JobResult::Failed;
    if(!job.scenario) return JobResult::Complete;
    auto plan=parsePlan(job.approved);
    for(int retry=0;retry<10;++retry) {
        if(!runningNow(job.machine)) return JobResult::Failed;
        auto ready=capture(systemFile(L"wsl.exe"),prefix(job.machine)+
            L"systemctl --user is-active default.target",true,true);
        if(ready && !ready->empty() && ready->front()==L"active") {
            if(!job.valid()) return JobResult::Changed;
            return executePlan(job.machine,plan).done==plan.size()?JobResult::Complete:JobResult::Failed;
        }
        Sleep(1000);
    }
    return JobResult::Failed;
}
}
