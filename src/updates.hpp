// Only a stable, strictly newer package from this project's release feed is eligible.
// The UI sends operations, never an executable path, URL, command line or digest.
namespace updates {
namespace fs=std::filesystem;
using center::require;
constexpr auto fileName="WSL-Pulse-Setup-x64.exe";
constexpr auto preference=L"PulseUpdates.v1";
constexpr auto lastCheck=L"PulseCheckDay.v1";
constexpr auto endpoint=L"https://api.github.com/repos/Lujker/wsl-pulse/releases/latest";
std::array<int,3> version(const string& text){
    std::array<int,3> parts{};size_t begin=0;
    for(size_t i=0;i<3;i++){
        auto end=text.find('.',begin);
        require((end==string::npos)==(i==2));
        auto segment=text.substr(begin,end-begin);
        require(!segment.empty()&&segment.size()<=5&&segment.find_first_not_of("0123456789")==string::npos);
        require(segment.size()==1||segment.front()!='0');
        parts[i]=std::stoi(segment);begin=end+1;
    }
    return parts;
}
J inspectRelease(const J& release,string installedVersion=PULSE_VERSION){
    require(release.at("draft")==false&&release.at("prerelease")==false);
    auto tag=release.at("tag_name").get<string>();
    require(tag.starts_with("v"));
    auto candidate=version(tag.substr(1));
    auto suffix=installedVersion.find('-');
    auto installed=version(installedVersion.substr(0,suffix));
    if(candidate<installed||(candidate==installed&&suffix==string::npos))return {{"phase","current"},{"tag",tag}};
    auto expected="https://github.com/Lujker/wsl-pulse/releases/download/"+tag+"/"+fileName;
    J result;
    for(auto& asset:release.at("assets")){
        if(asset.at("name")!=fileName)continue;
        require(result.is_null()&&asset.at("state")=="uploaded"&&asset.at("browser_download_url")==expected);
        auto digest=asset.at("digest").get<string>();
        require(digest.starts_with("sha256:")&&center::checksum(wide(digest.substr(7))));
        require(asset.at("size").is_number_integer()&&asset.at("size")>0&&asset.at("size")<=67108864);
        result={{"phase","available"},{"tag",tag},{"url",expected},{"bytes",asset.at("size")},{"sha",digest.substr(7)}};
    }
    require(!result.is_null());
    return result;
}
J check(){
    auto output=capture(systemFile(L"curl.exe"),L"curl.exe -q -fsS --proto =https --connect-timeout 8 --max-time 20 --max-filesize 1048576 "+center::quotedArg(endpoint),true,true,24000);
    require(output.has_value());string json;
    for(auto& line:*output)json+=utf(line);
    return inspectRelease(J::parse(json));
}
fs::path location(){
    PWSTR local{};require(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&local)));
    fs::path dir=local;CoTaskMemFree(local);
    auto path=dir/L"WSL Pulse"/L"Updates"/L"WSL-Pulse-Setup-x64.exe";
    require(center::localPath(path.wstring()));
    return path;
}
bool verified(const fs::path& path,const J& info){
    return fs::is_regular_file(path)&&fs::file_size(path)==info.at("bytes").get<uint64_t>()&&
        !_wcsicmp(center::hashFile(path).c_str(),wide(info.at("sha")).c_str());
}
J download(J info){
    auto file=location();fs::create_directories(file.parent_path());
    if(!verified(file,info)){
        GUID guid{};wchar_t id[64]{};require(SUCCEEDED(CoCreateGuid(&guid))&&StringFromGUID2(guid,id,64)>0);
        auto tmp=file.parent_path()/(wstring(id)+L".part");
        struct Partial {fs::path path;~Partial(){std::error_code ec;fs::remove(path,ec);}} partial{tmp};
        require(center::execute(systemFile(L"curl.exe"),L"curl.exe -q -fsSL --proto =https --proto-redir =https --connect-timeout 10 --max-time 120 --max-filesize 67108864 -o "+
            center::quotedArg(tmp.wstring())+L" "+center::quotedArg(wide(info.at("url")))));
        require(verified(tmp,info));
        require(MoveFileExW(tmp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0);
    }
    require(verified(file,info));info["phase"]="ready";return info;
}
std::future<J> transfer;
J state={{"phase","idle"}};
DWORD level(){return std::min<DWORD>(2,setting(preference,0));}
DWORD day(){return DWORD(Runtime::clockSeconds()/86400);}
ULONGLONG nextCheck=GetTickCount64()+60000;
bool background=false;
void publish(){auto safe=state;safe.erase("url");safe["level"]=level();send({{"pulseUpdate",safe}});}
void begin(bool fetch,bool automatic){
    require(!transfer.valid());
    if(fetch){
        require(state.at("phase")=="available");
        transfer=std::async(std::launch::async,download,state);state["phase"]="downloading";
    }else{
        transfer=std::async(std::launch::async,check);state={{"phase","checking"}};
    }
    background=automatic;publish();
}
void tick(ULONGLONG now){
    if(IsUserAnAdmin())return;
    if(done(transfer)){
        try{
            state=transfer.get();
            if(state.at("phase")!="ready")remember(lastCheck,day());
            if(background&&state.at("phase")=="available"&&level()==2){begin(true,true);return;}
            if(background&&level()&&(state.at("phase")=="available"||state.at("phase")=="ready"))
                balloon(tr(L"Update available · Open About",L"Доступно обновление · Откройте «О программе»"));
        }catch(...){state={{"phase","error"}};}
        nextCheck=now+3600000;publish();
    }
    if(!transfer.valid()&&now>=nextCheck){
        nextCheck=now+3600000;
        if(level()&&setting(lastCheck,0)!=day())begin(false,true);
    }
}
Handle verifiedFile;
wstring installer;
void handle(const J& request){
    auto op=request.at("op");
    if(op=="read"){publish();return;}
    if(op=="level"){
        require(modes::integer(request.at("level"),0,2));
        DWORD next=request.at("level");
        remember(preference,next);require(level()==next);publish();
        if(next&&!transfer.valid())begin(false,true);
        return;
    }
    if(op=="check"||op=="download"){begin(op=="download",false);return;}
    require(op=="install"&&!transfer.valid()&&state.at("phase")=="ready"&&request.at("tag")==state.at("tag"));
    if(modes::blocked()||microsoft.valid()||!pendingApps.empty()||!queue.empty()||startupJob.valid())
        return notice(tr(L"Wait for active jobs to finish.",L"Дождитесь завершения активных задач."));
    if(!approve(tr(L"Exit the monitor and start the verified setup wizard for ",L"Закрыть монитор и открыть проверенный установщик ")+wide(state.at("tag"))+
        tr(L"? Save any drafts first. Monitoring pauses until Pulse restarts.",L"? Сначала сохраните черновики. Мониторинг приостановится до запуска Pulse.")))return;
    auto file=location();
    verifiedFile.reset();
    verifiedFile.value=CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    if(verifiedFile.value==INVALID_HANDLE_VALUE||!verified(file,state)){
        verifiedFile.reset();state={{"phase","error"}};publish();return;
    }
    installer=file.wstring();
    if(!PostMessageW(panel,WM_APP+47,0,0)){installer.clear();verifiedFile.reset();throw std::runtime_error("setup");}
}
void finish(){
    if(installer.empty())return;
    if(modes::blocked()||microsoft.valid()||working()||!pendingApps.empty()||!queue.empty()||startupJob.valid()){
        verifiedFile.reset();installer.clear();notice(tr(L"Busy",L"Занято"));return;
    }
    DestroyWindow(panel);
}
int launch(){
    if(installer.empty())return 0;
    STARTUPINFOW si{sizeof(si)};PROCESS_INFORMATION pi{};
    auto cmd=center::quotedArg(installer)+(russian?L" /LANG=russian":L" /LANG=english");
    if(!CreateProcessW(installer.c_str(),cmd.data(),nullptr,nullptr,FALSE,0,nullptr,fs::path(installer).parent_path().c_str(),&si,&pi)){
        MessageBoxW(nullptr,tr(L"Could not open Setup. Restart WSL Pulse.",L"Не удалось открыть установщик. Запустите WSL Pulse снова."),L"WSL Pulse",MB_ICONERROR);
        return 1;
    }
    CloseHandle(pi.hThread);CloseHandle(pi.hProcess);return 0;
}
} // namespace updates
