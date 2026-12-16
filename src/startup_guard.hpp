// Compiled into both the ordinary client and the service. Only inspect registered
// objects. Never resolve a shortcut, run a task or edit a command in the broker.
inline bool guarded(const wstring& text){
    auto lower=text;CharLowerBuffW(lower.data(),DWORD(lower.size()));
    for(auto marker:{L"wsl pulse",L"wslpulse",L"securityhealth",L"antivirus",L"defender",L"smart screen",L"smartscreen"})
        if(lower.find(marker)!=wstring::npos)return true;
    return false;
}
inline bool vendorEntry(const wstring& name,const wstring& path){
    wchar_t root[MAX_PATH]{};
    auto n=GetWindowsDirectoryW(root,MAX_PATH);
    if(!n||n>=MAX_PATH)return false;
    auto sys=wstring(root)+L"\\System32\\";
    if(name==L"Logitech Download Assistant")return !_wcsicmp(path.c_str(),(sys+L"rundll32.exe").c_str());
    auto drivers=sys+L"DriverStore\\FileRepository\\";
    return name==L"RtkAudUService"&&!_wcsnicmp(path.c_str(),drivers.c_str(),drivers.size())&&
        path.find(L"..")==wstring::npos&&!_wcsicmp(std::filesystem::path(path).filename().c_str(),L"RtkAudUService64.exe");
}
inline wstring commonLink(const wstring& name){
    if(name.empty()||name.size()>175||guarded(name)||name.find_first_of(L"/\\:<>\"?*|")!=wstring::npos||
       name.front()==L'.'||name.back()==L'.'||name.back()==L' ')return {};
    PWSTR folder{};
    if(FAILED(SHGetKnownFolderPath(FOLDERID_CommonStartup,0,nullptr,&folder)))return {};
    wstring path=wstring(folder)+L"\\"+name+L".lnk";CoTaskMemFree(folder);
    auto flags=GetFileAttributesW(path.c_str());
    return (flags==INVALID_FILE_ATTRIBUTES||(flags&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))?L"":path;
}
inline wstring digest(const wstring& text){
    if(text.empty()||text.size()>1024*1024)return {};
    BCRYPT_ALG_HANDLE alg{};BYTE bytes[32]{};
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return {};
    auto ok=BCryptHash(alg,nullptr,0,(PUCHAR)text.data(),ULONG(text.size()*sizeof(wchar_t)),bytes,sizeof(bytes))>=0;
    BCryptCloseAlgorithmProvider(alg,0);
    if(!ok)return {};
    wstring result;for(auto b:bytes)result+=std::format(L"{:02x}",b);
    return result;
}
struct TaskStatus {
    Microsoft::WRL::ComPtr<IRegisteredTask> task;
    wstring image,revision;
    bool enabled{};
};
inline TaskStatus existingTask(const wstring& name){
    using Microsoft::WRL::ComPtr;
    auto lower=name;CharLowerBuffW(lower.data(),DWORD(lower.size()));
    if(name.empty()||name.size()>240||name.find_first_of(L"/\\")!=wstring::npos||guarded(name)||
       lower.find(L"wsl")!=wstring::npos||lower.starts_with(L"microsoft")||lower.starts_with(L"windows "))return {};
    ComPtr<ITaskService> schedulerApi;ComPtr<ITaskFolder> folder;TaskStatus found;
    ComPtr<ITaskDefinition> def;ComPtr<ITriggerCollection> triggers;ComPtr<IActionCollection> actions;
    ComPtr<IAction> action;ComPtr<IExecAction> exec;
    long count{};VARIANT_BOOL enabled{};_bstr_t xml,image;
    if(FAILED(CoCreateInstance(CLSID_TaskScheduler,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&schedulerApi)))||
       FAILED(schedulerApi->Connect(_variant_t(),_variant_t(),_variant_t(),_variant_t()))||
       FAILED(schedulerApi->GetFolder(_bstr_t(L"\\"),&folder))||FAILED(folder->GetTask(_bstr_t(name.c_str()),&found.task))||
       FAILED(found.task->get_Enabled(&enabled))||FAILED(found.task->get_Definition(&def))||
       FAILED(def->get_Actions(&actions))||FAILED(actions->get_Count(&count))||count!=1||
       FAILED(actions->get_Item(1,&action))||FAILED(action.As(&exec))||
       FAILED(exec->get_Path(image.GetAddress()))||!image.length()||guarded(image.GetBSTR())||
       FAILED(def->get_Triggers(&triggers))||FAILED(triggers->get_Count(&count))||count<1||count>32)return {};
    bool startupTrigger=false;
    for(long i=1;i<=count;i++){
        ComPtr<ITrigger> trigger;TASK_TRIGGER_TYPE2 type{};
        if(FAILED(triggers->get_Item(i,&trigger))||FAILED(trigger->get_Type(&type)))return {};
        if(type==TASK_TRIGGER_BOOT||type==TASK_TRIGGER_LOGON)startupTrigger=true;
    }
    if(!startupTrigger||FAILED(def->get_XmlText(xml.GetAddress()))||!xml.length())return {};
    found.image=image.GetBSTR();found.revision=digest(xml.GetBSTR());found.enabled=enabled==VARIANT_TRUE;
    return found;
}
