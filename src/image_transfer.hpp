// Only private temporary files and our own downloader handle are cancellable.
// Neither wsl.exe nor another download is ever selected by PID or process name.
struct Scratch {
    fs::path dir;
    Scratch(){
        wchar_t temp[MAX_PATH]{};auto len=GetTempPathW(MAX_PATH,temp);require(len&&len<MAX_PATH);
        GUID id{};require(SUCCEEDED(CoCreateGuid(&id)));wchar_t key[64]{};StringFromGUID2(id,key,64);
        dir=fs::path(temp)/key;require(fs::create_directory(dir));
    }
    Scratch(const Scratch&)=delete;
    ~Scratch(){
        std::error_code ec;
        for(auto leaf:{L"headers",L"catalog.json",L"image.wsl"})fs::remove(dir/leaf,ec);
        fs::remove(dir,ec);
    }
};
ULONGLONG contentLength(std::istream& input){
    // A redirect's length is not the size of the image.
    string line;ULONGLONG bytes=0;bool success=false;
    for(int count=0;count<512&&std::getline(input,line);++count){
        if(line.starts_with("HTTP/")){
            bytes=0;success=line.find(" 200")!=string::npos;
        }else if(success&&!_strnicmp(line.c_str(),"content-length:",15)){
            std::istringstream(line.substr(15))>>bytes;
        }
    }
    return bytes;
}
string receive(const fs::path& file,const wstring& url,bool image,const wstring& fixture={}){
    require(https(url));
    if(progress.stopped())return "cancelled";
    auto header=file.parent_path()/L"headers";
    SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
    Handle output(CreateFileW(file.c_str(),GENERIC_WRITE|FILE_READ_ATTRIBUTES,FILE_SHARE_READ,&sa,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
    Handle nul(CreateFileW(L"NUL",GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,0,nullptr));
    if(output.value==INVALID_HANDLE_VALUE||nul.value==INVALID_HANDLE_VALUE)return "access";
    auto exe=systemFile(L"curl.exe");
    wstring args=L"curl.exe -q -g -fsSL --proto =https --proto-redir =https --connect-timeout 20 --speed-limit 1 --speed-time 90 ";
    if(!image)args+=L"--max-time 25 --max-filesize 1048576 ";
    args+=L"-D "+quotedArg(header.wstring())+L" -o - "+quotedArg(url);
#ifdef PULSE_TEST
    if(!fixture.empty()){exe=fixture;args=quotedArg(exe)+L" --download-fixture";}
#else
    require(fixture.empty());
#endif
    STARTUPINFOW si{};si.cb=sizeof(si);si.dwFlags=STARTF_USESTDHANDLES;
    si.hStdOutput=output.value;si.hStdInput=si.hStdError=nul.value;
    PROCESS_INFORMATION pi{};
    if(!CreateProcessW(exe.c_str(),args.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi))return "network";
    Handle process(pi.hProcess),thread(pi.hThread);
    SetHandleInformation(output.value,HANDLE_FLAG_INHERIT,0);
    ULONGLONG length=0,nextHeader=0;
    for(;;){
        auto wait=WaitForSingleObject(process.value,125);
        if(progress.stopped()&&wait==WAIT_TIMEOUT){
            if(!TerminateProcess(process.value,ERROR_CANCELLED)&&WaitForSingleObject(process.value,0)!=WAIT_OBJECT_0)return "cancelFailed";
            WaitForSingleObject(process.value,INFINITE);
            return "cancelled";
        }
        if(image){
            LARGE_INTEGER bytes{};auto now=GetTickCount64();
            if(!length&&now>=nextHeader){
                std::ifstream in(header);length=contentLength(in);nextHeader=now+1000;
            }
            if(GetFileSizeEx(output.value,&bytes))progress.sample(bytes.QuadPart,length,now);
        }
        if(wait==WAIT_TIMEOUT)continue;
        DWORD code{};
        if(wait!=WAIT_OBJECT_0||!GetExitCodeProcess(process.value,&code))return "network";
        if(progress.stopped())return "cancelled";
        if(code==28)return "timeout";
        if(code==23)return "write";
        return code?"network":"";
    }
}
J microsoftImage(const J& document,const string& name){
    for(auto& group:document.at("ModernDistributions"))if(group.is_array())for(auto& row:group){
        if(row.value("Name","")!=name)continue;
        const auto& image=row.at("Amd64Url");
        auto url=wide(image.at("Url")),sha=wide(image.at("Sha256"));
        if(sha.starts_with(L"0x"))sha.erase(0,2);
        require(https(url)&&checksum(sha));
        return {{"url",utf(url)},{"sha",utf(sha)}};
    }
    // Older Store packages must remain under WSL's installer.
    for(auto& row:document.at("Distributions"))if(row.value("Name","")==name)return {{"legacy",true}};
    return {{"missing",true}};
}
