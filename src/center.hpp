// Included from desktop.hpp, inside desk. Only a host-side action may start a job.
namespace center {
namespace fs=std::filesystem;
constexpr wchar_t feedsKey[]=L"CatalogFeeds.v1";
J feeds=load(feedsKey,J::array()),items=J::array(),lastResult;
std::future<J> task;
wstring active,target;
void require(bool ok){if(!ok)throw std::runtime_error("invalid input");}
wstring quotedArg(const wstring& s){
    require(s.find_first_of(L"\"\r\n")==wstring::npos&&s.find(L'\0')==wstring::npos);
    return L"\""+s+(s.ends_with(L"\\")?L"\\":L"")+L"\"";
}
bool localPath(const wstring& path){
    if(path.size()<4||path.size()>230||!iswalpha(path[0])||path.substr(1,2)!=L":\\"||
       path.find_first_of(L"\"<>|?*/:\n\r",2)!=wstring::npos||path.find(L'\0')!=wstring::npos||
       path.ends_with(L".")||path.ends_with(L" ")||GetDriveTypeW(path.substr(0,3).c_str())!=DRIVE_FIXED)return false;
    fs::path componentPath;
    for(auto& part:fs::path(path)){
        if(part==L".."||part==L".")return false;
        componentPath/=part;
        if(!componentPath.has_root_directory())continue;
        auto a=GetFileAttributesW(componentPath.c_str());
        if(a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_REPARSE_POINT))return false;
    }
    return true;
}
bool https(const wstring& s){
    return s.starts_with(L"https://")&&s.size()>9&&s.size()<1800&&s[8]!=L'/'&&s[8]!=L'-'&&
        s.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-./_~:%?=&+")==wstring::npos;
}
bool checksum(const wstring& s){return s.size()==64&&s.find_first_not_of(L"abcdefABCDEF0123456789")==wstring::npos;}
#include "sha.hpp"
J disk(const wstring& name){
    J result=J::object();
    const wstring root=L"Software\\Microsoft\\Windows\\CurrentVersion\\Lxss";
    HKEY registry{};
    if(RegOpenKeyExW(HKEY_CURRENT_USER,root.c_str(),0,KEY_READ,&registry))return result;
    for(DWORD i=0;i<512;i++){
        wchar_t id[128]{};DWORD len=128;
        if(RegEnumKeyExW(registry,i,id,&len,nullptr,nullptr,nullptr,nullptr))break;
        auto read=[&](const wchar_t* field){
            wchar_t v[1024]{};DWORD n=sizeof(v);
            return RegGetValueW(registry,id,field,RRF_RT_REG_SZ|RRF_RT_REG_EXPAND_SZ,nullptr,v,&n)?wstring{}:wstring(v);
        };
        if(read(L"DistributionName")!=name)continue;
        auto base=read(L"BasePath"),file=read(L"VhdFileName");
        if(base.starts_with(L"\\\\?\\"))base.erase(0,4);
        if(file.empty())file=L"ext4.vhdx";
        if(!localPath(base)||fs::path(file).filename()!=file)break;
        auto p=fs::path(base)/file;
        result["location"]=utf(base);result["identity"]=utf(id);
        ULARGE_INTEGER free{};
        if(GetDiskFreeSpaceExW(base.c_str(),&free,nullptr,nullptr))result["freeMB"]=free.QuadPart/1048576.;
        DWORD high{};
        SetLastError(NO_ERROR);
        DWORD low=GetCompressedFileSizeW(p.c_str(),&high);
        if(low!=INVALID_FILE_SIZE||GetLastError()==NO_ERROR)result["vhdMB"]=(ULONGLONG(high)<<32|low)/1048576.;
        break;
    }
    RegCloseKey(registry);
    return result;
}
// Long operations drain output to NUL. Never kill a disk operation on a UI timeout.
bool execute(const wstring& exe,wstring args){
    SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
    Handle nul(CreateFileW(L"NUL",GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,0,nullptr));
    if(nul.value==INVALID_HANDLE_VALUE)return false;
    STARTUPINFOW si{};si.cb=sizeof(si);si.dwFlags=STARTF_USESTDHANDLES;
    si.hStdOutput=si.hStdError=si.hStdInput=nul.value;
    PROCESS_INFORMATION pi{};
    if(!CreateProcessW(exe.c_str(),args.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi))return false;
    Handle process(pi.hProcess),thread(pi.hThread);
    DWORD code{};
    return WaitForSingleObject(process.value,INFINITE)==WAIT_OBJECT_0&&GetExitCodeProcess(process.value,&code)&&!code;
}
bool run(const wstring& args){return execute(systemFile(L"wsl.exe"),L"wsl.exe "+args);}
struct ReleaseSource {const char *id,*repo,*title;};
constexpr ReleaseSource suggestions[]={
    {"NixOS","nix-community/NixOS-WSL","NixOS-WSL"},
    {"CachyOS","CachyOS/cachyos-wsl","CachyOS"}
};
string api(const ReleaseSource& src){return string("https://api.github.com/repos/")+src.repo+"/releases/latest";}
J suggested(){
    J result=J::array();
    for(auto& src:suggestions)result.push_back({{"id",src.id},{"title",src.title},{"repo",src.repo},{"url",api(src)}});
    return result;
}
J releaseImage(const ReleaseSource& src,const J& release){
    auto tag=release.at("tag_name").get<string>();
    require(!tag.empty()&&tag.size()<64&&tag.find_first_not_of("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz._-")==string::npos);
    require(!release.value("draft",false)&&!release.value("prerelease",false));
    const auto file=string(src.id)=="NixOS"?string("nixos.wsl"):"cachyos-"+tag+".wsl";
    const auto url=string("https://github.com/")+src.repo+"/releases/download/"+tag+"/"+file;
    for(auto& asset:release.at("assets")){
        if(asset.value("name","")!=file||asset.value("browser_download_url","")!=url)continue;
        auto digest=asset.at("digest").get<string>();
        require(digest.starts_with("sha256:")&&checksum(wide(digest.substr(7)))&&asset.at("size")>0);
        return {{"id",src.id},{"title",string(src.title)+" · "+tag},{"source",src.repo},
                {"url",url},{"sha",digest.substr(7)},{"bytes",asset.at("size")}};
    }
    throw std::runtime_error("No supported x64 release");
}
string repository(const string& url){
    const string base="https://api.github.com/repos/",suffix="/releases/latest";
    if(!url.starts_with(base)||!url.ends_with(suffix)||url.size()<=base.size()+suffix.size())return {};
    auto repo=url.substr(base.size(),url.size()-base.size()-suffix.size());
    auto slash=repo.find('/');
    if(!slash||slash==string::npos||slash+1==repo.size()||slash!=repo.rfind('/')||repo.find("..")!=string::npos||
        repo.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._/")!=string::npos)return {};
    return repo;
}
J communityImages(const string& repo,const J& release){
    auto tag=release.at("tag_name").get<string>();
    const string safe="0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz._-";
    require(!tag.empty()&&tag.size()<64&&tag.find_first_not_of(safe)==string::npos&&tag.find("..")==string::npos);
    require(!release.value("draft",false)&&!release.value("prerelease",false));
    J out=J::array();
    for(auto& file:release.at("assets")){
        if(!file.is_object()||!file.contains("digest")||!file.at("digest").is_string()||!file.contains("size")||
           !file.at("size").is_number_integer()||file.at("size")<=0||file.at("size")>17179869184LL)continue;
        string asset=file.value("name",""),digest=file.at("digest");
        if(asset.size()>144||!asset.ends_with(".wsl")||asset.find_first_not_of(safe)!=string::npos)continue;
        auto lower=asset;for(auto& c:lower)c=char(tolower(static_cast<unsigned char>(c)));
        if(lower.find("arm")!=string::npos||lower.find("aarch")!=string::npos||
           (lower.find("x64")==string::npos&&lower.find("amd64")==string::npos&&lower.find("x86_64")==string::npos))continue;
        auto url="https://github.com/"+repo+"/releases/download/"+tag+"/"+asset;
        if(file.value("browser_download_url","")!=url||!digest.starts_with("sha256:")||!checksum(wide(digest.substr(7))))continue;
        auto name=repo.substr(repo.find('/')+1);
        if(!bootName(wide(name)))name="Linux";
        out.push_back({{"id",name},{"title",asset+" · "+tag},{"source",repo},{"url",url},{"sha",digest.substr(7)},{"bytes",file.at("size")}});
        if(out.size()==32)break;
    }
    require(!out.empty());return out;
}
J uniqueImages(const J& entries){
    J result=J::array();std::set<string> seen;
    for(auto& row:entries){
        auto fingerprint=row.contains("sha")?row.at("sha").get<string>():row.at("id").get<string>();
        for(auto& c:fingerprint)c=char(tolower(static_cast<unsigned char>(c)));
        if(seen.insert(fingerprint).second)result.push_back(row);
        if(result.size()>=500)break;
    }
    return result;
}
constexpr auto cacheKey=L"CatalogCache.v1";
J cached(){
    auto list=load(cacheKey,J::array());
    if(list.size()>500)return J::array();
    for(auto& row:list)for(auto k:{"id","title","source"})if(!row.contains(k)||!row.at(k).is_string())return J::array();
    return list;
}
J listOnline(const J& urls){
    J entries=J::array(),errors=J::array();
    auto data=capture(systemFile(L"wsl.exe"),L"wsl.exe --list --online",true,false,35000);
    if(data)for(auto& line:*data){
        std::wistringstream in(line);wstring id,title;
        if(!(in>>id)||id==L"NAME"||!bootName(id))continue;
        std::getline(in>>std::ws,title);
        if(title.empty()||line.find(L"  ")==wstring::npos)continue;
        entries.push_back({{"id",utf(id)},{"title",utf(title)},{"source","WSL"}});
    }
    if(entries.empty())errors.push_back("WSL");
    for(auto& entry:urls)try{
        if(!entry.at("on").get<bool>())continue;
        auto url=wide(entry.at("url"));require(https(url));
        auto dataUrl=capture(systemFile(L"curl.exe"),L"curl.exe -q -fsSL --proto =https --proto-redir =https --max-time 15 --max-filesize 1048576 "+quotedArg(url),true,true,20000);
        require(dataUrl.has_value());
        string raw;for(auto& line:*dataUrl)raw+=utf(line);
        auto document=J::parse(raw);
        auto known=std::find_if(std::begin(suggestions),std::end(suggestions),[&](auto& src){return api(src)==utf(url);});
        if(known!=std::end(suggestions)){entries.push_back(releaseImage(*known,document));continue;}
        auto repo=repository(utf(url));
        if(!repo.empty()){
            auto more=communityImages(repo,document);
            for(auto& row:more)if(entries.size()<500)entries.push_back(row);
            continue;
        }
        auto& manifest=document.at("ModernDistributions");require(manifest.is_object());
        auto before=entries.size();
        for(auto& group:manifest)if(group.is_array())for(auto& row:group){
            if(entries.size()>=500||!row.contains("Amd64Url")||!row["Amd64Url"].is_object())continue;
            auto id=wide(row.at("Name"));auto link=wide(row["Amd64Url"].at("Url"));
            auto sha=wide(row["Amd64Url"].at("Sha256"));if(sha.starts_with(L"0x"))sha.erase(0,2);
            if(!bootName(id)||!https(link)||!checksum(sha))continue;
            entries.push_back({{"id",utf(id)},{"title",row.value("FriendlyName",utf(id)).substr(0,140)},
                {"source",entry.at("url")},{"url",utf(link)},{"sha",utf(sha)}});
        }
        require(before!=entries.size());
    }catch(...){errors.push_back(entry.value("url","?"));}
    return {{"ok",!entries.empty()},{"items",uniqueImages(entries)},{"errors",errors}};
}
bool newName(const wstring& n){
    if(!bootName(n)||!iswalnum(n.front())||n.ends_with(L".")||!stored(L"Runtime/"+n).empty())return false;
    auto all=query(false);
    return all&&std::none_of(all->begin(),all->end(),[&](auto& y){return !_wcsicmp(n.c_str(),y.c_str());});
}
bool offline(const wstring& name){
    auto list=query(true);
    return list&&std::find(list->begin(),list->end(),name)==list->end();
}
bool emptyFolder(const wstring& path){
    return localPath(path)&&(!fs::exists(path)||(fs::is_directory(path)&&fs::is_empty(path)));
}
J perform(const J& j){
    auto op=j.at("op").get<string>();
    auto m=wide(j.value("machine","")),path=wide(j.value("path","")),name=wide(j.value("name",""));
    auto ok=[](bool success){return J{{"ok",success}};};
    if(op=="list")return listOnline(j.at("feeds"));
    if(op=="update")return ok(run(L"--update --web-download"));
    if(op=="install"||op=="import"||op=="download"){
        require(newName(name)&&(path.empty()||emptyFolder(path)));
        auto suffix=L" --name "+name+L" --no-launch"+(path.empty()?wstring{}:L" --location "+quotedArg(path));
        if(op=="install"){
            auto id=wide(j.at("id"));require(bootName(id));
            return ok(run(L"--install "+id+L" --web-download"+suffix));
        }
        if(op=="import"){
            auto file=wide(j.at("file"));require(localPath(file)&&fs::is_regular_file(file));
            if(j.contains("expectedHash"))require(hashFile(file)==wide(j.at("expectedHash")));
            auto ext=fs::path(file).extension().wstring();
            if(ext==L".wsl")return ok(run(L"--install --from-file "+quotedArg(file)+suffix));
            require(!path.empty()&&(ext==L".tar"||ext==L".vhdx"||file.ends_with(L".tar.gz")));
            return ok(run(L"--import "+name+L" "+quotedArg(path)+L" "+quotedArg(file)+(ext==L".vhdx"?L" --vhd":L" --version 2")));
        }
        auto url=wide(j.at("url")),sha=wide(j.at("sha"));require(https(url)&&checksum(sha));
        wchar_t temp[MAX_PATH]{};auto len=GetTempPathW(MAX_PATH,temp);require(len&&len<MAX_PATH);
        GUID id{};require(SUCCEEDED(CoCreateGuid(&id)));wchar_t str[64]{};StringFromGUID2(id,str,64);
        auto dir=fs::path(temp)/str;require(fs::create_directory(dir));
        auto file=dir/L"image.wsl";
        struct Temp {fs::path f;~Temp(){std::error_code ec;fs::remove(f,ec);fs::remove(f.parent_path(),ec);}} cleanup{file};
        if(!execute(systemFile(L"curl.exe"),L"curl.exe -q -fsSL --proto =https --proto-redir =https --max-time 3600 -o "+quotedArg(file.wstring())+L" "+quotedArg(url)))return ok(false);
        Handle guard(CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr));
        require(guard.value!=INVALID_HANDLE_VALUE);
        if(_wcsicmp(hashFile(file).c_str(),sha.c_str()))return {{"ok",false},{"reason","SHA-256"}};
        return ok(run(L"--install --from-file "+quotedArg(file.wstring())+suffix));
    }
    require(bootName(m));
    if(op=="audit"||op=="clean"||op=="trim"||op=="packages"||op=="upgrade"){
        require(runningNow(m));
        auto probe=[&](const wstring& args){
            auto linesOut=capture(systemFile(L"wsl.exe"),prefix(m)+args,true,true,25000);
            require(linesOut.has_value());return linesJson(linesOut);
        };
        if(op=="trim")return ok(run(L"-d "+m+L" -u root --exec /usr/bin/env fstrim /"));
        if(op=="audit")return {{"ok",true},{"rows",probe(L"env sh -c \"for d in /var/cache/apt/archives /var/log/journal /var/cache/dnf /var/cache/pacman/pkg; do if test -d $d; then du -sh $d; fi; done\"")}};
        auto family=probe(L"env sh -c \"for p in apt-get dnf zypper; do if command -v $p >/dev/null; then echo $p; break; fi; done\"");
        if(family.empty())return {{"ok",false},{"reason","apt / dnf / zypper"}};
        bool apt=family[0]=="apt-get",dnf=family[0]=="dnf";
        if(op=="packages"){
            auto entries=probe(apt?L"apt list --upgradable":dnf?L"env sh -c \"dnf -q list --upgrades; n=$?; test $n = 0 || test $n = 100\"":L"zypper --no-refresh list-updates");
            return {{"ok",true},{"rows",entries},{"reason",family[0]}};
        }
        auto root=[&](const wstring& args){return runningNow(m)&&run(L"-d "+m+L" -u root --exec /usr/bin/"+args);};

        if(op=="clean")return ok(root(apt?L"apt-get clean":dnf?L"dnf clean packages":L"zypper clean --packages"));
        return ok(apt?root(L"apt-get update")&&root(L"env DEBIAN_FRONTEND=noninteractive apt-get -y --no-remove upgrade"):
            root(dnf?L"dnf -y upgrade":L"zypper --non-interactive update"));
    }
    require(offline(m)&&disk(m).at("identity")==j.at("identity"));
    if(op=="export"||op=="clone"||op=="delete"||op=="compact"||op=="move"){
        auto backup=wide(j.at("backup"));
        require(localPath(backup)&&backup.ends_with(L".tar")&&!fs::exists(backup)&&fs::is_directory(fs::path(backup).parent_path()));
        if(op=="move"||op=="clone")require(emptyFolder(path));
        if(op=="clone")require(newName(name));
        if(op=="delete")require(wide(j.at("match"))==m);
        auto base=wide(disk(m).at("location"));
        auto under=[](wstring f,wstring dir){if(!dir.ends_with(L"\\"))dir+=L"\\";return !_wcsnicmp(f.c_str(),dir.c_str(),dir.size());};
        require(!under(backup,base)&&(path.empty()||(!under(path,base)&&!under(backup,path))));
        require(run(L"--export "+m+L" "+quotedArg(backup))&&fs::file_size(backup)>1024);
        auto sha=hashFile(backup);require(checksum(sha));
        J result={{"backup",utf(backup)},{"sha",utf(sha)},{"ok",false}};
        if(!offline(m)||disk(m).at("identity")!=j.at("identity"))return result;
        if(op=="export")result["ok"]=true;
        if(op=="clone"&&newName(name)&&emptyFolder(path))result["ok"]=run(L"--import "+name+L" "+quotedArg(path)+L" "+quotedArg(backup)+L" --version 2");
        if(op=="move"&&emptyFolder(path))result["ok"]=run(L"--manage "+m+L" --move "+quotedArg(path));
        if(op=="compact")result["ok"]=run(L"--manage "+m+L" --compact");
        if(op=="delete"){
            Handle guard(CreateFileW(backup.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr));
            if(guard.value!=INVALID_HANDLE_VALUE&&hashFile(backup)==sha&&offline(m)&&
               disk(m).at("identity")==j.at("identity"))result["ok"]=run(L"--unregister "+m);
        }
        return result;
    }
    return ok(false);
}
J state(){
    return {{"feeds",feeds},{"suggestions",suggested()},{"cache",items.empty()?cached():J::array()},{"items",items},{"active",utf(active)},{"target",utf(target)},{"result",lastResult}};
}
void finish(){
    if(!done(task))return;
    try{lastResult=task.get();}catch(...){lastResult={{"ok",false}};}
    lastResult["op"]=utf(active);lastResult["machine"]=utf(target);
    if(target.size()&&lastResult.value("ok",false)&&runtimes.contains(target)&&
        (active==L"upgrade"||active==L"clean"))runtimes.at(target).due=0;
    if(active==L"list"){
        items=lastResult.value("items",J::array());lastResult.erase("items");
        if(!items.empty()){
            J summaryList=J::array();
            for(auto& x:items)summaryList.push_back({{"id",x.at("id")},{"title",x.at("title")},{"source",x.at("source")}});
            auto text=dump(summaryList);if(text.size()<360000)storeText(cacheKey,text);
        }
    }
    if(lastResult.contains("backup")){
        auto saved=load(L"Exports.v1",J::array());
        if(saved.is_array()){
            saved.push_back({{"machine",utf(target)},{"path",lastResult["backup"]},{"sha",lastResult["sha"]}});
            if(saved.size()>32)saved.erase(saved.begin());
            storeText(L"Exports.v1",dump(saved));
        }
    }
    if(lastResult.value("ok",false)&&active==L"delete"){
        runtimes.erase(target);storeText(L"Hold/"+target,L"");
    }
    auto msg=active+(lastResult.value("ok",false)?L" · OK":tr(L" · Failed",L" · Ошибка"));
    active.clear();record(target.empty()?L"WSL":target,msg);
    send({{"center",state()},{"exports",load(L"Exports.v1",J::array())}});
}
void dispatch(J j){
    if(task.valid()||job.valid()||operation.valid()||busyRuntime()||unitBusy())return notice(tr(L"Busy. Retry shortly.",L"Идёт операция. Повторите позже."));
    auto op=j.at("op").get<string>();auto m=wide(j.value("machine",""));
    if(op=="feeds"){
        auto list=j.at("feeds");require(list.is_array()&&list.size()<=8);
        std::set<string> unique;
        for(auto& row:list)require(row.size()==2&&https(wide(row.at("url")))&&row.at("on").is_boolean()&&unique.insert(row.at("url").get<string>()).second);
        storeText(feedsKey,dump(list));require(load(feedsKey,J::array())==list);feeds=list;items=J::array();storeText(cacheKey,L"[]");
        active=L"list";target.clear();
        task=std::async(std::launch::async,listOnline,feeds);
        send({{"center",state()}});return;
    }
    if(op=="external"&&available(m)){
        storeText(L"ExternalStop/"+m,j.at("pause")==true?L"pause":L"");return;
    }
    if(op=="list")j["feeds"]=feeds;
    else if(op=="update")require(m.empty());
    else if(op=="install"||op=="download"||op=="import"){
        require(m.empty()&&bootName(wide(j.at("name"))));
        if(op=="download"&&j.contains("catalogSource")){
            require(std::any_of(items.begin(),items.end(),[&](auto& r){
                return r.contains("sha")&&r.at("source")==j.at("catalogSource")&&r.at("url")==j.at("url")&&r.at("sha")==j.at("sha");
            }));
        }
        if(op=="import")for(auto& a:load(L"Exports.v1",J::array()))
            if(sameWindowsPath(wide(a.at("path")),wide(j.at("file"))))j["expectedHash"]=a.at("sha");
        if(op=="install")require(std::any_of(items.begin(),items.end(),[&](auto& r){return r.at("source")=="WSL"&&r.at("id")==j.at("id");}));
    }else{
        require(controllable(m)&&bootName(m));
        if(op=="delete"||op=="export"||op=="move"||op=="compact"||op=="clone"){
            if(isUp(m)||!offline(m)||linuxScan.valid()||runtimes.at(m).armed||stored(L"Hold/"+m).starts_with(L"until:"))
                return notice(tr(L"Stop in Pulse without timed resume. Wait for data collection to finish.",L"Остановите ОС через Pulse без таймера и дождитесь завершения сбора данных."));
            auto info=disk(m);require(info.contains("identity")&&info["identity"]==j.at("identity"));
            if(op=="delete"){
                auto& p=runtimes.at(m).config;
                if(p.keep||p.login||hasBoot(m)||!p.services.empty()||m==stored(L"ManagedDistribution")||
                    std::any_of(rules.begin(),rules.end(),[&](auto& r){return r.value("machine","")==utf(m);})||
                    stored(L"Sequence.v1").find(m)!=wstring::npos)
                    return notice(tr(L"Remove startup dependencies first",L"Сначала снимите привязки автозапуска и правил"));
                require(wide(j.at("match"))==m);
            }
        }else require((op=="audit"||op=="clean"||op=="upgrade"||op=="packages"||op=="trim")&&isUp(m)&&!runtimes.at(m).paused());
    }
    if(op!="list"&&op!="audit"&&op!="packages"){
        auto prompt=tr(L"Confirm operation",L"Подтвердите операцию")+wstring(L" · ")+wide(op)+L"\n"+m;
        for(auto field:{"id","name","url","file","sha","path","backup"})if(j.contains(field)&&j.at(field)!="")prompt+=L"\n"+wide(j.at(field));
        if(op=="compact"||op=="move"||op=="delete")prompt+=tr(L"\nExport and verify TAR before continuing. Keep the computer on.",L"\nСначала будет проверена копия TAR. Не выключайте ПК.");
        if(op=="delete")prompt+=tr(L"\nPermanent deletion of all distribution data.",L"\nВсе данные дистрибутива будут удалены безвозвратно.");
        if(op=="trim")prompt+=tr(L"\nRun fstrim / as Linux root to mark unused blocks. Files are unchanged. VHDX size may stay the same.",L"\nВыполнить fstrim / от root Linux и отметить свободные блоки. Файлы сохранятся. Размер VHDX может остаться прежним.");
        if(op=="upgrade"||op=="clean")prompt+=tr(L"\nRuns as Linux root. Services may restart.",L"\nВыполняется от root Linux. Возможен перезапуск служб.");
        if(op=="download"||op=="import")prompt+=tr(L"\nOnly install images from trusted publishers.",L"\nУстанавливайте образы только из доверенных источников.");
        if(!approve(prompt))return;
    }
    target=m;active=wide(op);
    task=std::async(std::launch::async,perform,j);
    send({{"center",state()}});
}
}
