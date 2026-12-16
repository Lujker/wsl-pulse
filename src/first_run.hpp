// Manual installation steps run in the interactive user's session.
namespace firstRun {
struct Step {
    wstring file,args;
    bool elevate=false;
};
struct Tools { wstring wsl,winget,docker; };
Tools tools(){
    auto known=[](const KNOWNFOLDERID& id){
        PWSTR value{};
        if(FAILED(SHGetKnownFolderPath(id,0,nullptr,&value)))return wstring{};
        wstring result=value;CoTaskMemFree(value);return result;
    };
    auto existing=[](const wstring& path){
        if(path.size()>3&&path[1]==L':'){
            auto flags=GetFileAttributesW(path.c_str());
            if(flags!=INVALID_FILE_ATTRIBUTES&&!(flags&FILE_ATTRIBUTE_DIRECTORY))return path;
        }
        return wstring{};
    };
    auto user=known(FOLDERID_LocalAppData);
    auto docker=existing(user+L"\\Programs\\DockerDesktop\\Docker Desktop.exe");
    if(docker.empty())docker=existing(known(FOLDERID_ProgramFiles)+L"\\Docker\\Docker\\Docker Desktop.exe");
    return {existing(systemFile(L"wsl.exe")),existing(user+L"\\Microsoft\\WindowsApps\\winget.exe"),docker};
}
Step command(const Tools& t,const string& op,bool readyWSL,const wstring& distro,const J& online){
    if(op=="platform"&&!readyWSL){
        if(!t.wsl.empty())return {t.wsl,L"--install --no-distribution",true};
        if(!t.winget.empty())return {t.winget,L"install --exact --id Microsoft.WSL --source winget --interactive"};
    }
    if(op=="updateDocker"&&!t.docker.empty()&&!t.winget.empty())
        return {t.winget,L"upgrade --exact --id Docker.DockerDesktop --source winget --interactive"};
    if(!readyWSL||t.wsl.empty())return {};
    if(op=="distribution"&&!distro.empty()&&iswalnum(distro.front())&&bootName(distro)&&
       std::any_of(online.begin(),online.end(),[&](const J& r){
        return r.at("source")=="WSL"&&r.at("id")==utf(distro);
    }))return {t.wsl,L"--install -d "+distro};
    if(op=="docker"&&t.docker.empty()&&!t.winget.empty())
        return {t.winget,L"install --exact --id Docker.DockerDesktop --source winget --interactive"};
    if(op=="openDocker"&&!t.docker.empty())return {t.docker,L""};
    return {};
}
std::future<bool> checking;
Handle child;
bool checked=false,platform=false;
string active,last;
DWORD result{};
// Check versions without asking either installer to modify the PC.
std::future<J> versionJob;
J versions=J::object();
string triplet(string value){
    auto start=value.find_first_of("0123456789");
    if(start==string::npos)return {};
    value.erase(0,start);
    auto end=value.find_first_not_of("0123456789.");
    if(end!=string::npos)value.resize(end);
    auto cut=value.find('.',value.find('.')==string::npos?value.size():value.find('.')+1);
    if(cut==string::npos)return {};
    value.resize(std::min(value.size(),value.find('.',cut+1)));
    try{updates::version(value);return value;}catch(...){return {};}
}
string desktopVersion(const wstring& file){
    DWORD ignored{},size=GetFileVersionInfoSizeW(file.c_str(),&ignored);
    if(!size||size>4*1024*1024)return {};
    std::vector<BYTE> bytes(size);UINT length{};void* raw{};
    if(!GetFileVersionInfoW(file.c_str(),0,size,bytes.data())||
       !VerQueryValueW(bytes.data(),L"\\",&raw,&length)||length<sizeof(VS_FIXEDFILEINFO))return {};
    auto info=static_cast<VS_FIXEDFILEINFO*>(raw);
    return std::format("{}.{}.{}",HIWORD(info->dwProductVersionMS),LOWORD(info->dwProductVersionMS),HIWORD(info->dwProductVersionLS));
}
J componentVersions(Tools t){
    J reportData={{"winget",!t.winget.empty()},{"docker",!t.docker.empty()}};
    string local,latest;
    auto put=[&](const char* keyName){
        J row={{"installed",local},{"latest",latest}};
        if(!local.empty()&&!latest.empty())row["upgrade"]=updates::version(latest)>updates::version(local);
        reportData[keyName]=row;local.clear();latest.clear();
    };
    if(!t.wsl.empty()){
        auto linesOut=capture(t.wsl,L"wsl.exe --version",true,false,10000);
        if(linesOut&&!linesOut->empty())local=triplet(utf(linesOut->front()));
    }
    auto release=capture(systemFile(L"curl.exe"),L"curl.exe -q -fsS --proto =https --connect-timeout 6 --max-time 12 --max-filesize 1048576 https://api.github.com/repos/microsoft/WSL/releases/latest",true,true,15000);
    if(release){
        string raw;for(auto& part:*release)raw+=utf(part);
        auto parsed=J::parse(raw,nullptr,false);
        if(parsed.is_object()&&parsed.contains("tag_name")&&parsed["tag_name"].is_string()&&parsed["prerelease"]==false)
            latest=triplet(parsed["tag_name"].get<string>());
    }
    put("wslVersion");
    if(!t.docker.empty())local=desktopVersion(t.docker);
    if(!t.winget.empty()){
        auto versionList=capture(t.winget,L"winget.exe show --id Docker.DockerDesktop --exact --source winget --versions --disable-interactivity",true,true,32000);
        if(versionList)for(auto& row:*versionList){
            auto text=utf(row);
            if(text.empty()||text.find_first_not_of("0123456789.")!=string::npos)continue;
            auto v=triplet(text);
            if(!v.empty()&&(latest.empty()||updates::version(v)>updates::version(latest)))latest=v;
        }
    }
    put("dockerVersion");
    return reportData;
}
void checkVersions(){
    if(!versionJob.valid()&&!child.value)versionJob=std::async(std::launch::async,componentVersions,tools());
    send({{"components",{{"checking",versionJob.valid()}}}});
}

void publish(){
    auto t=tools();
    send({{"firstRun",{{"checked",checked},{"checking",checking.valid()},{"platform",platform},
        {"wsl",!t.wsl.empty()},{"winget",!t.winget.empty()},{"docker",!t.docker.empty()},
        {"active",active},{"last",last},{"code",result}}}});
}
bool availableWSL(){
    // Windows can ship a stub even with no working WSL.
    auto file=systemFile(L"wsl.exe");
    return !file.empty()&&capture(file,L"wsl.exe --status",true,false,10000).has_value();
}
void probe(){
    if(!checking.valid()){
        checking=std::async(std::launch::async,availableWSL);
        refreshInventory();
    }
    publish();
}
void tick(){
    if(done(versionJob)){
        try{versions=versionJob.get();}catch(...){versions={{"failed",true}};}
        send({{"components",versions}});
    }
    if(done(checking)){
        platform=checking.get()||(inventory.known&&!inventory.entries.empty());
        checked=true;publish();
    }
    if(child.value&&WaitForSingleObject(child.value,0)==WAIT_OBJECT_0){
        if(!GetExitCodeProcess(child.value,&result))result=GetLastError();
        child.reset();last=active;active.clear();
        record(L"Setup",wide(last)+L" · "+to_wstring(result));probe();
        if(last=="updateDocker")checkVersions();
    }
}
void handle(const J& j){
    auto op=j.at("op").get<string>();
    if(op=="versions"){checkVersions();return;}
    if(op=="check"){last.clear();result=0;probe();return;}
    if(op=="dockerHelp"){launch(L"https://docs.docker.com/desktop/setup/install/windows-install/");return;}
    if(op=="wslHelp"){launch(L"https://learn.microsoft.com/windows/wsl/install");return;}
    if(child.value||checking.valid()||(!checked&&op!="updateDocker")||center::task.valid()||workspace::work.valid()||versionJob.valid()||operation.valid()||busyRuntime()||flow::running)
        return notice(tr(L"Busy. Retry shortly.",L"Идёт операция. Повторите позже."));
    auto distro=wide(j.value("id",""));
    auto step=command(tools(),op,platform,distro,center::items);
    if(step.file.empty()||(op=="distribution"&&std::any_of(inventory.entries.begin(),inventory.entries.end(),
        [&](auto& m){return !_wcsicmp(m.name.c_str(),distro.c_str());}))){
        notice(tr(L"Refresh setup and check the selection.",L"Обновите состояние и проверьте выбор."));return;
    }
    auto prompt=tr(L"Open setup",L"Открыть мастер")+wstring(L"\n")+step.file+L"\n"+step.args;
    if(op=="updateDocker")prompt+=tr(L"\nThis may restart Docker Desktop and interrupt containers. Save your work first.",L"\nВозможно прерывание работы контейнеров и перезапуск Docker Desktop. Сначала сохраните работу.");
    if(op=="platform")prompt+=tr(L"\nWindows may need a restart. Pulse will not reboot the PC.",L"\nМожет потребоваться перезагрузка Windows. Pulse не перезагрузит ПК.");
    if(op=="distribution")prompt+=tr(L"\nCreate the Linux user in the terminal. Close it when finished.",L"\nСоздайте пользователя Linux в терминале и закройте его по завершении.");
    if(!approve(prompt))return;
    SHELLEXECUTEINFOW start{sizeof(start)};
    start.fMask=SEE_MASK_NOCLOSEPROCESS|SEE_MASK_NOASYNC;
    start.hwnd=window;start.lpFile=step.file.c_str();start.lpParameters=step.args.c_str();
    start.lpVerb=step.elevate?L"runas":L"open";start.nShow=SW_SHOWNORMAL;
    last.clear();result=0;
    if(!ShellExecuteExW(&start)){
        result=GetLastError();last=op;publish();return;
    }
    if(op=="openDocker"||!start.hProcess){
        if(start.hProcess)CloseHandle(start.hProcess);
        probe();return;
    }
    child.value=start.hProcess;active=op;publish();
}
}
