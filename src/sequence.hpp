// Pulse owns an ordered sign-in queue. Existing policies and rules remain independent.
namespace flow {
using center::require;
using center::quotedArg;
constexpr wchar_t seqKey[]=L"Sequence.v1",runKey[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
J steps=load(seqKey,J::array());
// Workflows run on the same executor, but never replace the approved sign-in sequence.
J chain;
bool custom(){return chain.is_object();}
// A subgraph borrows the parent executor. Only read-only computations and
// messages may use worker lanes. Host actions always go through tick().
struct Frame {size_t at;ULONGLONG entered,expires;};
std::vector<Frame> stackPath;
const J& planSteps(){
    if(!custom())return steps;
    auto* nodes=&chain.at("graph");
    for(auto& frame:stackPath)nodes=&nodes->at(frame.at).at("parts").at(0).at("graph");
    return *nodes;
}
std::string location(size_t position){
    std::string path;
    for(auto& f:stackPath)path+=std::to_string(f.at+1)+"/";
    return path+std::to_string(position+1);
}
constexpr auto runsKey=L"CanvasRuns.v1";
J recent=load(runsKey,J::array()),eventsInRun=J::array();
ULONGLONG runAt{},enteredAt{};
string runId;
std::set<string> stops;
bool singleStep=false;
string routeKey(const J& item){
    auto copy=item;
    for(auto field:{"board","folders","canvasHost","beforeQueue","on"})copy.erase(field);
    auto dropLayout=[](auto& self,J& parent,int depth)->void{
        if(depth>=4||!parent.contains("graph"))return;
        for(auto& child:parent.at("graph"))if(child.contains("parts"))
            for(auto& part:child.at("parts"))if(part.is_object()){
                part.erase("board");self(self,part,depth+1);
            }
    };
    dropLayout(dropLayout,copy,0);
    return modes::token("g",copy);
}
void openRun(ULONGLONG now){
    stackPath.clear();stops.clear();singleStep=false;eventsInRun=J::array();
    runAt=enteredAt=now;runId=custom()?routeKey(chain):modes::token("q",steps);
}
void mark(size_t index,const string& code,ULONGLONG now){
    if(eventsInRun.size()<128)eventsInRun.push_back(J::array({location(index),code,now>=enteredAt?now-enteredAt:0}));
}
void closeRun(const string& code,ULONGLONG now){
    if(runId.empty())return;
    if(!recent.is_array())recent=J::array();
    SYSTEMTIME tm{};GetLocalTime(&tm);
    recent.push_back({{"id",runId},{"status",code},{"duration",now>=runAt?now-runAt:0},
        {"time",std::format("{:04}-{:02}-{:02} {:02}:{:02}:{:02}",tm.wYear,tm.wMonth,tm.wDay,tm.wHour,tm.wMinute,tm.wSecond)},{"events",eventsInRun}});
    while(recent.size()>16||(!recent.empty()&&recent.dump().size()>22000))recent.erase(recent.begin());
    storeText(runsKey,dump(recent));runId.clear();
}

size_t cursor{},lastSuccess{}; // One-based index for the readiness gate after a branch.
bool running=false,started=false,waiting=false,cancelled=false;
ULONGLONG dueAt{},deadline{},checkAt{};
std::future<bool> work;
std::shared_ptr<wstring> scriptReport;
wstring outcome;
bool textOK(const string&);
bool threshold(const string&,int,int,ULONGLONG);
bool availablePort(int);
#include "workflow.hpp"
J config(){
    return {{"runs",recent},{"current",location(cursor)},{"runId",runId},{"elapsed",running?GetTickCount64()-runAt:0},{"queueId",modes::token("q",steps)},{"steps",steps},{"workflow",running&&custom()?chain.at("name"):J("")},{"running",running},{"index",cursor},{"result",utf(outcome)},{"trace",graphOps::traceLog},{"vars",graphOps::values},{"debugName",custom()?chain.at("name"):J("")},{"paused",graphOps::paused}};
}
bool textOK(const string& s){return s.size()<=1024&&s.find('\0')==string::npos&&s.find_first_of("\r\n")==string::npos;}
void sendMessage(const string& delivery,const string& text,const wstring& title){
    auto body=wide(text);
    if(delivery=="log"){recordEvent(title,body);return;}
    if(delivery=="tray")balloon(body);
    else {
        const bool quiet=delivery=="silent";
        const auto result=pulse::messages::show(title,body,quiet);
        if(result==pulse::messages::Delivery::Muted)
            body+=tr(L" · Windows notifications disabled",L" · Уведомления Windows выключены");
        else if(result==pulse::messages::Delivery::Fallback){
            if(!quiet)balloon(body);
            body+=quiet?tr(L" · History only",L" · Только журнал"):tr(L" · Tray",L" · Трей");
        }
    }
    recordEvent(title,body);
}
bool valid(const J& e,bool workflow=false){
    try{
        if(!e.is_object()||!e.at("on").is_boolean()||!e.at("skip").is_boolean())return false;
        for(auto k:{"name","machine","kind","origin","args","gate"})if(!textOK(e.at(k).get<string>()))return false;
        for(auto k:{"delay","limit","timeout"})if(!e.at(k).is_number_integer()||e.at(k)<0||e.at(k)>65535)return false;
        if(e.at("timeout")<1||e.at("delay")>3600||e.at("timeout")>3600)return false;
        auto gate=e.at("gate").get<string>();
        if(gate!="ready"&&gate!="time"&&gate!="cpu"&&gate!="ram"&&gate!="net"&&gate!="port")return false;
        if((gate=="cpu"&&e.at("limit")>100)||(gate=="port"&&e.at("limit")==0))return false;
        auto name=wide(e.at("name")),m=wide(e.at("machine"));
        if(!m.empty()&&!bootName(m))return false;
        if(e.contains("format")&&!e.at("format").is_boolean())return false;
        if(e.contains("delivery")&&(e.at("kind")!="note"||!graphOps::oneOf(e.at("delivery"),{"windows","silent","tray"})))return false;
        if(workflow&&e.at("kind")=="builtin")return !m.empty()&&e.at("origin")==""&&e.at("args")==""&&
            !name.empty()&&name.size()<=128&&e.at("script").is_number_integer()&&e.at("script")>=0&&e.at("script")<=2;
        if(workflow&&graphOps::operation(e.at("kind")))return graphOps::check(e);
        if(e.at("kind")=="note"||e.at("kind")=="wait")return !name.empty()&&name.size()<=128&&m.empty()&&e.at("args")==""&&e.at("origin")=="";
        if(e.at("kind")=="app")return m.empty()&&localApp(name)&&_wcsicmp(std::filesystem::path(name).filename().c_str(),L"WslPulse.exe");
        if(e.at("args")!="")return false;
        if(e.at("kind")=="distro")return !m.empty()&&m==name;
        if(e.at("kind")=="script")return !m.empty()&&name.starts_with(L"/")&&name.size()>1&&
            name.find_first_not_of(L"/abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.")==wstring::npos;
        if(e.at("kind")=="unit")return !m.empty()&&!service(J{{"unit",utf(name)}}).empty();
        if(e.at("kind")=="service")return m.empty()&&!name.empty()&&winState(utf(name))>=0;
    }catch(...){}
    return false;
}
bool contains(const J& all,const J& e){
    return std::any_of(all.begin(),all.end(),[&](auto& x){return x.at("kind")==e.at("kind")&&x.at("machine")==e.at("machine")&&
        !_wcsicmp(wide(x.at("name")).c_str(),wide(e.at("name")).c_str())&&x.at("args")==e.at("args");});
}
bool write(const J& next){
    if(load(seqKey,J::array())!=steps)return false;
    storeText(seqKey,dump(next));
    if(load(seqKey,J::array())!=next)return false;
    steps=next;return true;
}
void save(const J& j,wstring* preview=nullptr){
    require(!running&&steps==j.at("old"));
    auto list=j.at("steps");require(list.is_array()&&list.size()<=64&&list.dump().size()<=100000);
    J verified=J::array();wstring details;
    for(auto& e:list){
        require(valid(e)&&!contains(verified,e));
        if(e.at("origin")!="")require(contains(steps,e)&&std::any_of(steps.begin(),steps.end(),[&](auto& x){
            return x.at("origin")==e.at("origin")&&x.at("name")==e.at("name")&&x.at("machine")==e.at("machine")&&x.at("kind")==e.at("kind")&&x.at("args")==e.at("args");
        }));
        auto m=wide(e.at("machine"));
        if(!m.empty())require(available(m));
        if(e.at("kind")=="app"&&e.at("origin")==""){
            for(auto& row:parked)require(!sameWindowsPath(wide(row.at("original").at("path")),wide(e.at("name"))));
        }
        if(e.at("kind")=="app")for(auto& x:startup)if(x.at("on")==true)require(!sameWindowsPath(wide(x.at("path")),wide(e.at("name"))));
        verified.push_back(e);
        if(e.at("on")==true)details+=L"\n"+m+L" · "+wide(e.at("name"))+L" "+wide(e.at("args"));
    }
    for(auto& before:steps)if(before.at("origin")!="")
        require(std::any_of(list.begin(),list.end(),[&](auto& x){return before.at("origin")==x.at("origin")&&x.at("name")==before.at("name");}));
    if(preview){*preview+=L"\n"+wstring(tr(L"Sign-in sequence",L"Очередь входа"))+details;return;}
    if(!approve(tr(L"Save sign-in sequence?",L"Сохранить порядок запуска при входе?")+details))return;
    require(write(list));outcome.clear();record(L"Pulse",tr(L"Sequence saved",L"Очередь сохранена"));
}
bool availablePort(int port){
    ULONG len=0;GetTcpTable(nullptr,&len,FALSE);
    if(!len||len>16*1024*1024)return false;
    std::vector<BYTE> buffer(len);auto tcp=reinterpret_cast<PMIB_TCPTABLE>(buffer.data());
    if(GetTcpTable(tcp,&len,FALSE))return false;
    for(DWORD i=0;i<tcp->dwNumEntries;i++){
        auto& row=tcp->table[i];
        if(row.dwState==MIB_TCP_STATE_LISTEN&&int(((row.dwLocalPort&255)<<8)|((row.dwLocalPort>>8)&255))==port)return true;
    }
    return false;
}
bool threshold(const string& gate,int limit,int cpu,ULONGLONG freeBytes){
    if(gate=="cpu")return cpu>=0&&cpu<=limit;
    if(gate=="ram")return freeBytes>=ULONGLONG(limit)*1048576;
    if(gate=="net"){DWORD flags{};return InternetGetConnectedState(&flags,0)!=FALSE;}
    if(gate=="port")return availablePort(limit);
    return gate=="time"||gate=="ready";
}
bool launch(const J& e){
    auto name=wide(e.at("name")),m=wide(e.at("machine"));
    if(e.at("kind")=="app"){
        if(launchBlocked(name))return false;
        if(appRunning(name)&&e.at("args")=="")return true;
        if(e.at("args")=="")return launchApp(name);
        auto cmd=quotedArg(name)+L" "+wide(e.at("args"));
        STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
        if(!CreateProcessW(name.c_str(),cmd.data(),nullptr,nullptr,FALSE,0,nullptr,
            std::filesystem::path(name).parent_path().c_str(),&si,&pi))return false;
        CloseHandle(pi.hThread);CloseHandle(pi.hProcess);return true;
    }
    if(e.at("kind")=="service"){
        if(winState(utf(name))==1)return true;
        return windowsControl(name,true,false).ends_with(L" · Request accepted");
    }
    if(m.empty()||!runningNow(m))return false;
    if(e.at("kind")=="script")return capture(systemFile(L"wsl.exe"),L"wsl.exe -d "+m+L" --exec /bin/sh "+quotedArg(name),true,true,60000).has_value();
    auto q=J{{"unit",e.at("name")},{"machine",e.at("machine")}};
    return activeState(q)==1||executePlan(m,service(q)).done==1;
}
// V1 workflows and the sign-in queue retain their implicit order. V2 has explicit ports.
bool wired(){return custom()&&(!stackPath.empty()||chain.at("v")==2);}
size_t destination(const J& e,bool ok){
    if(!ok&&!e.contains("failTo"))return planSteps().size();
    int next=e.at(ok?"okTo":"failTo");
    return next<0?planSteps().size():size_t(next);
}
void complete(bool ok,ULONGLONG now,bool choseNo=false,string reason="");
void finish(bool ok,ULONGLONG now,const string& reason){
    if(!stackPath.empty()){
        auto frame=stackPath.back();stackPath.pop_back();
        cursor=frame.at;enteredAt=frame.entered;deadline=frame.expires;lastSuccess=0;
        complete(ok,now,false,reason);return;
    }
    running=false;graphOps::paused=false;closeRun(reason,now);
}
void prepare(ULONGLONG now){
    waiting=false;enteredAt=now;
    while(cursor<planSteps().size()&&!allowStep(planSteps()[cursor])){
        const bool excluded=planSteps()[cursor]["on"]==true;
        mark(cursor,excluded?"profile":"disabled",now);
        if(custom()&&excluded){outcome=tr(L"Skipped by profile",L"Пропущено профилем");finish(false,now,"profile");return;}
        cursor=wired()?destination(planSteps()[cursor],true):cursor+1;
    }
    if(cursor>=planSteps().size()){finish(true,now,"ok");return;}
    dueAt=now+1000ull*planSteps()[cursor].at("delay").get<int>();
    deadline=dueAt+1000ull*planSteps()[cursor].at("timeout").get<int>();
    if(!stackPath.empty())deadline=std::min(deadline,stackPath.back().expires);
    checkAt=std::min(dueAt,deadline+1);
    if(singleStep||stops.contains(location(cursor))){
        graphOps::paused=true;graphOps::pauseStart=now;singleStep=false;
    }
}
void complete(bool ok,ULONGLONG now,bool choseNo,string reason){
    auto& e=planSteps().at(cursor);
    bool branch=e.at("kind")=="branch",decided=branch&&(ok||choseNo);
    if(reason.empty())reason=decided?(ok?"yes":"no"):ok?"ok":"failed";
    mark(cursor,reason,now);
    if(custom()){
        lastSuccess=ok||decided?cursor+1:0;
        graphOps::trace(location(cursor),e.at("kind").get<string>()+" · "+reason);
    }
    outcome=wide(location(cursor))+L" · "+wide(e.at("kind"))+(decided?(ok?tr(L" · Yes",L" · Да"):tr(L" · No",L" · Нет")):ok?L" · OK":tr(L" · Failed or timed out",L" · Ошибка или тайм-аут"));
    recordEvent(custom()?wide(chain.at("name")):tr(L"Pulse queue",L"Очередь Pulse"),outcome);
    if(branch&&!decided){finish(false,now,reason);return;}
    if(wired()){
        auto next=destination(e,ok);
        if(next>=planSteps().size()){finish(ok||decided,now,ok||decided?"ok":reason);return;}
        cursor=next;prepare(now);return;
    }
    if(ok&&custom()&&e.value("finish",false)){finish(true,now,"ok");return;}
    if(!ok&&custom()&&e.contains("failTo")){cursor=e.at("failTo");prepare(now);return;}
    if(!ok&&!e.at("skip").get<bool>()){finish(false,now,reason);return;}
    ++cursor;prepare(now);
}
void start(ULONGLONG now){
    if(running||work.valid())return;
    chain=nullptr;graphOps::reset();openRun(now);
    if(IsUserAnAdmin()||!planSteps().is_array()||planSteps().empty()||planSteps().size()>64)return;
    started=true;running=true;cancelled=false;cursor=0;outcome.clear();prepare(now);
}
// Bounded DAG. Check disconnected islands as well, even in disabled drafts.
bool validWires(const J& rule){
    auto& nodes=rule.at("graph");
    int n=int(nodes.size());
    auto index=[&](const J& wireTarget,int low){return wireTarget.is_number_integer()&&wireTarget>=low&&wireTarget<n;};
    if(!index(rule.at("startAt"),rule.at("on")==true?0:-1))return false;
    for(auto& step:nodes){
        if(!index(step.at("okTo"),-1)||step.at("skip")!=false||step.value("finish",false))return false;
        if(step.contains("failTo")&&!index(step.at("failTo"),0))return false;
    }
    std::array<int,20> colors{};
    auto visit=[&](auto& self,int i)->bool{
        if(i<0||colors[i]==2)return true;
        if(colors[i]==1)return false;
        colors[i]=1;
        if(!self(self,nodes[i].at("okTo"))||!self(self,nodes[i].value("failTo",-1)))return false;
        colors[i]=2;return true;
    };
    if(!visit(visit,rule.at("startAt")))return false;
    if(rule.at("on")==true){
        // A disabled block only forwards its success port.
        std::array<bool,20> seen{};
        auto reach=[&](auto& self,int i)->void{
            if(i<0||seen[i])return;
            seen[i]=true;self(self,nodes[i].at("okTo"));
            if(nodes[i].at("on")==true)self(self,nodes[i].value("failTo",-1));
        };
        reach(reach,rule.at("startAt"));
        for(int i=0;i<n;++i)if(!seen[i]&&nodes[i].at("on")==true)return false;
    }
    for(int i=0;i<n;++i)if(!visit(visit,i))return false;
    return true;
}
bool validPart(const J& part,int depth=1,bool host=false){
    if(depth>4)return false;
    if(!part.is_object()||!part.at("name").is_string()||!textOK(part.at("name"))||part.at("name")==""||
        part.at("on")!=true||!part.at("graph").is_array()||part.at("graph").empty()||part.at("graph").size()>20)return false;
    bool enabled=false;
    for(auto& child:part.at("graph")){
        string kind=child.at("kind");
        if(!valid(child,true)||child.at("origin")!="")return false;
        if(!host&&(!(kind=="wait"||kind=="note"||graphOps::operation(kind))||graphOps::group(kind)))return false;
        if(graphOps::group(kind))for(auto& nested:child.at("parts"))
            if(!validPart(nested,depth+1,kind=="sub"))return false;
        if(child.at("on")==true)enabled=true;
    }
    return enabled&&validWires(part);
}
// A visual path never changes execution order or grants an execution target.
bool validPlacement(const J& rule){
    if(rule.contains("canvasHost")){
        const auto host=rule.at("canvasHost").get<string>();
        if(!host.empty()&&(!textOK(host)||!bootName(wide(host))))return false;
    }
    if(rule.contains("folders")){
        const auto& names=rule.at("folders");
        if(!names.is_array()||names.size()>4)return false;
        for(const auto& item:names){
            auto title=item.get<string>();
            if(title.empty()||!textOK(title)||wide(title).size()>48||title.front()==' '||title.back()==' '||
               title.find('/')!=string::npos||title.find_first_of("\t")!=string::npos)return false;
        }
    }
    return true;
}
bool validChain(const J& rule){
    try{
        if(!validPlacement(rule))return false;
        if(!rule.contains("graph")||(rule.at("v")!=1&&rule.at("v")!=2)||!rule.at("windows").is_boolean()||rule.at("a")!=2||
           rule.at("next")!=-1||rule.at("c")==3||!validRule(rule))return false;
        if(rule.at("windows")==false&&(rule.at("t")!=2&&rule.at("t")!=6))return false;
        if((rule.at("t")==2||rule.at("t")==6)&&rule.at("c")!=0)return false;
        auto& list=rule.at("graph");
        if(!list.is_array()||list.empty()||list.size()>20)return false;
        bool enabled=false;
        for(size_t i=0;i<list.size();++i){
            auto& e=list[i];
            if(!valid(e,true)||e.at("origin")!="")return false;
            if(graphOps::group(e.at("kind")))for(auto& part:e.at("parts"))if(!validPart(part,1,e.at("kind")=="sub"))return false;
            if(e.contains("finish")&&!e.at("finish").is_boolean())return false;
            if(rule.at("v")==1&&e.contains("failTo")&&(!e.at("failTo").is_number_integer()||e.at("failTo")<=i||e.at("failTo")>=list.size()))return false;
            if(e.at("on")==true)enabled=true;
        }
        graphOps::Types types;
        return enabled&&(rule.at("v")==1||validWires(rule))&&graphOps::declare(list,types)&&graphOps::typed(list,types);
    }catch(...){return false;}
}
bool beginChain(const J& rule,ULONGLONG now){
    if(running||work.valid()||IsUserAnAdmin()||!validChain(rule))return false;
    graphOps::reset();chain=rule;openRun(now);lastSuccess=0;running=true;cancelled=false;
    int entryIndex=wired()?rule.at("startAt").get<int>():0;
    cursor=entryIndex<0?planSteps().size():size_t(entryIndex);
    outcome.clear();prepare(now);
    return true;
}
void tick(ULONGLONG now){
    if(!running)return;
    if(graphOps::task){
        auto& run=*graphOps::task;
        std::lock_guard lock(run.guard);
        run.current=sample;
        if(cancelled||std::find(rules.begin(),rules.end(),chain)==rules.end())run.stop=true;
        for(auto& event:run.events)graphOps::trace(event[0],event[1]);
        run.events.clear();
    }
    if(work.valid()){
        if(!done(work))return;
        bool ok=false,choseNo=false;try{ok=work.get();}catch(...){}
        if(auto run=graphOps::task){
            if(!cancelled&&load(ruleKey,J::array())==rules&&std::find(rules.begin(),rules.end(),chain)!=rules.end()){
                if(run->alive()){
                    choseNo=run->choseNo;
                    graphOps::values.update(run->result);
                    for(auto& [channel,text]:run->messages)sendMessage(channel,text,wide(chain.at("name")));
                }else ok=false;
            }else cancelled=true;
            graphOps::task.reset();
        }
        if(scriptReport){
            if(!cancelled&&!scriptReport->empty())recordEvent(wide(chain.at("name")),*scriptReport);
            scriptReport.reset();
        }
        if(!cancelled)complete(ok,now,choseNo,(!ok&&!choseNo&&now>deadline)?"timeout":"");
        if(!running)return;
        if(!running)graphOps::paused=false;
    }
    if(graphOps::paused&&!cancelled){
        if(custom()&&(std::find(rules.begin(),rules.end(),chain)==rules.end()||load(ruleKey,J::array())!=rules))
            cancelled=true;
        else return;
    }
    if(!cancelled&&now<checkAt)return;
    if(cancelled||(custom()?std::find(rules.begin(),rules.end(),chain)==rules.end()||load(ruleKey,J::array())!=rules:load(seqKey,J::array())!=steps)){mark(cursor,"cancelled",now);closeRun("cancelled",now);stackPath.clear();running=false;graphOps::paused=false;outcome=tr(L"Cancelled",L"Остановлено");return;}
    if(!running||now<checkAt||job.valid()||busyRuntime()||operation.valid()||unitBusy())return;
    if(custom()&&(!modes::enabled("r",chain)||!allowStep(planSteps()[cursor]))){
        mark(cursor,"profile",now);outcome=tr(L"Skipped by profile",L"Пропущено профилем");
        stackPath.clear();running=false;closeRun("profile",now);return;
    }
    checkAt=now+1000;
    auto& e=planSteps().at(cursor);auto m=wide(e.at("machine"));
    if(!waiting&&e.at("kind")=="app"&&deferStep(now,e)){deadline+=1000;return;}
    bool advanced=custom()&&graphOps::operation(e.at("kind"));
    if(now>deadline){complete(false,now,false,"timeout");return;}
    if(!valid(e,custom())){complete(false,now,false,"invalid");return;}
    if(!m.empty()&&(!available(m)||runtimes.at(m).paused())){
        complete(false,now,false,available(m)?"paused":"missing");return;
    }
    if(waiting){
        auto state=runtimes.at(m).state;
        if(state==Run::Running)complete(true,now);
        else if(state==Run::Conflict||state==Run::Failed||state==Run::Unhealthy)complete(false,now);
        return;
    }
    if(!threshold(e.at("gate"),e.at("limit"),sample.cpu,sample.available))return;
    if(e.at("gate")=="ready"&&(custom()?lastSuccess:cursor)){
        size_t k=custom()?lastSuccess:cursor;
        while(k&&!allowStep(planSteps()[k-1]))--k;
        if(k){auto& prev=planSteps()[k-1];if(prev["kind"]=="app"&&!appRunning(wide(prev["name"])))return;
              if(prev["kind"]=="service"&&winState(prev["name"])!=1)return;}
    }
    if(custom()&&e.at("kind")=="sub"){
        auto entry=e.at("parts").at(0).at("startAt").get<size_t>();
        stackPath.push_back({cursor,enteredAt,deadline});
        cursor=entry;lastSuccess=0;prepare(now);return;
    }
    if(advanced){
        auto run=std::make_shared<graphOps::Session>();run->current=sample;run->until=deadline;
        graphOps::task=run;
        try{work=std::async(std::launch::async,graphOps::execute,e,graphOps::values,run,location(cursor));}
        catch(...){graphOps::task.reset();complete(false,now);}
        return;
    }
    if(!m.empty()&&!controllable(m))return;
    if(e.at("kind")=="note"||e.at("kind")=="wait"){
        if(e.at("kind")=="note"){
            string text=e.at("name");
            if(custom()&&e.value("format",false))text=graphOps::message(text,graphOps::values);
            sendMessage(e.value("delivery","windows"),text,custom()?wide(chain.at("name")):L"WSL Pulse");
        }
        complete(true,now);return;
    }
    if(e.at("kind")=="distro"){
        if(isUp(m)&&runtimes.at(m).state==Run::Running){complete(true,now);return;}
        if(power(m,true))waiting=true;
    }else{
        if(!m.empty()&&!isUp(m))return;
        if(e.at("kind")=="builtin"){
            auto reportOut=std::make_shared<wstring>();
            work=std::async(std::launch::async,[reportOut,policyCopy=runtimes.at(m).config,idx=e.at("script").get<int>(),ru=russian]{
                auto result=script(idx,policyCopy,ru);
                *reportOut=result;
                return result!=L"WSL offline"&&result!=L"Backup failed"&&result!=L"Backup incomplete"&&result!=L"Check failed";
            });
            scriptReport=std::move(reportOut);
        }else work=std::async(std::launch::async,launch,e);
    }
}
// Only lossless, per-user sources are transferable. No command lines enter the web view.
constexpr wchar_t parkedKey[]=L"NativeStartup.v1";
J parked=load(parkedKey,J::array());
bool simpleName(const wstring& n){
    return !n.empty()&&n.size()<180&&n.find_first_of(L"\\/:*?\"<>|\r\n")==wstring::npos&&n.find(L'\0')==wstring::npos&&n.front()!=L'.'&&n.back()!=L' '&&n.back()!=L'.';
}
bool userApp(const wstring& path){
    wchar_t dir[MAX_PATH]{};GetWindowsDirectoryW(dir,MAX_PATH);
    auto file=std::filesystem::path(path).filename().wstring();
    return localApp(path)&&center::localPath(path)&&_wcsnicmp(dir,path.c_str(),wcslen(dir))&&
        _wcsicmp(file.c_str(),L"WslPulse.exe")&&_wcsicmp(file.c_str(),L"SecurityHealthSystray.exe");
}
wstring shortcutPath(const wstring& name,bool moved){
    PWSTR p{};if(FAILED(SHGetKnownFolderPath(moved?FOLDERID_LocalAppData:FOLDERID_Startup,0,nullptr,&p)))return {};
    std::filesystem::path base=p;CoTaskMemFree(p);
    if(moved)base/=L"WSL Pulse Startup Backup";
    return (base/(name+L".lnk")).wstring();
}
#include "approval.hpp"
#include "startup_guard.hpp"
constexpr wchar_t undoKey[]=L"StartupUndo.v1";
// Save the initial state, never command arguments. Restoration uses normal
// validation, permission checks and a fresh user confirmation.
void checkpoint(const string& kind,const wstring& name,bool on,const wstring& identity){
    J saved=load(undoKey,J::array());
    if(!saved.is_array())saved=J::array();
    auto keyName=kind+"/"+utf(name);
    auto hash=utf(digest(identity));
    for(auto& row:saved)if(row.is_object()&&row.value("key","")==keyName&&row.value("hash","")==hash)return;
    if(saved.size()>=256)saved.erase(saved.begin());
    saved.push_back({{"key",keyName},{"on",on},{"hash",hash}});
    storeText(undoKey,dump(saved));require(load(undoKey,J::array())==saved);
}
void annotate(J& row,const J& saved,const string& kind,const wstring& name,const wstring& identity){
    auto id=kind+"/"+utf(name);
    for(auto& old:saved)if(old.is_object()&&old.value("key","")==id&&old.value("hash","")==utf(digest(identity))&&old.contains("on")&&old.at("on").is_boolean()&&old.at("on")!=row.at("on")){
        row["restoreOn"]=old.at("on");return;
    }
}
wstring missingLink(const wstring& name){
    if(!simpleName(name)||guarded(name))return {};
    auto file=shortcutPath(name,false);
    if(!center::localPath(file))return {};
    auto target=shortcutExe(file);
    if(!center::localPath(target)||!target.ends_with(L".exe")||guarded(target)||
       GetFileAttributesW(target.c_str())!=INVALID_FILE_ATTRIBUTES)return {};
    auto code=GetLastError();
    return code==ERROR_FILE_NOT_FOUND||code==ERROR_PATH_NOT_FOUND?target:L"";
}
bool toggledOff(const wstring& name,bool link){
    return !readApproval(HKEY_CURRENT_USER,name+(link?L".lnk":L""),link).on();
}
wstring nativeTarget(const wstring& name,bool link){
    if(!simpleName(name))return {};
    if(link){
        auto path=shortcutPath(name,false);
        if(!center::localPath(path))return {};
        return shortcutExe(path,true);
    }
    wchar_t cmd[4096]{};DWORD len=sizeof(cmd);
    if(RegGetValueW(HKEY_CURRENT_USER,runKey,name.c_str(),RRF_RT_REG_SZ|RRF_RT_REG_EXPAND_SZ|RRF_NOEXPAND,nullptr,cmd,&len))return {};
    return executableOf(cmd);
}
bool mayToggle(const wstring& name,const wstring& path){
    auto lower=name+L" "+std::filesystem::path(path).filename().wstring();
    CharLowerBuffW(lower.data(),DWORD(lower.size()));
    for(auto marker:{L"wsl pulse",L"wslpulse",L"securityhealth",L"antivirus",L"defender"})if(lower.find(marker)!=wstring::npos)return false;
    return simpleName(name)&&userApp(path);
}
wstring machineApp(const wstring& name,bool x86){
    if(!simpleName(name)||readApproval(HKEY_CURRENT_USER,name,false,x86).state!=Approval::State::Default)return {};
    wchar_t cmd[4096]{};DWORD len=sizeof(cmd);
    DWORD flags=RRF_RT_REG_SZ|RRF_RT_REG_EXPAND_SZ|RRF_NOEXPAND|(x86?RRF_SUBKEY_WOW6432KEY:0);
    if(RegGetValueW(HKEY_LOCAL_MACHINE,runKey,name.c_str(),flags,nullptr,cmd,&len))return {};
    auto path=executableOf(cmd);
    return (mayToggle(name,path)||vendorEntry(name,path))?path:L"";
}
bool writeApproval(const wstring& name,bool link,const wstring& expected,bool enable){
    auto value=name+(link?L".lnk":L"");
    auto old=readApproval(HKEY_CURRENT_USER,value,link);
    if(!old.writable()||enable==old.on()||!mayToggle(name,expected)||!sameWindowsPath(nativeTarget(name,link),expected))return false;
    std::array<BYTE,12> bytes{};bytes[0]=enable?2:3;
    if(!enable){FILETIME t{};GetSystemTimeAsFileTime(&t);memcpy(bytes.data()+4,&t,sizeof(t));}
    if(RegSetKeyValueW(HKEY_CURRENT_USER,approvalPath(link).c_str(),value.c_str(),REG_BINARY,bytes.data(),DWORD(bytes.size())))return false;
    auto after=readApproval(HKEY_CURRENT_USER,value,link);
    return after.known()&&after.bytes==bytes;
}
J snapshotOf(const wstring& name,bool link){
    if(!simpleName(name)||toggledOff(name,link))return nullptr;
    wstring raw,path;
    if(link){
        auto file=shortcutPath(name,false);
        if(!center::localPath(file))return nullptr;
        path=shortcutExe(file);raw=center::hashFile(file);
        if(raw.empty())return nullptr;
    }else{
        wchar_t value[4096]{};DWORD size=sizeof(value);
        if(RegGetValueW(HKEY_CURRENT_USER,runKey,name.c_str(),RRF_RT_REG_SZ,nullptr,value,&size))return nullptr;
        raw=value;path=executableOf(raw);
        if(raw!=path&&raw!=quotedArg(path))return nullptr;
    }
    if(!userApp(path))return nullptr;
    return {{"name",utf(name)},{"link",link},{"path",utf(path)},{"raw",utf(raw)}};
}
bool moveNative(const J& original,bool restore){
    auto name=wide(original.at("name"));bool link=original.at("link");
    if(!simpleName(name)||(!restore&&snapshotOf(name,link)!=original))return false;
    auto raw=wide(original.at("raw"));
    if(link){
        auto a=shortcutPath(name,false),b=shortcutPath(name,true);
        if(!center::localPath(a)||!center::localPath(b))return false;
        if(!restore)std::filesystem::create_directories(std::filesystem::path(b).parent_path());
        if(restore&&center::hashFile(b)!=raw)return false;
        return MoveFileW((restore?b:a).c_str(),(restore?a:b).c_str())!=FALSE;
    }
    if(!restore)return RegDeleteKeyValueW(HKEY_CURRENT_USER,runKey,name.c_str())==ERROR_SUCCESS;
    DWORD size{};
    if(RegGetValueW(HKEY_CURRENT_USER,runKey,name.c_str(),RRF_RT_ANY,nullptr,nullptr,&size)!=ERROR_FILE_NOT_FOUND)return false;
    return RegSetKeyValueW(HKEY_CURRENT_USER,runKey,name.c_str(),REG_SZ,raw.c_str(),DWORD((raw.size()+1)*2))==ERROR_SUCCESS;
}
bool editableTask(ITaskDefinition* def,ComPtr<ILogonTrigger>& trigger){
    ComPtr<IPrincipal> who;ComPtr<ITriggerCollection> triggers;ComPtr<ITrigger> first;
    TASK_LOGON_TYPE login{};TASK_RUNLEVEL_TYPE level{};long count{};_bstr_t account;
    if(!def||FAILED(def->get_Principal(&who))||FAILED(who->get_LogonType(&login))||login!=TASK_LOGON_INTERACTIVE_TOKEN||
       FAILED(who->get_RunLevel(&level))||level!=TASK_RUNLEVEL_LUA||FAILED(who->get_UserId(account.GetAddress()))||!account.length()||
       FAILED(def->get_Triggers(&triggers))||FAILED(triggers->get_Count(&count))||count!=1||
       FAILED(triggers->get_Item(1,&first))||FAILED(first.As(&trigger)))return false;
    auto me=userSid();if(me.empty())return false;
    if(!_wcsicmp(account.GetBSTR(),me.c_str()))return true;
    alignas(TOKEN_USER) BYTE bytes[SECURITY_MAX_SID_SIZE]{};wchar_t domain[256]{};
    DWORD size=sizeof(bytes),len=256;SID_NAME_USE use{};
    if(!LookupAccountNameW(nullptr,account.GetBSTR(),bytes,&size,domain,&len,&use))return false;
    PWSTR sid{};if(!ConvertSidToStringSidW(bytes,&sid))return false;
    bool same=me==sid;LocalFree(sid);return same;
}
J sources(const J& managed){
    auto list=appCatalog(true,managed);Apartment apt;
    auto saved=load(undoKey,J::array());
    for(auto& row:list["external"]){
        bool link=row.at("source")=="Startup"||row.at("source")=="Common startup";
        bool mine=row.at("source")=="Startup"||row.at("source")=="HKCU · Run";
        auto name=wide(row.at("name"));
        auto keyName=link?wide(row.at("file")):name;
        auto src=row.at("source").get<string>();
        row["reason"]="path";
        auto approval=readApproval(mine?HKEY_CURRENT_USER:HKEY_LOCAL_MACHINE,keyName,link,row.at("source")=="HKLM · Run32");
        if(!mine){
            auto personal=readApproval(HKEY_CURRENT_USER,keyName,link,row.at("source")=="HKLM · Run32");
            if(personal.state!=Approval::State::Default){approval=personal;row["reason"]="override";}
        }
        if(approval.known())row["on"]=approval.on();
        row["default"]=approval.state==Approval::State::Default;
        if(guarded(name)||guarded(wide(row.value("exe","")))){row["reason"]="protected";continue;}
        if(!approval.writable()){row["reason"]="format";continue;}
        if(row["reason"]=="override")continue;
        if(link&&keyName!=name+L".lnk"){row["reason"]="format";continue;}
        if(link&&mine){
            auto missing=missingLink(name);
            if(!missing.empty()){row["missing"]=utf(missing);row["reason"]="missing";continue;}
        }
        if(link&&!mine){
            auto shared=commonLink(name);
            if(!shared.empty()){
                row["adminToggle"]=true;row["shared"]=true;row["target"]=utf(shared);
                annotate(row,saved,src,name,shared);
            }
            continue;
        }
        if(!mine&&!link&&approval.writable()&&(row.at("source")=="HKLM · Run"||row.at("source")=="HKLM · Run32")){
            auto path=machineApp(name,row.at("source")=="HKLM · Run32");
            if(!path.empty()){row["adminToggle"]=true;row["target"]=utf(path);annotate(row,saved,src,name,path);}
        }
        if(!mine||!approval.writable()||(link&&_wcsicmp(keyName.c_str(),(name+L".lnk").c_str())))continue;
        auto path=nativeTarget(name,link);
        if(!mayToggle(name,path))continue;
        row["target"]=utf(path);row["canToggle"]=true;annotate(row,saved,src,name,path);
        if(approval.on()&&!snapshotOf(name,link).is_null())row["editable"]=true;
    }
    J entries=J::array();
    auto svc=scheduler();ComPtr<ITaskFolder> folder;ComPtr<IRegisteredTaskCollection> tasks;
    if(svc&&SUCCEEDED(svc->GetFolder(_bstr_t(L"\\"),&folder))&&SUCCEEDED(folder->GetTasks(0,&tasks))){
        long n{};tasks->get_Count(&n);
        for(long i=1;i<=n;i++){
            ComPtr<IRegisteredTask> task;ComPtr<ITaskDefinition> def;ComPtr<ITriggerCollection> triggers;
            _bstr_t title;VARIANT_BOOL on{};
            if(FAILED(tasks->get_Item(_variant_t(i),&task))||FAILED(task->get_Name(title.GetAddress()))||!title.length()||
               FAILED(task->get_Enabled(&on))||FAILED(task->get_Definition(&def))||FAILED(def->get_Triggers(&triggers)))continue;
            long count{};triggers->get_Count(&count);
            for(long k=1;k<=count;k++){
                ComPtr<ITrigger> trigger;TASK_TRIGGER_TYPE2 type{};
                if(SUCCEEDED(triggers->get_Item(k,&trigger))&&SUCCEEDED(trigger->get_Type(&type))&&(type==TASK_TRIGGER_LOGON||type==TASK_TRIGGER_BOOT)){
                    ComPtr<ILogonTrigger> logon;_bstr_t delay;
                    bool editable=editableTask(def.Get(),logon);
                    if(editable)logon->get_Delay(delay.GetAddress());
                    ComPtr<IActionCollection> actions;ComPtr<IAction> action;ComPtr<IExecAction> exec;_bstr_t binary;
                    string png;
                    if(SUCCEEDED(def->get_Actions(&actions))&&SUCCEEDED(actions->get_Item(1,&action))&&SUCCEEDED(action.As(&exec))&&
                       SUCCEEDED(exec->get_Path(binary.GetAddress()))&&binary.length()){
                        auto path=executableOf(binary.GetBSTR());
                        if(!path.empty())png=appIcon(path);
                    }
                    entries.push_back({{"png",png},{"name",utf(title.GetBSTR())},{"on",on==VARIANT_TRUE},{"editable",editable},
                        {"delay",delay.length()?utf(delay.GetBSTR()):""},{"boot",type==TASK_TRIGGER_BOOT},{"triggers",count}});
                    auto& row=entries.back();
                    auto name=wstring(title.GetBSTR());
                    if(!editable&&simpleName(name)){
                        auto taskData=existingTask(name);
                        if(!taskData.revision.empty()){
                            row["revision"]=utf(taskData.revision);
                            row["image"]=utf(taskData.image);
                            annotate(row,saved,"Task",name,taskData.image);
                        }
                    }else if(editable)annotate(row,saved,"Task",name,name);
                    break;
                }
            }
        }
    }
    list["tasks"]=entries;
    return list;
}
void refresh(){
    if(startupJob.valid())return;
    auto withIcons=startup;
    for(auto& row:steps)if(row.value("kind","")=="app")withIcons.push_back({{"path",row.at("name")}});
    startupJob=std::async(std::launch::async,sources,withIcons);
}
J migration(const string& kind,const string& name,const string& machine,const string& origin){
    return {{"kind",kind},{"name",name},{"machine",machine},{"args",""},{"delay",3},{"on",true},{"skip",false},
        {"timeout",90},{"gate","ready"},{"limit",50},{"origin",origin}};
}
bool saveParked(const J& list){
    if(load(parkedKey,J::array())!=parked)return false;
    storeText(parkedKey,dump(list));if(load(parkedKey,J::array())!=list)return false;
    parked=list;return true;
}
// Pass static resource text as one literal argv element, never through a command shell.
wstring hookProgram(int id=102){
    auto module=GetModuleHandleW(nullptr);auto resource=FindResourceW(module,MAKEINTRESOURCEW(id),RT_RCDATA);
    auto bytes=LockResource(LoadResource(module,resource));require(bytes!=nullptr);
    auto code=wide(string(static_cast<const char*>(bytes),SizeofResource(module,resource)));
    wstring quoted=L"\"";size_t slashes=0;
    for(auto c:code){
        if(c==L'\\'){++slashes;continue;}
        quoted.append(c==L'"'?2*slashes+1:slashes,L'\\');slashes=0;quoted+=c;
    }
    quoted.append(2*slashes,L'\\');
    return quoted+L"\"";
}
bool hook(const wstring& machine,bool boot,const wstring& script,const wstring& period){
    if(!bootName(machine)||!runningNow(machine))return false;
    auto args=prefix(machine,boot)+L"python3 -I -c "+hookProgram()+(boot?L" boot ":L" cron ")+
        (script.empty()?L"-":quotedArg(script))+L" "+quotedArg(period);
    return capture(systemFile(L"wsl.exe"),args,true,true,25000).has_value();
}
void applyHook(const J& j){
    auto m=wide(j.at("machine")),script=wide(j.at("path")),period=wide(j.at("period"));bool boot=j.at("boot");
    require(controllable(m)&&isUp(m)&&!runtimes.at(m).paused()&&bootName(m));
    require(script.empty()||(script.size()<=300&&script.starts_with(L"/")&&script.find(L"..")==wstring::npos&&
        (!boot||script.starts_with(L"/usr/local/sbin/"))&&
        script.find_first_not_of(L"/abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.")==wstring::npos));
    require(period==L"@reboot"||period==L"@daily"||period==L"@hourly"||period==L"@weekly");
    if(!approve(m+(boot?L" · /etc/wsl.conf · Linux root":L" · crontab · "+period)+L"\n"+
       (script.empty()?tr(L"Remove the Pulse entry?",L"Удалить запись Pulse?"):L"/bin/sh "+script)))return;
    jobName=m;
    job=std::async(std::launch::async,[m,boot,script,period,ru=russian](){
        try{
            if(hook(m,boot,script,period)){
                storeText((boot?L"BootScript/":L"CronScript/")+m,script);
                if(!boot)storeText(L"CronPeriod/"+m,period);
                return wstring(ru?L"Запись сохранена":L"Hook saved");
            }
        }catch(...){}
        return wstring(ru?L"Не удалось изменить запись. Проверьте Python 3, права, существующие команды и файл.":L"Hook failed. Check Python 3, permissions, existing commands and path.");
    });
}
void nativeWrite(const J& j){
    auto path=wide(j.at("path")),name=wide(j.at("name")),prev=wide(j.at("previous"));
    bool link=j.at("link");
    require(simpleName(name)&&userApp(path)&&name!=L"WSL Pulse"&&name!=L"WslPulse");
    auto value=quotedArg(path);
    require(value.size()<260);
    for(auto& step:steps)if(step["kind"]=="app")require(!sameWindowsPath(path,wide(step.at("name"))));
    for(auto& app:startup)if(app.at("on")==true)require(!sameWindowsPath(path,wide(app.at("path"))));
    for(auto& row:parked)require(row["id"]!=string(link?"Startup/":"Run/")+utf(name));
    J snap;
    if(!prev.empty()){
        snap=snapshotOf(name,link);
        if(link&&missingLink(name)==prev){
            auto hash=center::hashFile(shortcutPath(name,false));require(!hash.empty());
            snap={{"broken",utf(hash)},{"path",utf(prev)}};
        }
        require(!snap.is_null()&&snap.at("path")==utf(prev));
    }
    if(!approve((link?L"Startup · ":L"HKCU · Run · ")+name+L"\n"+prev+L"\n→ "+path))return;
    if(link){
        auto file=shortcutPath(name,false);require(center::localPath(file));
        if(prev.empty())require(!std::filesystem::exists(file));
        else if(snap.contains("broken"))require(missingLink(name)==prev&&snap.at("broken")==utf(center::hashFile(file)));
        else require(snapshotOf(name,true)==snap);
        ComPtr<IShellLinkW> shortcut;ComPtr<IPersistFile> persist;
        require(SUCCEEDED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&shortcut)))&&SUCCEEDED(shortcut.As(&persist)));
        if(!prev.empty())require(SUCCEEDED(persist->Load(file.c_str(),STGM_READ)));
        require(SUCCEEDED(shortcut->SetPath(path.c_str()))&&SUCCEEDED(shortcut->SetWorkingDirectory(std::filesystem::path(path).parent_path().c_str())));
        if(prev.empty())require(SUCCEEDED(persist->Save(file.c_str(),TRUE)));
        else{
            auto alternate=file+L".pulse-edit.lnk";require(!std::filesystem::exists(alternate));
            require(SUCCEEDED(persist->Save(alternate.c_str(),TRUE)));
            auto backup=shortcutPath(name,true)+L".before-edit";
            require(center::localPath(backup));
            std::filesystem::create_directories(std::filesystem::path(backup).parent_path());
            if(!ReplaceFileW(file.c_str(),alternate.c_str(),backup.c_str(),0,nullptr,nullptr)){DeleteFileW(alternate.c_str());require(false);}
        }
    }else{
        DWORD bytes{};
        if(prev.empty())require(RegGetValueW(HKEY_CURRENT_USER,runKey,name.c_str(),RRF_RT_ANY,nullptr,nullptr,&bytes)==ERROR_FILE_NOT_FOUND);
        else require(snapshotOf(name,false)==snap);
        require(!RegSetKeyValueW(HKEY_CURRENT_USER,runKey,name.c_str(),REG_SZ,value.c_str(),DWORD((value.size()+1)*2)));
    }
    refresh();
}
void change(const J& j){
    auto op=j.at("op").get<string>();
    if(op=="stop"){cancelled=true;return;}
    if(op=="pause"||op=="resume"||op=="step"){
        require(running&&custom()&&!cancelled);
        auto now=GetTickCount64();
        if(op=="pause"&&!graphOps::paused){graphOps::paused=true;graphOps::pauseStart=now;}
        if((op=="resume"||op=="step")&&graphOps::paused){
            singleStep=op=="step";
            auto delta=now-graphOps::pauseStart;
            dueAt+=delta;deadline+=delta;checkAt+=delta;
            for(auto& frame:stackPath)frame.expires+=delta;
            graphOps::paused=false;
        }
        sync();return;
    }
    if(running||job.valid()||center::task.valid()||((op=="approval"||op=="native"||op=="disable"||op=="transfer"||op=="restore"||op=="task")&&startupJob.valid())||busyRuntime()||operation.valid())return notice(tr(L"Busy",L"Занято"));
    if(op=="save"){save(j);return;}
    if(op=="hook"){applyHook(j);return;}
    if(op=="native"){nativeWrite(j);return;}
    if(op=="archiveLink"){
        auto name=wide(j.at("name"));auto target=missingLink(name);
        require(!target.empty()&&j.at("target")==utf(target)&&parked.size()<64);
        auto file=shortcutPath(name,false),dest=shortcutPath(name,true);
        require(center::localPath(dest)&&!std::filesystem::exists(dest));
        auto hash=center::hashFile(file);require(!hash.empty());
        if(!approve(tr(L"Move broken shortcut to backup?",L"Переместить повреждённый ярлык в резервные копии?")+wstring(L"\n")+file+L"\n"+target))return;
        auto stash=parked;
        stash.push_back({{"id","Startup/"+utf(name)},{"original",{{"name",utf(name)},{"link",true},{"path",utf(target)},{"raw",utf(hash)}}}});
        std::filesystem::create_directories(std::filesystem::path(dest).parent_path());
        require(missingLink(name)==target&&saveParked(stash));
        auto old=stash;old.erase(old.end()-1);
        if(!MoveFileW(file.c_str(),dest.c_str())){saveParked(old);require(false);}
        record(L"Windows",name+L" · backup");refresh();return;
    }
    if(op=="approval"){
        auto name=wide(j.at("name")),path=wide(j.at("target"));bool link=j.at("link"),enable=j.at("enable");
        require(mayToggle(name,path)&&sameWindowsPath(nativeTarget(name,link),path));
        if(!approve((enable?tr(L"Enable at Windows sign-in?",L"Включить при входе в Windows?"):tr(L"Disable at Windows sign-in?",L"Отключить при входе в Windows?"))+wstring(L"\n")+name+L"\n"+path))return;
        checkpoint(link?"Startup":"HKCU · Run",name,!enable,path);
        require(writeApproval(name,link,path,enable));
        record(L"Windows",tr(L"Startup updated",L"Автозапуск обновлён"));refresh();return;
    }
    if(op=="start"){
        if(steps!=j.at("old")||steps.empty())return;
        wstring details;
        for(auto& step:steps)if(step.at("on")==true)details+=L"\n"+wide(step.at("machine"))+L" · "+wide(step.at("name"))+L" "+wide(step.at("args"));
        if(approve(tr(L"Run saved steps now?",L"Выполнить сохранённые шаги сейчас?")+details))start(GetTickCount64());
        return;
    }
    if(op=="transfer"||op=="disable"){
        auto name=wide(j.at("name"));bool link=j.at("link");
        auto snap=snapshotOf(name,link);require(!snap.is_null()&&snap.at("path")==j.at("target")&&parked.size()<64);
        auto id=string(link?"Startup/":"Run/")+utf(name);
        auto next=steps,stash=parked;
        for(auto& x:stash)require(x["id"]!=id);
        if(op=="transfer"){
            LoginLink login;require(login.state==LinkState::Owned);
            auto step=migration("app",snap["path"],"",id);require(valid(step)&&!contains(next,step)&&next.size()<64);
            for(auto& x:startup)if(x.at("on")==true)require(!sameWindowsPath(wide(x.at("path")),wide(snap["path"])));
            next.push_back(step);
        }
        if(!approve((op=="transfer"?tr(L"Transfer to Pulse?",L"Передать в Pulse?"):tr(L"Disable startup?",L"Отключить автозапуск?"))+wstring(L"\n")+name+L"\n"+wide(snap["path"])))return;
        auto old=parked;
        stash.push_back({{"id",id},{"original",snap}});
        require(saveParked(stash));
        if(!moveNative(snap,false)){saveParked(old);require(false);}
        if(!write(next)){
            if(moveNative(snap,true))saveParked(old);
            require(false);
        }
        refresh();
    }else if(op=="restore"){
        auto id=j.at("id").get<string>();auto stash=parked,next=steps;
        auto it=std::find_if(stash.begin(),stash.end(),[&](auto& x){return x["id"]==id;});
        require(it!=stash.end());auto snap=it->at("original");stash.erase(it);
        if(!approve(tr(L"Restore original Windows startup?",L"Вернуть в штатный запуск Windows?")+wstring(L"\n")+wide(id)))return;
        next.erase(std::remove_if(next.begin(),next.end(),[&](auto& x){return x["origin"]==id;}),next.end());
        auto old=steps;require(write(next));
        if(!moveNative(snap,true)){write(old);require(false);}
        require(saveParked(stash));refresh();
    }else if(op=="unit"){
        auto m=wide(j.at("machine"));auto unitPlan=service(j);
        require(controllable(m)&&isUp(m)&&unitPlan.size()==1&&!runtimes.at(m).paused());
        auto u=unitPlan.front().unit;
        auto id=utf(u.id());require(unitCatalog[m].contains(id)&&!u.name.starts_with(L"systemd-")&&!u.name.starts_with(L"dbus"));
        bool enable=j.at("enable"),transfer=j.value("transfer",false);
        auto token="systemd/"+utf(m)+"/"+id;
        auto next=steps;
        if(transfer){
            LoginLink login;require(login.state==LinkState::Owned);
            auto step=migration("unit",id,utf(m),token);
            require(!enable&&u.user&&valid(step)&&!contains(next,step)&&next.size()<64);
            for(auto& p:runtimes.at(m).config.services)require(p.unit.id()!=u.id());
            next.push_back(step);
        }
        if(enable)next.erase(std::remove_if(next.begin(),next.end(),[&](auto& x){return x["origin"]==token;}),next.end());
        if(!approve((transfer?tr(L"Transfer user unit to Pulse?",L"Передать пользовательский юнит в Pulse?"):enable?L"systemctl enable":L"systemctl disable")+wstring(L"\n")+m+L" · "+u.id()+(u.user?L"":L"\nLinux root")))return;
        auto cmd=prefix(m,!u.user)+L"systemctl "+(u.user?L"--user ":L"--system ")+L"--no-ask-password ";
        auto apply=[&](bool on){return runningNow(m)&&capture(systemFile(L"wsl.exe"),cmd+(on?L"enable":L"disable")+L" -- "+u.name,true,true,15000).has_value();};
        auto fresh=discover(m);
        require(std::any_of(fresh.units.begin(),fresh.units.end(),[&](auto& x){return x.id()==u.id()&&x.startup==(enable?L"disabled":L"enabled");}));
        require(apply(enable));
        if(next!=steps&&!write(next)){apply(!enable);require(false);}
        nextLinux=nextInfo=0;
    }else if(op=="service"){
        auto name=wide(j.at("name"));int mode=j.at("mode");bool deferred=j.value("delayed",false);
        require((mode==2||mode==3)&&winState(utf(name))>=0);
        if(!approve(name+L"\n"+(deferred?tr(L"Delayed automatic start?",L"Отложенный запуск?"):mode==2?tr(L"Automatic startup?",L"Автоматический запуск?"):tr(L"Manual startup?",L"Ручной запуск?"))))return;
        ServiceHandle manager{OpenSCManagerW(nullptr,nullptr,SC_MANAGER_CONNECT)};
        ServiceHandle svc{manager.h?OpenServiceW(manager.h,name.c_str(),SERVICE_CHANGE_CONFIG|SERVICE_QUERY_CONFIG):nullptr};
        if(!svc.h)return notice(tr(L"Access denied",L"Нет доступа"));
        std::vector<BYTE> buffer(8192);DWORD bytes{};auto configPtr=reinterpret_cast<LPQUERY_SERVICE_CONFIGW>(buffer.data());
        require(QueryServiceConfigW(svc.h,configPtr,DWORD(buffer.size()),&bytes)&&
                (configPtr->dwServiceType&SERVICE_WIN32)&&configPtr->dwStartType==j.at("old")&&
                (configPtr->dwStartType==2||configPtr->dwStartType==3)&&userApp(executableOf(configPtr->lpBinaryPathName)));
        require(ChangeServiceConfigW(svc.h,SERVICE_NO_CHANGE,mode,SERVICE_NO_CHANGE,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr)!=FALSE);
        if(mode==2){
            SERVICE_DELAYED_AUTO_START_INFO delayed{deferred?TRUE:FALSE};
            if(!ChangeServiceConfig2W(svc.h,SERVICE_CONFIG_DELAYED_AUTO_START_INFO,&delayed)){
                ChangeServiceConfigW(svc.h,SERVICE_NO_CHANGE,configPtr->dwStartType,SERVICE_NO_CHANGE,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr);
                require(false);
            }
        }
        nextScm=0;
    }else if(op=="task"){
        auto name=wide(j.at("name"));bool enable=j.at("enable");
        require(simpleName(name));auto lower=name;CharLowerBuffW(lower.data(),DWORD(lower.size()));require(lower.find(L"wsl")==wstring::npos);
        auto svc=scheduler();ComPtr<ITaskFolder> folder;ComPtr<IRegisteredTask> entry;ComPtr<ITaskDefinition> def;
        ComPtr<IPrincipal> who;TASK_LOGON_TYPE login{};TASK_RUNLEVEL_TYPE level{};VARIANT_BOOL on{};
        require(svc&&SUCCEEDED(svc->GetFolder(_bstr_t(L"\\"),&folder))&&SUCCEEDED(folder->GetTask(_bstr_t(name.c_str()),&entry))&&
            SUCCEEDED(entry->get_Enabled(&on))&&(j.contains("delay")||(on==VARIANT_TRUE)!=enable)&&SUCCEEDED(entry->get_Definition(&def))&&
            SUCCEEDED(def->get_Principal(&who))&&SUCCEEDED(who->get_LogonType(&login))&&login==TASK_LOGON_INTERACTIVE_TOKEN&&
            SUCCEEDED(who->get_RunLevel(&level))&&level==TASK_RUNLEVEL_LUA);
        ComPtr<ILogonTrigger> logon;require(editableTask(def.Get(),logon));
        if(j.contains("delay")){
            int delay=j.at("delay");require(delay>=0&&delay<=3600);
            _bstr_t previous;require(SUCCEEDED(logon->get_Delay(previous.GetAddress())));
            require((previous.length()?utf(previous.GetBSTR()):"")==j.at("old").get<string>());
            if(!approve(name+tr(L"\nLogon delay, sec · ",L"\nЗадержка при входе, сек · ")+to_wstring(delay)))return;
            require(SUCCEEDED(logon->put_Delay(_bstr_t((L"PT"+to_wstring(delay)+L"S").c_str()))));
            ComPtr<IRegisteredTask> updated;
            require(SUCCEEDED(folder->RegisterTaskDefinition(_bstr_t(name.c_str()),def.Get(),
                TASK_UPDATE|TASK_IGNORE_REGISTRATION_TRIGGERS|TASK_DONT_ADD_PRINCIPAL_ACE,
                _variant_t(),_variant_t(),TASK_LOGON_INTERACTIVE_TOKEN,_variant_t(),&updated)));
            refresh();scanScheduler();return;
        }
        if(!approve(name+L"\n"+(enable?tr(L"Enable task?",L"Включить задачу?"):tr(L"Disable task?",L"Отключить задачу?"))))return;
        checkpoint("Task",name,!enable,name);
        require(SUCCEEDED(entry->put_Enabled(enable?VARIANT_TRUE:VARIANT_FALSE)));refresh();scanScheduler();
    }else require(false);
    record(L"Pulse",tr(L"Startup updated",L"Автозапуск обновлён"));
}
}
