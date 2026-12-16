// Manual diagnostics and per-distribution tools, inside desk. All slow I/O runs off the UI thread.
namespace workspace {
using center::require;
namespace fs=std::filesystem;
ScanPipe scan;
std::future<J> work;
wstring machine;
string operationName;
bool changing=false;
J hostSettings(const J& request,fs::path file){
    require(center::localPath(file.wstring()));
    bool exists=fs::exists(file);
    require(!exists||fs::file_size(file)<65536);
    auto hash=exists?center::hashFile(file):L"new";
    require(!hash.empty());
    std::ifstream in(file,std::ios::binary);
    require(!exists||in.good());
    string raw((std::istreambuf_iterator<char>(in)),{});
    in.close();
    require(raw.find('\0')==string::npos);
    auto nl=raw.find("\r\n")!=string::npos?"\r\n":"\n";
    std::vector<string> lines;
    std::map<string,size_t> positions;
    const std::set<string> allowed={"memory","processors","swap","localhostforwarding"};
    J values=J::object();
    auto trim=[](string t){
        if(t.starts_with("\xef\xbb\xbf"))t.erase(0,3);
        auto first=t.find_first_not_of(" \t\r\n");
        if(first==string::npos)return string{};
        t=t.substr(first,t.find_last_not_of(" \t\r\n")-first+1);
        for(auto& c:t)if(c>='A'&&c<='Z')c+=32;
        return t;
    };
    bool section=false,seen=false;size_t insertAt=0;
    for(size_t p=0;p<raw.size();){
        auto end=raw.find('\n',p);if(end==string::npos)end=raw.size();else ++end;
        lines.push_back(raw.substr(p,end-p));p=end;
        auto t=trim(lines.back());
        if(t.starts_with("[")){
            section=t=="[wsl2]";
            if(section){require(!seen);seen=true;}
        }
        if(!section)continue;
        insertAt=lines.size();
        auto eq=t.find('=');if(eq==string::npos)continue;
        auto field=trim(t.substr(0,eq));if(!allowed.contains(field))continue;
        require(!positions.contains(field));positions[field]=lines.size()-1;
        values[field]=trim(t.substr(eq+1));
    }
    if(!request.contains("field"))return {{"revision",utf(hash)},{"values",values}};
    require(utf(hash)==request.at("revision").get<string>());
    string keyName=request.at("field"),valueText=request.at("value");
    require(allowed.contains(keyName));
    if(valueText!="default"){
        if(keyName=="localhostforwarding")require(valueText=="true"||valueText=="false");
        else{
            string digits=valueText;
            if(keyName!="processors"){
                require(digits.ends_with("GB")||digits.ends_with("MB"));
                digits.resize(digits.size()-2);
            }
            require(!digits.empty()&&digits.size()<=6&&digits.find_first_not_of("0123456789")==string::npos);
            int n=std::stoi(digits);
            if(keyName=="processors")require(n>=1&&DWORD(n)<=GetActiveProcessorCount(ALL_PROCESSOR_GROUPS));
            else require((keyName=="swap"||n>0)&&n<=(valueText.ends_with("GB")?512:524288));
        }
    }
    auto entry=valueText=="default"?string{}:(keyName=="localhostforwarding"?"localhostForwarding":keyName)+"="+valueText+nl;
    if(positions.contains(keyName)){
        auto& line=lines[positions.at(keyName)];
        line=entry;
    }else if(!entry.empty()){
        if(!lines.empty()&&!lines.back().ends_with("\n"))lines.back()+=nl;
        if(!seen){lines.push_back(string("[wsl2]")+nl);insertAt=lines.size();}
        lines.insert(lines.begin()+insertAt,entry);
    }
    string next;for(auto& part:lines)next+=part;
    if(raw==next)return hostSettings(J::object(),file);
    auto tmp=file.wstring()+L".pulse-new";
    auto backup=file.wstring()+L".pulse-"+hash.substr(0,12)+L".bak";
    require(center::localPath(tmp)&&center::localPath(backup));
    Handle out(CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
    require(out.value!=INVALID_HANDLE_VALUE);
    DWORD wrote{};bool ok=WriteFile(out.value,next.data(),DWORD(next.size()),&wrote,nullptr)&&wrote==next.size()&&FlushFileBuffers(out.value);
    out.reset();
    if(ok&&exists){
        ok=center::hashFile(file)==hash&&
            (CopyFileW(file.c_str(),backup.c_str(),TRUE)||center::hashFile(backup)==hash)&&
            ReplaceFileW(file.c_str(),tmp.c_str(),nullptr,0,nullptr,nullptr);
    }else if(ok)ok=MoveFileW(tmp.c_str(),file.c_str())!=0;
    if(!ok)DeleteFileW(tmp.c_str());
    require(ok);
    return hostSettings(J::object(),file);
}
wstring dockerClient(){
    for(auto folder:{&FOLDERID_ProgramFiles,&FOLDERID_LocalAppData}){
        PWSTR base{};if(FAILED(SHGetKnownFolderPath(*folder,0,nullptr,&base)))continue;
        wstring file=wstring(base)+(folder==&FOLDERID_ProgramFiles?L"\\Docker\\Docker":L"\\Programs\\DockerDesktop")+L"\\resources\\bin\\docker.exe";
        CoTaskMemFree(base);
        if(localApp(file))return file;
    }
    return {};
}
bool containerId(const wstring& id){
    return id.size()==64&&id.find_first_not_of(L"0123456789abcdef")==wstring::npos;
}
// Build only fixed CLI verbs. The WebView cannot provide switches, a host or a command.
struct DockerChange {wstring args,en,ru;};
DockerChange dockerChange(const J& j){
    auto verb=j.at("action").get<string>();
    if(verb=="cleanImages")return {L"image prune --force",L"Remove dangling images not used by containers.",L"Удалить образы без тегов, не используемые контейнерами."};
    if(verb=="cleanNetworks")return {L"network prune --force",L"Remove all unused custom networks.",L"Удалить все неиспользуемые пользовательские сети."};
    if(verb=="cleanCache")return {L"builder prune --force",L"Remove dangling build cache. Future builds may take longer.",L"Очистить невостребованный кэш сборки. Следующая сборка может занять больше времени."};
    auto id=wide(j.at("resource"));
    if(verb=="removeImage"){
        require(id.starts_with(L"sha256:")&&containerId(id.substr(7)));
        return {L"image rm --no-prune "+id,L"Remove image by ID?",L"Удалить образ по ID?"};
    }
    if(verb=="removeNetwork"){
        require(containerId(id));
        return {L"network rm "+id,L"Remove this network?",L"Удалить эту сеть?"};
    }
    require(verb=="removeVolume"&&id.size()>=2&&id.size()<=255&&iswalnum(id.front())&&
        id.find_first_not_of(L"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_.-")==wstring::npos&&
        j.at("confirm")==j.at("resource"));
    return {L"volume rm "+id,L"Permanently delete the volume and all its data?",L"Безвозвратно удалить том и все данные в нём?"};
}
bool maintenance(const string& a){
    return a=="removeImage"||a=="removeVolume"||a=="removeNetwork"||
           a=="cleanImages"||a=="cleanNetworks"||a=="cleanCache";
}
J docker(const J& request){
    auto cli=dockerClient();require(!cli.empty());
    auto call=[&](const wstring& args,DWORD ms=9000){
        return capture(cli,L"docker.exe --host npipe:////./pipe/dockerDesktopLinuxEngine "+args,true,true,ms);
    };
    string action=request.value("action","");
    J result;
    if(maintenance(action)){
        auto change=dockerChange(request);
        // --force on prune only skips Docker's console prompt after Pulse has asked.
        // Never interrupt a destructive operation or force-remove an individual object.
        auto reply=capture(cli,L"docker.exe --host npipe:////./pipe/dockerDesktopLinuxEngine "+change.args,false,true);
        result["changed"]=reply.has_value();
        result["operation"]=action;
        if(reply&&!reply->empty()&&action.starts_with("clean"))result["summary"]=utf(reply->back().substr(0,200));
    }else if(!action.empty()){
        auto id=wide(request.at("container"));require(containerId(id));
        if(action=="logs"){
            auto logs=call(L"container logs --tail 150 --timestamps "+id);
            require(logs.has_value());return {{"log",linesJson(logs)},{"container",utf(id)}};
        }
        require(action=="start"||action=="stop"||action=="restart"||action=="pause"||action=="unpause");
        auto reply=call(L"container "+wide(action)+L" "+id,45000);
        require(reply&&reply->size()==1&&reply->front()==id);
        result["changed"]=true;
    }
    auto list=[&](const wstring& cmd,const char* keyName){
        auto raw=call(cmd+L" --format json");
        if(!raw){result[keyName]=nullptr;return;}
        J listRows=J::array();
        for(auto& line:*raw){
            auto obj=J::parse(utf(line),nullptr,false);
            if(!obj.is_object())continue;
            J row=J::object();
            for(auto field:{"ID","Name","Names","Image","Ports","State","Status","Repository","Tag","Size","Driver","Scope","CreatedAt","Digest","CPUPerc","MemUsage","NetIO"})
                if(obj.contains(field)&&obj[field].is_string())row[field]=obj[field];
            listRows.push_back(row);if(listRows.size()>=750)break;
        }
        result[keyName]=listRows;
    };
    list(L"container ls --all --no-trunc","containers");
    if(result["containers"].is_null()){result["error"]="docker";return result;}
    list(L"image ls --no-trunc","images");list(L"volume ls","volumes");list(L"network ls --no-trunc","networks");
    if(!result["containers"].empty())list(L"stats --no-stream --no-trunc","stats");
    return result;
}
J collect(const wstring& distro,const string& op,const J& j){
    if(op=="health"){
        J results=J::object();
        for(auto item:{"net","journal","copies"}){
            try{results[item]=collect(distro,item,j);}
            catch(...){results[item]={{"error","failed"}};}
        }
        return results;
    }
    if(op=="docker")return docker(j);
    if(op=="host"){
        PWSTR base{};require(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Profile,0,nullptr,&base)));
        fs::path file=fs::path(base)/L".wslconfig";CoTaskMemFree(base);
        return hostSettings(j,file);
    }
    if(op=="homeCopy"){
        Policy policyCopy{};policyCopy.name=distro;
        auto resultPath=script(1,policyCopy,false);
        if(!resultPath.ends_with(L".tar.gz"))return {{"error","backup"}};
        return {{"saved",utf(resultPath)}};
    }
    if(op=="copies"){
        J listRows=J::array(),homes=J::array();
        auto folder=homeArchiveFolder();
        std::error_code issue;
        if(!folder.empty())for(auto& file:fs::directory_iterator(folder,issue)){
            auto name=file.path().filename().wstring();
            if(!name.starts_with(distro+L"~")||(!name.ends_with(L".tar.gz")&&!name.ends_with(L".tar.gz.partial")))continue;
            if(!file.is_regular_file(issue)||file.is_symlink(issue))continue;
            auto size=file.file_size(issue);
            if(!issue)homes.push_back({{"name",utf(name)},{"size",size/1048576.},{"partial",name.ends_with(L".partial")}});
        }
        std::sort(homes.begin(),homes.end(),[](const J& a,const J& b){return a.at("name")>b.at("name");});
        if(homes.size()>25)homes.erase(homes.begin()+25,homes.end());
        for(auto row:j.at("archives")){
            if(row.at("machine")!=utf(distro))continue;
            auto file=wide(row.at("path"));
            std::error_code ec;
            if(center::localPath(file)&&fs::is_regular_file(file,ec)){
                auto size=fs::file_size(file,ec);if(!ec)row["size"]=size/1048576.;
                auto stamp=fs::last_write_time(file,ec);
                if(!ec)row["modified"]=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::clock_cast<std::chrono::system_clock>(stamp).time_since_epoch()).count();
                if(row.at("path")==j.value("verify",""))row["verified"]=row.at("sha")==utf(center::hashFile(file));
            }else row["missing"]=true;
            listRows.push_back(row);
        }
        J historyData={{"copies",listRows},{"homes",homes},{"archiveFolder",utf(folder)}};
        ULARGE_INTEGER remaining{};
        if(!folder.empty()&&GetDiskFreeSpaceExW(fs::path(folder).parent_path().parent_path().c_str(),&remaining,nullptr,nullptr))
            historyData["availableMB"]=remaining.QuadPart/1048576.;
        return historyData;
    }
    require(bootName(distro)&&runningNow(distro));
    bool writing=j.contains("field");
    bool storage=op=="browse"||op=="erase"||op=="cache";
    bool root=writing||storage||op=="disk"||(op=="hosts"&&j.contains("action"));
    storage=storage||op=="fileop"||op=="detail"||op=="preview"||op=="location";
    auto args=prefix(distro,root)+L"python3 -I -c "+flow::hookProgram(storage?105:104)+L" "+wide(op);
    if(writing){
        auto keyName=wide(j.at("field")),v=wide(j.at("value")),rev=wide(j.at("revision"));
        require(op=="config"&&center::checksum(rev)&&keyName.size()<64&&
            keyName.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ.")==wstring::npos&&
            (v==L"true"||v==L"false"||v==L"default"));
        args+=L" "+keyName+L" "+v+L" "+rev;
    }
    if(storage||op=="hosts"||op=="folder"||op=="files"||op=="disk"){
        J params=J::object();
        for(auto param:{"action","name","folder","ip","revision","offset","confirm","source","destination","pid"})
            if(j.contains(param))params[param]=j.at(param).get<string>();
        auto payload=params.dump();
        require(payload.size()<=3500);
        args+=L" ";
        for(unsigned char c:payload)args+=std::format(L"{:02x}",c);
    }
    require(args.size()<32000);
    auto data=capture(systemFile(L"wsl.exe"),args,op!="disk"&&op!="erase"&&op!="cache"&&op!="fileop",true,22000,op=="disk"?&scan:nullptr);
    if(!data||data->size()!=1)return {{"error","python"}};
    J result=J::parse(utf(data->front()));
    require(result.is_object());
    if(op=="net"&&setting((L"NetworkChecks/"+distro).c_str(),0)){
        if(auto flags=networkChecks())result["flags"]=*flags;
        auto port=setting((L"HttpPort/"+distro).c_str(),0);
        if(port)result["localHttp"]=profileHttp(port);
    }
    return result;
}
void publish(const J& result){
    send({{"workspace",{{"op",operationName},{"machine",utf(machine)},{"data",result}}}});
}
void tick(){
    if(!done(work)){
        if(work.valid()&&operationName=="disk"){
            string chunk;
            {std::lock_guard lock(scan.guard);chunk.swap(scan.latest);}
            if(!chunk.empty()){
                auto partial=J::parse(chunk,nullptr,false);
                if(partial.is_object()){partial["scanning"]=true;publish(partial);}
            }
        }
        return;
    }
    J result;
    try{result=work.get();}catch(...){result={{"error","failed"}};}
    if(changing){
        bool partial=false;
        if(operationName=="cache"&&result.contains("items"))
            for(const auto& row:result["items"])if(row.value("failed",false))partial=true;
        record(machine.empty()?L"Windows":machine,wide(operationName)+(result.contains("error")?L" · Failed":partial?L" · Partial":L" · OK"));
    }
    changing=false;publish(result);
}
// Outbound shell drag supplies a Windows data object with copy as the only effect.
void dragOut(const wstring& distro,const wstring& path){
    require(available(distro)&&bootName(distro)&&isUp(distro)&&path.starts_with(L"/")&&path.size()>1&&
        path.size()<=1024&&path.find_first_of(L"\\:*?\"<>|")==wstring::npos&&path.find(L'\0')==wstring::npos);
    if(!(GetAsyncKeyState(VK_LBUTTON)&0x8000))return;
    for(auto& part:fs::path(path).relative_path())require(part!=L"."&&part!=L".."&&!part.wstring().ends_with(L".")&&!part.wstring().ends_with(L" "));
    auto unc=L"\\\\wsl.localhost\\"+distro+path;
    std::replace(unc.begin(),unc.end(),L'/',L'\\');
    if(FAILED(OleInitialize(nullptr)))return;
    {
        PIDLIST_ABSOLUTE pidl{};
        if(SUCCEEDED(SHParseDisplayName(unc.c_str(),nullptr,&pidl,0,nullptr))){
            ComPtr<IShellFolder> parent;
            PCUITEMID_CHILD leaf{};
            ComPtr<IDataObject> object;
            if(SUCCEEDED(SHBindToParent(pidl,IID_PPV_ARGS(&parent),&leaf))&&
               SUCCEEDED(parent->GetUIObjectOf(window,1,&leaf,IID_IDataObject,nullptr,reinterpret_cast<void**>(object.GetAddressOf())))){
                DWORD effect{};
                SHDoDragDrop(window,object.Get(),nullptr,DROPEFFECT_COPY,&effect);
            }
            CoTaskMemFree(pidl);
        }
    }
    OleUninitialize();
}
void handle(J j,const wstring& distro){
    auto op=j.at("op").get<string>();
    if(op=="cancelDisk"){
        if(work.valid()&&operationName=="disk"&&distro==machine)scan.cancel=true;
        return;
    }
    const std::set<string> allowed={"fileop","detail","location","preview","homeCopy","browse","erase","cache","folder","files","hosts","health","io","net","journal","allLogs","disk","packages","config","host","docker","copies"};
    require(allowed.contains(op));
    bool external=op=="docker"||op=="host";
    if(!external)require(available(distro)&&bootName(distro));
    if(work.valid()||center::task.valid()||operation.valid()||busyRuntime()||firstRun::child.value){
        send({{"workspace",{{"op",op},{"machine",utf(distro)},{"data",{{"error","busy"}}}}}});return;
    }
    if(op=="copies"||op=="health")j["archives"]=load(L"Exports.v1",J::array());
    if(!external&&op!="copies")require(isUp(distro));
    bool edit=j.contains("field");
    string action=j.value("action","");
    require(!edit||op=="config"||op=="host");
    if(op=="fileop")require(action=="copy"||action=="move"||action=="rename"||action=="mkdir"||action=="import");
    else if(op=="cache"){
        if(!action.empty()&&action!="recommended"){
            require(action.size()<=40&&action.back()!=',');
            std::istringstream input(action);
            for(string target;std::getline(input,target,',');)
                require(target=="apt"||target=="dnf"||target=="zypper"||target=="rotated"||target=="journal");
        }
    }
    else if(op=="folder")require(action=="mkdir"||action=="rmdir");
    else if(op=="hosts")require(!j.contains("action")||action=="add"||action=="remove");
    else require(action.empty()||op=="docker");
    auto textField=[&](const char* param,size_t max){
        auto v=wide(j.at(param));require(!v.empty()&&v.size()<=max);
        for(auto c:v)require(c>=32&&!(c>=0x202a&&c<=0x202e)&&!(c>=0x2066&&c<=0x2069));
        return v;
    };
    if(op=="files")textField("name",200);
    if(op=="detail"||op=="preview"||op=="browse"||op=="erase"||op=="disk"||op=="folder")require(textField("folder",1024).starts_with(L"/"));
    if(op=="hosts"&&action.empty())require(!j.contains("ip")&&!j.contains("revision")&&!j.contains("name"));
    bool modify=edit||op=="homeCopy"||op=="erase"||(!action.empty()&&action!="logs");
    if(modify&&(op=="fileop"||op=="cache"||op=="erase"||op=="homeCopy"))require(controllable(distro));
    if(modify||op=="disk"){
        wstring details;
        if(op=="fileop"){
            auto name=textField("name",255),dest=textField("destination",1024);
            require(name!=L"."&&name!=L".."&&name.find(L'/')==wstring::npos&&dest.starts_with(L"/"));
            details=distro+L" · "+(action=="copy"?tr(L"Copy",L"Копирование"):action=="rename"?tr(L"Rename",L"Переименование"):
                 action=="move"?tr(L"Move",L"Перемещение"):action=="import"?tr(L"Copy from Windows",L"Копирование из Windows"):tr(L"New folder",L"Новая папка"));
            if(action=="import"){
                auto path=textField("source",1024);
                require(center::localPath(path)&&fs::path(path).filename()==name&&fs::is_regular_file(path)&&
                    !(GetFileAttributesW(path.c_str())&FILE_ATTRIBUTE_REPARSE_POINT));
                details+=L"\n"+path;
            }else if(action!="mkdir"){
                auto path=textField("folder",1024);
                require(path.starts_with(L"/")&&path!=L"/"&&center::checksum(textField("revision",64)));
                details+=L"\n"+path;
            }
            details+=L"\n→ "+dest+(dest==L"/"?L"":L"/")+name+tr(L"\nAs Linux user, no overwrite.",L"\nОт пользователя Linux, без перезаписи.");
        }else if(op=="erase"){
            auto path=textField("folder",1024),leaf=textField("confirm",255);
            require(path.size()>1&&leaf==path.substr(path.rfind(L'/')+1)&&center::checksum(textField("revision",64)));
            details=distro+L"\n"+path+tr(L"\nPermanently remove this item and all its contents as Linux root? There is no recycle bin.",
                L"\nУдалить этот объект и всё его содержимое от root Linux безвозвратно? Корзины нет.");
        }else if(op=="cache"){
            details=distro+L" · "+wide(action)+L"\n";
            auto cacheIncludes=[&](const string& part){return action=="recommended"||action.find(part)!=string::npos;};
            if(cacheIncludes("apt")||cacheIncludes("dnf")||cacheIncludes("zypper"))details+=tr(L"Clear downloaded package archives.\n",L"Очистить скачанные архивы пакетов.\n");
            if(cacheIncludes("journal"))details+=tr(L"Vacuum archived systemd journals older than 14 days.\n",L"Удалить архивы systemd старше 14 дней.\n");
            if(cacheIncludes("rotated"))details+=tr(L"Delete compressed system log rotations older than 14 days.",L"Удалить сжатые ротации системных журналов старше 14 дней.");
        }else if(op=="homeCopy"){
            details=distro+tr(L"\nArchive /home with current Linux user permissions to ",L"\nСохранить /home с правами текущего пользователя Linux в ")+homeArchiveFolder();
        }else if(op=="hosts"){
            require(controllable(distro)&&center::checksum(wide(j.at("revision"))));
            auto host=textField("name",253),ip=textField("ip",45);
            details=distro+L" · /etc/hosts · root\n"+(action=="add"?tr(L"Add",L"Добавить"):tr(L"Remove",L"Удалить"))+
                L" · "+ip+L" → "+host+tr(L"\nBack up the current file first.",L"\nСначала будет сохранена копия файла.");
        }else if(op=="folder"){
            auto name=textField("name",255);
            require(controllable(distro)&&name!=L"."&&name!=L".."&&name.find(L'/')==wstring::npos);
            details=distro+L"\n"+(action=="mkdir"?tr(L"Create directory",L"Создать каталог"):tr(L"Remove empty directory",L"Удалить пустой каталог"))+
                L"\n"+textField("folder",1024)+L"/"+name;
        }else if(op=="docker"&&maintenance(action)){
            auto change=dockerChange(j);
            details=L"Docker Desktop · Linux\n"+wstring(tr(change.en.c_str(),change.ru.c_str()));
            if(action.starts_with("remove"))details+=L"\n"+wide(j.at("resource"));
        }else if(op=="docker"){
            auto id=wide(j.at("container"));require(containerId(id));
            require(action=="start"||action=="stop"||action=="restart"||action=="pause"||action=="unpause");
            details=L"Docker Desktop · "+wide(action)+L"\n"+id;
        }else if(op=="disk")details=distro+L" · "+textField("folder",1024)+tr(L"\nMeasure folder sizes as Linux root? May temporarily increase disk I/O.",
                                                L"\nИзмерить размеры папок от root Linux? Нагрузка на диск временно возрастёт.");
        else{
            if(op=="config")require(controllable(distro));
            auto keyName=wide(j.at("field")),v=wide(j.at("value"));
            require(keyName.size()<64&&v.size()<16&&keyName.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ.")==wstring::npos&&
                v.find_first_not_of(L"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ")==wstring::npos);
            details=(op=="host"?wstring(L".wslconfig · WSL 2"):distro+L" · /etc/wsl.conf · root")+L"\n"+keyName+L" = "+v+
                tr(L"\nBack up the existing file and apply on the next restart. No restart now.",L"\nСохранить копию текущего файла. Изменения вступят в силу при следующем запуске. Перезапуска сейчас не будет.");
        }
        if(!approve(details))return;
    }
    if(op=="disk"){std::lock_guard lock(scan.guard);scan.cancel=false;scan.latest.clear();}
    operationName=op;machine=distro;changing=modify;
    work=std::async(std::launch::async,collect,distro,op,j);
    publish(nullptr);
}
}
