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
// A cancellation belongs to one download. Once sealed, WSL owns the install
// and no stop request may interrupt registration or disk operations.
struct Progress {
    std::mutex guard;
    string stage;
    int percent=-1;
    ULONGLONG serial{},started{},received{},total{},lastByte{},lastSample{},sampleBytes{},rate{};
    bool open=false,requested=false;
    void begin(){
        std::lock_guard lock(guard);
        ++serial;started=lastByte=lastSample=GetTickCount64();
        stage="prepare";percent=-1;received=total=sampleBytes=rate=0;
        open=true;requested=false;
    }
    void set(string next,int value=-1){
        std::lock_guard lock(guard);
        if(next.empty()){started=0;open=requested=false;}
        if(next!=stage)lastByte=GetTickCount64();
        stage=std::move(next);percent=value;
    }
    bool cancel(ULONGLONG id){
        std::lock_guard lock(guard);
        if(!open||id!=serial||requested)return false;
        requested=true;return true;
    }
    bool stopped(){std::lock_guard lock(guard);return requested;}
    bool seal(){
        std::lock_guard lock(guard);
        open=false;return !requested;
    }
    void sample(ULONGLONG size,ULONGLONG length,ULONGLONG now=GetTickCount64()){
        std::lock_guard lock(guard);
        if(size>received){received=size;lastByte=now;}
        if(length&&length>=received)total=length;
        if(received>total)total=0;
        if(now-lastSample>=1000){
            rate=(received-sampleBytes)*1000/(now-lastSample);
            sampleBytes=received;lastSample=now;
        }
        percent=total?int(100.*double(received)/double(total)):-1;
    }
    J snapshot(){
        std::lock_guard lock(guard);
        J result={{"stage",stage},{"percent",percent}};
        if(started){
            auto now=GetTickCount64();
            result["transfer"]=serial;result["cancelable"]=open&&!requested;result["cancelling"]=requested;
            result["elapsed"]=(now-started)/1000;result["idle"]=(now-lastByte)/1000;
            result["bytes"]=received;result["total"]=total;result["rate"]=rate;
        }
        return result;
    }
};
Progress progress;
J sentProgress;
int catalogIndex=-1;
struct OutputMeter {
    string tail,phase="setup";
    void accept(const char* data,size_t n){
        tail.append(data,n);
        if(tail.size()>8192)tail.erase(0,(tail.size()-8192)&~size_t(1));
        // WSL emits UTF-16LE on redirected handles on some systems, UTF-8 on others.
        const bool unicode=tail.find('\0')!=string::npos;
        wstring line;
        if(unicode){
            for(size_t i=0;i+1<tail.size();i+=2)
                line+=wchar_t(static_cast<unsigned char>(tail[i])|(static_cast<unsigned char>(tail[i+1])<<8));
        }else line=wide(tail);
        auto download=std::max(line.rfind(L"Downloading")+1,line.rfind(L"Загрузка")+1);
        auto install=std::max(line.rfind(L"Installing")+1,line.rfind(L"Установка")+1);
        string now=install>download?"install":download?"download":phase;
        if(now!=phase){phase=now;progress.set(phase);}
        auto end=line.rfind(L'%');
        if(end==wstring::npos||end<std::max(install,download))return;
        while(end&&line[end-1]==L' ')--end;
        auto at=end;
        while(at&&((line[at-1]>=L'0'&&line[at-1]<=L'9')||line[at-1]==L'.'||line[at-1]==L','))--at;
        if(at==end||end-at>7||!iswdigit(line[at]))return;
        auto part=line.substr(at,end-at);
        auto dot=part.find_first_of(L".,");
        if(dot!=wstring::npos&&(dot+1==part.size()||part.find_first_of(L".,",dot+1)!=wstring::npos))return;
        int value=_wtoi(part.c_str());
        if(value>=0&&value<=100)progress.set(phase,value);
    }
};
// Never time out or terminate an installation/disk operation. Drain on its worker.
bool execute(const wstring& exe,wstring args,bool metered=false,DWORD* exitCode=nullptr){
    SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
    Handle nul(CreateFileW(L"NUL",GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,0,nullptr));
    if(nul.value==INVALID_HANDLE_VALUE)return false;
    STARTUPINFOW si{};si.cb=sizeof(si);si.dwFlags=STARTF_USESTDHANDLES;
    si.hStdOutput=si.hStdError=si.hStdInput=nul.value;
    Handle reader,writer;
    if(metered&&CreatePipe(&reader.value,&writer.value,&sa,65536)&&
       SetHandleInformation(reader.value,HANDLE_FLAG_INHERIT,0))
        si.hStdOutput=si.hStdError=writer.value;
    else metered=false;
    PROCESS_INFORMATION pi{};
    if(!CreateProcessW(exe.c_str(),args.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi))return false;
    Handle process(pi.hProcess),thread(pi.hThread);
    writer.reset();
    if(metered){
        OutputMeter meter;
        for(;;){
            DWORD avail{},count{};char bytes[4096];
            if(!PeekNamedPipe(reader.value,nullptr,0,nullptr,&avail,nullptr))break;
            if(!avail){
                if(WaitForSingleObject(process.value,35)==WAIT_TIMEOUT)continue;
                if(!PeekNamedPipe(reader.value,nullptr,0,nullptr,&avail,nullptr)||!avail)break;
            }
            if(!ReadFile(reader.value,bytes,std::min(avail,DWORD(sizeof(bytes))),&count,nullptr)||!count)break;
            meter.accept(bytes,count);
        }
    }
    DWORD code{};
    if(WaitForSingleObject(process.value,INFINITE)!=WAIT_OBJECT_0||!GetExitCodeProcess(process.value,&code))return false;
    if(exitCode)*exitCode=code;
    return !code;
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
bool installOp(const string& op){return op=="install"||op=="download"||op=="import"||op=="clone";}
bool legalName(const wstring& name){
    return bootName(name)&&iswalnum(name.front())&&!name.ends_with(L".");
}
bool taken(const wstring& name,const std::vector<wstring>& names){
    return std::any_of(names.begin(),names.end(),[&](const auto& y){return !_wcsicmp(name.c_str(),y.c_str());})
        ||!stored(L"Runtime/"+name).empty();
}
wstring freeName(wstring base,const std::vector<wstring>& names){
    if(!legalName(base))base=L"Linux";
    if(!taken(base,names))return base;
    for(int i=2;i<=999;++i){
        auto suffix=L"-"+to_wstring(i),id=base.substr(0,80-suffix.size())+suffix;
        if(!taken(id,names))return id;
    }
    return {};
}
// Read-only preflight. Never create a directory, mount a disk or start a guest.
bool safeFolderName(const wstring& path){
    if(!localPath(path)||path.find(L"\\\\")!=wstring::npos)return false;
    const auto relative=fs::path(path).relative_path();
    for(const auto& part:relative){
        auto name=part.wstring();
        if(name.empty()||name.ends_with(L" ")||name.ends_with(L".")||
           std::any_of(name.begin(),name.end(),[](wchar_t c){return c<32;}))return false;
        auto id=name.substr(0,name.find(L'.'));
        for(auto& c:id)c=wchar_t(towupper(c));
        if(id==L"CON"||id==L"PRN"||id==L"NUL"||id==L"AUX"||
           (id.size()==4&&(id.starts_with(L"COM")||id.starts_with(L"LPT"))&&iswdigit(id.back())))return false;
    }
    return true;
}
bool inside(const wstring& path,wstring base){
    while(!base.empty()&&base.back()==L'\\')base.pop_back();
    return !base.empty()&&path.size()>=base.size()&&!_wcsnicmp(path.c_str(),base.c_str(),base.size())&&
        (path.size()==base.size()||path[base.size()]==L'\\');
}
string checkFolder(const wstring& path,const std::vector<wstring>& roots,J& result){
    if(!safeFolderName(path))return "path";
    for(auto& base:roots)if(inside(path,base))return "owned";
    std::error_code ec;
    fs::path dir(path);
    if(fs::exists(dir,ec)){
        if(!fs::is_directory(dir,ec))return "file";
        if(!fs::is_empty(dir,ec))return ec?"access":"nonempty";
        result["existing"]=true;
    }else{
        if(ec)return "access";
        dir=dir.parent_path();
        if(!fs::is_directory(dir,ec))return "parent";
    }
    ULARGE_INTEGER availableBytes{};
    if(!GetDiskFreeSpaceExW(dir.c_str(),&availableBytes,nullptr,nullptr))return "access";
    result["freeMB"]=availableBytes.QuadPart/1048576;
    if(!availableBytes.QuadPart)return "full";
    return "";
}
J inspectTarget(const J& j,const std::vector<wstring>& names,const std::vector<wstring>& roots){
    J result={{"issue",""}};
    auto op=j.at("op").get<string>();
    auto name=wide(j.value("name","")),path=wide(j.value("path",""));
    auto fail=[&](const char* reason){result["issue"]=reason;return result;};
    if(!installOp(op)||!legalName(name))return fail("name");
    if(taken(name,names)){
        result["suggest"]=utf(freeName(wide(j.value("base",j.value("name",""))),names));
        return fail("taken");
    }
    if(op=="import"){
        auto file=wide(j.value("file",""));
        if(!localPath(file)||!fs::is_regular_file(file))return fail("source");
        if(!file.ends_with(L".wsl")){
            if(!file.ends_with(L".tar")&&!file.ends_with(L".tar.gz")&&!file.ends_with(L".vhdx"))return fail("format");
            if(path.empty())return fail("required");
        }
    }
    if(op=="clone"){
        auto backup=wide(j.value("backup",""));
        if(!localPath(backup)||!backup.ends_with(L".tar")||fs::exists(backup)||!fs::is_directory(fs::path(backup).parent_path())||
           (!path.empty()&&inside(backup,path)))return fail("archive");
        if(path.empty())return fail("required");
    }
    if(!path.empty()){
        auto issue=checkFolder(path,roots,result);
        if(issue=="nonempty"){
            auto child=(fs::path(path)/name).wstring();J check;
            if(checkFolder(child,roots,check).empty())result["child"]=utf(child);
        }
        result["issue"]=issue;
    }
    return result;
}
J checkTarget(const J& j){
    try{
        auto names=query(false);
        if(!names)return {{"issue","inventory"}};
        std::vector<wstring> roots;
        if(!j.value("path","").empty())for(auto& x:*names){
            auto base=disk(x).value("location","");
            if(!base.empty())roots.push_back(wide(base));
        }
        return inspectTarget(j,*names,roots);
    }catch(...){return {{"issue","access"}};}
}
std::future<J> targetProbe;
J nextProbe;
void pollProbe(){
    if(targetProbe.valid()&&done(targetProbe)){
        auto result=targetProbe.get();
        if(nextProbe.is_null())send({{"targetCheck",result}});
    }
    if(!targetProbe.valid()&&!nextProbe.is_null()){
        auto input=std::exchange(nextProbe,J(nullptr));
        targetProbe=std::async(std::launch::async,[input]{
            auto result=checkTarget(input);result["ticket"]=input.at("ticket");return result;
        });
    }
}
void probe(const J& j){
    require(j.at("ticket").is_number_integer()&&installOp(j.at("op").get<string>())&&j.dump().size()<16384);
    nextProbe=j;pollProbe();
}
bool offline(const wstring& name){
    auto list=query(true);
    return list&&std::find(list->begin(),list->end(),name)==list->end();
}
bool emptyFolder(const wstring& path){
    return localPath(path)&&(!fs::exists(path)||(fs::is_directory(path)&&fs::is_empty(path)));
}
// An explicit opt-in is required. A missing or invalid export path never authorizes data loss.
bool deleteWithoutBackup(const J& j){
    return j.value("op","")=="delete"&&j.value("withoutBackup",false)&&j.contains("backup")&&j.at("backup")==""&&
        j.contains("match")&&j.at("match")==j.at("machine")&&bootName(wide(j.at("machine")));
}
#include "image_transfer.hpp"
J perform(const J& j){
    auto op=j.at("op").get<string>();
    auto m=wide(j.value("machine","")),path=wide(j.value("path","")),name=wide(j.value("name",""));
    auto ok=[](bool success){return J{{"ok",success}};};
    if(op=="list")return listOnline(j.at("feeds"));
    if(op=="update")return ok(run(L"--update --web-download"));
    if(op=="install"||op=="import"||op=="download"){
        auto check=[&]()->J{
            auto result=checkTarget(j);
            if(result["issue"]=="")return nullptr;
            return {{"ok",false},{"issue",result["issue"]}};
        };
        if(auto error=check();!error.is_null())return error;
        auto registered=[&](bool started)->J{
            if(!started)return {{"ok",false},{"issue","wsl"}};
            progress.set("registration");
            auto found=query(false);
            if(!found)return {{"ok",false},{"issue","unverified"}};
            if(std::none_of(found->begin(),found->end(),[&](const auto& y){return !_wcsicmp(name.c_str(),y.c_str());}))
                return {{"ok",false},{"issue","unverified"}};
            return ok(true);
        };
        auto suffix=L" --name "+name+L" --no-launch"+(path.empty()?wstring{}:L" --location "+quotedArg(path));
        if(op=="import"){
            auto file=wide(j.at("file"));require(localPath(file)&&fs::is_regular_file(file));
            if(j.contains("expectedHash")){progress.set("verify");require(hashFile(file)==wide(j.at("expectedHash")));}
            if(j.contains("expectedHash"))if(auto error=check();!error.is_null())return error;
            progress.set("import");
            auto ext=fs::path(file).extension().wstring();
            if(ext==L".wsl")return registered(run(L"--install --from-file "+quotedArg(file)+suffix));
            require(!path.empty()&&(ext==L".tar"||ext==L".vhdx"||file.ends_with(L".tar.gz")));
            return registered(run(L"--import "+name+L" "+quotedArg(path)+L" "+quotedArg(file)+(ext==L".vhdx"?L" --vhd":L" --version 2")));
        }
        Scratch scratch;
        auto failure=[](const string& issue)->J{return {{"ok",false},{"issue",issue}};};
        wstring url,sha;
        if(op=="install"){
            auto id=wide(j.at("id"));require(bootName(id));
            progress.set("source");
            auto manifest=scratch.dir/L"catalog.json";
            auto error=receive(manifest,L"https://raw.githubusercontent.com/microsoft/WSL/master/distributions/DistributionInfo.json",false);
            if(!error.empty())return failure(error=="network"?"catalog":error);
            J image;
            try{
                std::ifstream in(manifest,std::ios::binary);
                image=microsoftImage(J::parse(in),utf(id));
            }catch(...){return failure("catalog");}
            if(image.contains("missing"))return failure("catalog");
            if(image.contains("legacy")){
                if(auto problem=check();!problem.is_null())return problem;
                if(!progress.seal())return failure("cancelled");
                progress.set("legacy");
                DWORD exitCode{};
                auto installed=execute(systemFile(L"wsl.exe"),L"wsl.exe --install "+id+L" --web-download"+suffix,true,&exitCode);
                auto result=registered(installed);
                if(exitCode)result["exitCode"]=exitCode;
                return result;
            }
            url=wide(image.at("url"));sha=wide(image.at("sha"));
        }else{
            url=wide(j.at("url"));sha=wide(j.at("sha"));require(https(url)&&checksum(sha));
        }
        auto file=scratch.dir/L"image.wsl";
        progress.set("download");
        auto error=receive(file,url,true);
        if(!error.empty())return failure(error);
        Handle guard(CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr));
        require(guard.value!=INVALID_HANDLE_VALUE);
        progress.set("verify");
        if(progress.stopped())return failure("cancelled");
        if(_wcsicmp(hashFile(file).c_str(),sha.c_str()))return failure("digest");
        if(auto problem=check();!problem.is_null())return problem;
        if(!progress.seal())return failure("cancelled");
        progress.set("install");
        return registered(run(L"--install --from-file "+quotedArg(file.wstring())+suffix));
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
        if(deleteWithoutBackup(j)){
            progress.set("delete");
            return ok(offline(m)&&disk(m).at("identity")==j.at("identity")&&run(L"--unregister "+m));
        }
        if(op=="clone"){
            auto result=checkTarget(j);
            if(result["issue"]!="")return {{"ok",false},{"issue",result["issue"]}};
        }
        auto backup=wide(j.at("backup"));
        require(localPath(backup)&&backup.ends_with(L".tar")&&!fs::exists(backup)&&fs::is_directory(fs::path(backup).parent_path()));
        if(op=="move"||op=="clone")require(emptyFolder(path));
        if(op=="delete")require(wide(j.at("match"))==m);
        auto base=wide(disk(m).at("location"));
        auto under=[](wstring f,wstring dir){if(!dir.ends_with(L"\\"))dir+=L"\\";return !_wcsnicmp(f.c_str(),dir.c_str(),dir.size());};
        require(!under(backup,base)&&(path.empty()||(!under(path,base)&&!under(backup,path))));
        progress.set("export");
        require(run(L"--export "+m+L" "+quotedArg(backup))&&fs::file_size(backup)>1024);
        progress.set("verify");
        auto sha=hashFile(backup);require(checksum(sha));
        J result={{"backup",utf(backup)},{"sha",utf(sha)},{"ok",false}};
        if(!offline(m)||disk(m).at("identity")!=j.at("identity"))return result;
        progress.set(op);
        if(op=="export")result["ok"]=true;
        if(op=="clone"){
            auto again=j;again["op"]="install";
            auto check=checkTarget(again);
            if(check["issue"]!="")result["issue"]=check["issue"];
            else result["ok"]=run(L"--import "+name+L" "+quotedArg(path)+L" "+quotedArg(backup)+L" --version 2");
        }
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
    return {{"feeds",feeds},{"suggestions",suggested()},{"cache",items.empty()?cached():J::array()},{"items",items},{"active",utf(active)},{"target",utf(target)},{"index",catalogIndex},{"progress",progress.snapshot()},{"result",lastResult}};
}
void finish(){
    pollProbe();
    if(!task.valid())return;
    if(!done(task)){
        auto value=progress.snapshot();
        if(sentProgress!=value){sentProgress=value;send({{"centerProgress",value}});}
        return;
    }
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
        runtimes.erase(target);clearGuest(target);storeText(L"BootPaused/"+target,L"");
    }
    if(progress.stopped()&&lastResult.value("issue","")!="cancelFailed")lastResult={{"ok",false},{"op",utf(active)},{"machine",utf(target)},{"issue","cancelled"}};
    auto msg=active+(lastResult.value("issue","")=="cancelled"?tr(L" · Cancelled",L" · Отменено"):lastResult.value("ok",false)?L" · OK":tr(L" · Failed",L" · Ошибка"));
    lastResult["index"]=catalogIndex;
    catalogIndex=-1;progress.set("");sentProgress=nullptr;active.clear();record(target.empty()?L"WSL":target,msg);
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
        active=L"list";target.clear();progress.set("list");
        task=std::async(std::launch::async,listOnline,feeds);
        send({{"center",state()}});return;
    }
    if(op=="external"&&available(m)){
        storeText(L"ExternalStop/"+m,j.at("pause")==true?L"pause":L"");return;
    }
    if(op=="list")j["feeds"]=feeds;
    else if(op=="update")require(m.empty());
    else if(op=="install"||op=="download"||op=="import"){
        require(m.empty()&&legalName(wide(j.at("name"))));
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
                require(j.at("backup").is_string()&&(j.at("backup")==""?deleteWithoutBackup(j):!j.value("withoutBackup",false)));
            }
        }else require((op=="audit"||op=="clean"||op=="upgrade"||op=="packages"||op=="trim")&&isUp(m)&&!runtimes.at(m).paused());
    }
    if(op!="list"&&op!="audit"&&op!="packages"){
        auto prompt=tr(L"Confirm operation",L"Подтвердите операцию")+wstring(L" · ")+wide(op)+L"\n"+m;
        if(installOp(op)){
            require(legalName(wide(j.at("name"))));
            prompt=tr(L"Create a separate WSL distribution?",L"Создать отдельный дистрибутив WSL?");
            if(op=="install")prompt+=wstring(L"\nMicrosoft WSL · ")+wide(j.at("id"));
            if(op=="clone")prompt+=wstring(tr(L"\nSource: ",L"\nИсточник: "))+m;
            for(auto field:{"url","file","sha","backup"})if(j.contains(field))prompt+=L"\n"+wide(j.at(field));
            prompt+=wstring(tr(L"\nNew name: ",L"\nНовое имя: "))+wide(j.at("name"));
            prompt+=wstring(tr(L"\nLocation: ",L"\nПапка: "))+(j.value("path","").empty()?wstring(tr(L"WSL default",L"По умолчанию WSL")):wide(j.at("path")));
            prompt+=tr(L"\nExisting installations will be kept. No automatic launch.",L"\nСуществующие установки сохранятся. Первый запуск вручную.");
        }else for(auto field:{"path","backup"})if(j.contains(field)&&j.at(field)!="")prompt+=L"\n"+wide(j.at(field));
        if(deleteWithoutBackup(j))prompt+=tr(L"\nNO BACKUP. Pulse will permanently remove this distribution without exporting it.",L"\nБЕЗ РЕЗЕРВНОЙ КОПИИ. Pulse удалит дистрибутив без экспорта TAR.");
        else if(op=="compact"||op=="move"||op=="delete")prompt+=tr(L"\nExport and verify TAR before continuing. Keep the computer on.",L"\nСначала будет проверена копия TAR. Не выключайте ПК.");
        if(op=="delete")prompt+=tr(L"\nPermanent deletion of all distribution data.",L"\nВсе данные дистрибутива будут удалены безвозвратно.");
        if(op=="trim")prompt+=tr(L"\nRun fstrim / as Linux root to mark unused blocks. Files are unchanged. VHDX size may stay the same.",L"\nВыполнить fstrim / от root Linux и отметить свободные блоки. Файлы сохранятся. Размер VHDX может остаться прежним.");
        if(op=="upgrade"||op=="clean")prompt+=tr(L"\nRuns as Linux root. Services may restart.",L"\nВыполняется от root Linux. Возможен перезапуск служб.");
        if(op=="download"||op=="import")prompt+=tr(L"\nOnly install images from trusted publishers.",L"\nУстанавливайте образы только из доверенных источников.");
        if(!approve(prompt))return;
    }
    target=m.empty()?wide(j.value("name","")):m;active=wide(op);
    catalogIndex=-1;
    if(op=="import"){
        auto savedExports=load(L"Exports.v1",J::array());
        for(size_t i=0;i<savedExports.size();++i)if(savedExports[i].value("path","")==j.value("file","")){
            catalogIndex=int(i);break;
        }
    }
    if(op=="install"||(op=="download"&&j.contains("catalogSource"))){
        for(size_t i=0;i<items.size();++i){
            auto& row=items.at(i);
            if(op=="install"?(row["source"]=="WSL"&&row["id"]==j["id"]):
               (row["source"]==j["catalogSource"]&&row.value("url","")==j.value("url",""))){
                catalogIndex=int(i);break;
            }
        }
    }
    if(op=="install"||op=="download")progress.begin();
    else progress.set(op=="import"?"prepare":op);
    task=std::async(std::launch::async,perform,j);
    send({{"center",state()}});
}
}
