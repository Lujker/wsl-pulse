namespace batch {
// Path and command line are queried on demand. Never persist command arguments.
std::future<wstring> detail;
void inspect(const J& j,bool folder){
    auto id=j.at("id").get<string>(),token=j.value("token","");
    auto pid=j.at("pid").get<DWORD>();
    auto machine=wide(j.value("machine",""));
    if(detail.valid())return;
    if(!machine.empty()){
        if(folder||!available(machine)||pid<2||pid>4194304||!tickToken(token))return;
        detail=std::async(std::launch::async,[machine,pid,token]()->wstring{
            if(!runningNow(machine))return {};
            auto cmd=prefix(machine)+L"sh -c \"read -r x < /proc/$1/stat || exit 1; x=${x##*) }; "
                L"p=$1; t=$2; set -- $x; test x${20} = x$t && /usr/bin/ps -p $p -o args=\" pulse "+to_wstring(pid)+L" "+wide(token);
            auto out=capture(systemFile(L"wsl.exe"),cmd,true,true);
            return out&&!out->empty()?out->front().substr(0,2048):L"";
        });
        return;
    }
    Handle h(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid));
    FILETIME birth{},finish{},kernel{},user{};
    if(!h.value||!GetProcessTimes(h.value,&birth,&finish,&kernel,&user)||!ownProcess(h.value)||
        id!=std::format("p{}-{}",pid,value(birth)))return notice(tr(L"Process unavailable",L"Процесс недоступен"));
    if(folder){
        auto path=pathOf(h.value);
        if(path.size()<4||path[1]!=L':'||GetDriveTypeW(path.substr(0,3).c_str())!=DRIVE_FIXED)return;
        auto args=L"/select,"+center::quotedArg(path);
        wchar_t dir[MAX_PATH]{};
        auto n=GetWindowsDirectoryW(dir,MAX_PATH);
        if(n&&n<MAX_PATH)ShellExecuteW(window,L"open",(wstring(dir)+L"\\explorer.exe").c_str(),args.c_str(),nullptr,SW_NORMAL);
        return;
    }
    detail=std::async(std::launch::async,[pid,id]()->wstring{
        Apartment apt;
        ComPtr<IWbemLocator> locator;
        CoCreateInstance(CLSID_WbemLocator,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&locator));
        equipment::Provider cim(locator.Get(),L"ROOT\\CIMV2");wstring result;
        cim.query((L"SELECT CommandLine FROM Win32_Process WHERE ProcessId="+to_wstring(pid)).c_str(),[&](auto row){
            _variant_t line;
            if(SUCCEEDED(row->Get(L"CommandLine",0,&line,nullptr,nullptr))&&line.vt==VT_BSTR&&line.bstrVal)
                result=wstring(line.bstrVal).substr(0,2048);
        });
        Handle target(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid));
        FILETIME start{},end{},k{},u{};
        if(!target.value||!GetProcessTimes(target.value,&start,&end,&k,&u)||id!=std::format("p{}-{}",pid,value(start)))return {};
        return result;
    });
}
wstring serviceEvents(const wstring& name,const wstring& displayName,bool ru){
    // Fixed query. Match exact service data in memory, never interpolate ID into XPath.
    auto channelEvents=EvtQuery(nullptr,L"System",L"*[System[Provider[@Name='Service Control Manager']]]",
                         EvtQueryChannelPath|EvtQueryReverseDirection);
    if(!channelEvents)return ru?L"Журнал недоступен":L"Log unavailable";
    wstring out;
    auto field=[](const wstring& xml,const wstring& left,const wstring& right){
        auto a=xml.find(left);if(a==wstring::npos)return wstring{};
        a+=left.size();auto b=xml.find(right,a);return b==wstring::npos?wstring{}:xml.substr(a,b-a);
    };
    for(int n=0;n<512&&out.size()<3000;n++){
        EVT_HANDLE ev{};DWORD count{},used{},props{};
        if(!EvtNext(channelEvents,1,&ev,100,0,&count))break;
        EvtRender(nullptr,ev,EvtRenderEventXml,0,nullptr,&used,&props);
        if(used&&used<=65536){
            std::vector<wchar_t> buf(used/sizeof(wchar_t)+1);
            if(EvtRender(nullptr,ev,EvtRenderEventXml,used,buf.data(),&used,&props)){
                wstring xml=buf.data();
                if(xml.find(L">"+name+L"</Data>")!=wstring::npos||xml.find(L">"+displayName+L"</Data>")!=wstring::npos){
                    auto stamp=field(xml,L"SystemTime='",L"'").substr(0,19);
                    auto id=field(field(xml,L"<EventID",L"</EventID>")+L"<",L">",L"<");
                    out+=stamp+L" UTC  ·  "+id+L"  "+field(xml,L"Name='param2'>",L"</Data>").substr(0,100)+L"\n";
                }
            }
        }
        EvtClose(ev);
    }
    EvtClose(channelEvents);
    return displayName+L"\n"+(out.empty()?(ru?L"Нет совпадений среди последних 512 событий SCM":L"No matches in the last 512 SCM events"):out);
}
struct Target {wstring machine;DWORD pid;string token,id;wstring exe;};
struct Results {
    string op;
    std::vector<Target> success,failed;
};
std::future<Results> worker;
void activity(const string& op,const std::vector<Target>& targets,const char* stage){
    if(targets.empty())return;
    J items=J::array();
    for(auto& t:targets)items.push_back({{"id",t.id},{"machine",utf(t.machine)},{"pid",t.pid}});
    primary.send({{"processActivity",{{"op",op},{"stage",stage},{"items",std::move(items)}}}});
}
void report(const Results& result){
    activity(result.op,result.success,"accepted");
    activity(result.op,result.failed,"failed");
    for(auto& p:result.success)if(!p.machine.empty()){
        if(result.op=="suspend")suspended[p.id]={p.machine,p.pid,p.token};
        if(result.op=="resume"||result.op=="kill")suspended.erase(p.id);
    }
    auto msg=tr(L"Accepted: ",L"Выполнено: ")+to_wstring(result.success.size());
    if(!result.failed.empty()){
        msg+=tr(L"\nSkipped (exited, protected, changed or no access): ",L"\nПропущено (завершён, защищён, изменился или нет прав): ")+to_wstring(result.failed.size());
        for(auto& p:result.failed)if(msg.size()<1600)
            msg+=L"\n"+(p.machine.empty()?L"Windows":p.machine)+L" · "+p.exe+L" · "+to_wstring(p.pid);
        information(msg);
    }else notice(msg);
    recordEvent(L"Pulse",wide(result.op)+L" · "+to_wstring(result.success.size())+L"/"+to_wstring(result.success.size()+result.failed.size()));
    nextLinux=nextMetrics=0;sync();
}
void dispatch(const J& j){
    if(worker.valid())return notice(tr(L"Process operation in progress",L"Предыдущая операция ещё выполняется"));
    auto op=j.value("op",j.value("end",false)?string("kill"):string("suspend"));
    int level=j.value("level",2);
    auto& items=j.at("items");
    bool root=j.value("root",false);
    if(!items.is_array()||items.empty()||items.size()>1024||level<0||level>4)return;
    ULONG_PTR mask=0;wstring cpus;
    if(op=="affinity")for(auto& id:j.at("cpus")){
        int i=id.get<int>();
        if(i<0||i>=64||i>=int(GetActiveProcessorCount(ALL_PROCESSOR_GROUPS)))return;
        if(mask&(ULONG_PTR(1)<<i))continue;
        mask|=ULONG_PTR(1)<<i;
        if(!cpus.empty())cpus+=L",";
        cpus+=to_wstring(i);
    }
    if(linuxVerb(op,level,cpus).empty())return;
    std::set<std::pair<wstring,DWORD>> seen;
    std::vector<Target> validated;
    for(auto& p:items){
        Target t{wide(p.value("machine",j.value("machine",""))),p.at("pid").get<DWORD>(),p.value("token",""),
            p.at("id").get<string>(),wide(p.at("exe"))};
        if(!t.machine.empty()&&!available(t.machine))return;
        if(!seen.emplace(t.machine,t.pid).second)continue;
        if(t.id.size()>180||t.exe.size()>512)return;
        validated.push_back(t);
    }
    auto text=op=="kill"?tr(L"Force end processes? Unsaved changes may be lost.",L"Завершить принудительно? Несохранённые данные могут быть потеряны."):
        op=="close"?tr(L"Request close?",L"Запросить штатное завершение?"):
        op=="suspend"?tr(L"Suspend selected processes?",L"Приостановить выбранные процессы?"):
        op=="resume"?tr(L"Resume selected processes?",L"Продолжить выбранные процессы?"):
        tr(L"Apply process settings?",L"Применить настройки процессов?");
    wstring message=text;
    message+=L"\n"+to_wstring(validated.size())+tr(L" selected",L" выбрано");
    if(root)message+=tr(L"\nWSL: as Linux root",L"\nWSL: от имени root");
    for(auto& t:validated)if(message.size()<1100)
        message+=L"\n"+(t.machine.empty()?L"Windows":t.machine)+L" · "+t.exe+L" · "+to_wstring(t.pid);
    if(!approve(message))return;
    if(op=="kill"||op=="close")activity(op,validated,"started");
    Results result{op};
    std::map<wstring,std::vector<Target>> groups;
    for(auto& t:validated){
        if(!t.machine.empty()){groups[t.machine].push_back(t);continue;}
        bool ok=(op!="suspend"||!held.contains(t.id))&&(op!="resume"||held.contains(t.id))&&
            changeProcess(t.id,t.pid,op=="kill",op,level,mask);
        (ok?result.success:result.failed).push_back(t);
    }
    if(groups.empty()){report(result);return;}
    worker=std::async(std::launch::async,[groups=std::move(groups),result=std::move(result),op,level,cpus,root]()mutable{
        for(auto& [m,targets]:groups){
            std::vector<std::pair<DWORD,string>> ids;
            for(auto& t:targets)ids.emplace_back(t.pid,t.token);
            auto ok=linuxBatch(m,ids,op,level,cpus,root);
            for(auto& t:targets)(ok.contains(t.pid)?result.success:result.failed).push_back(t);
        }
        return result;
    });
}
}
