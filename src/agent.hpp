// Local, opt-in JSON-RPC endpoint. The only write operation queues a draft for review.
namespace agent {
using center::require;
constexpr auto accessKey=L"AgentAccess.v1",boxKey=L"AgentDraft.v1",lastKey=L"AgentLast.v1";
int accessLevel(){
    if(IsUserAnAdmin())return 0;
    auto v=setting(accessKey,0);
    return v<=2?int(v):0;
}
struct Guard {
    Handle mutex{CreateMutexW(nullptr,FALSE,L"Local\\WSLPulseDraft-v1")};
    Guard(){
        require(mutex.value!=nullptr);
        auto result=WaitForSingleObject(mutex.value,1000);
        require(result==WAIT_OBJECT_0||result==WAIT_ABANDONED);
    }
    ~Guard(){ReleaseMutex(mutex.value);}
};
string stamp(){return modes::token("v",J::array({utf(stored(modes::storage)),utf(stored(ruleKey)),utf(stored(flow::seqKey))}));}
J description(){
    auto cfg=modes::defaults();auto list=load(ruleKey,J::array());
    J result={{"revision",stamp()},{"profileIndex",cfg["active"]},{"profiles",J::array()},{"rules",J::array()},
        {"queue",J::array()},{"draftPending",!stored(boxKey).empty()}};
    // Read the latest state even if the stdio process predates a UI change.
    auto currentCfg=load(modes::storage,modes::defaults());
    if(modes::valid(currentCfg))cfg=currentCfg;
    result["profileIndex"]=cfg["active"];
    for(auto& p:cfg["profiles"]){
        auto index=result["profiles"].size();
        result["profiles"].push_back({{"index",index},{"preset",index<6?modes::defaults()["profiles"][index]["name"]:J(nullptr)},
            {"budget",p["budget"]},{"skipApps",p["apps"]},{"skipOptional",p["optional"]}});
    }
    if(list.is_array())for(size_t i=0;i<list.size();++i){
        auto& r=list[i];if(!validRule(r))continue;
        bool editable=!r.contains("graph")&&r.value("windows",false)&&r["a"]==2&&r["next"]==-1;
        result["rules"].push_back({{"index",i},{"trigger",r.at("t")},{"action",r.at("a")},{"enabled",r.at("on")},
            {"workflow",r.contains("graph")},{"editable",editable},{"route",flow::routeKey(r)},
            {"folderDepth",r.contains("folders")?r.at("folders").size():0},
            {"context",r.contains("canvasHost")?(r.at("canvasHost")==""?"windows":"wsl"):
                       (r.value("windows",false)?"windows":"wsl")}});
    }
    result["canvas"]={{"schema",2},{"maxGraphDepth",4},{"maxNodes",20},{"maxLoops",10},{"maxParallel",4},{"maxFolderDepth",4},{"manualTrigger",7},{"contextStartsWorkflow",false}};
    auto queueConfig=load(flow::seqKey,J::array());
    if(library::validSequence(queueConfig))for(auto& x:queueConfig)
        result["queue"].push_back({{"kind",x.at("kind")},{"on",x.at("on")},{"delay",x.at("delay")},{"gate",x.at("gate")}});
    MEMORYSTATUSEX mem{sizeof(mem)};
    if(GlobalMemoryStatusEx(&mem)){result["memoryPercent"]=mem.dwMemoryLoad;result["availableMiB"]=mem.ullAvailPhys/1048576;}
    return result;
}
J tools(int level){
    J result=J::array();
    auto add=[&](string name,string desc,J props,J keys){
        result.push_back({{"name",name},{"description",desc},{"inputSchema",{{"type","object"},{"properties",props},
            {"required",keys},{"additionalProperties",false}}}});
    };
    add("pulse_summary","Read local memory, saved profiles, automation codes and ordered startup gates. No paths or arguments.",J::object(),J::array());
    if(level==2){
        J text={{"type","string"}},flag={{"type","boolean"}},number={{"type","integer"}};
        J common={{"revision",text},{"requestId",text},{"name",text},{"index",number}};
        J keys=J::array({"revision","requestId","name"});
        auto p=common;p["budgetMiB"]=number;p["skipApps"]=flag;p["skipOptional"]=flag;
        add("pulse_propose_profile","Draft a profile. Omit index to create. Use summary revision and a unique requestId. Budget 0..65536 MiB. Requires local review.",p,keys);
        p=common;p["trigger"]={{"type","string"},{"enum",J::array({"login","daily","memory","resume"})}};
        p["time"]=text;p["threshold"]=number;keys.push_back("trigger");
        add("pulse_propose_rule","Draft a Windows notification or change timing of an existing notification. Daily uses HH:MM, memory uses threshold percent. Requires review.",p,keys);
        p=common;p.erase("index");p["kind"]={{"type","string"},{"enum",J::array({"note","wait"})}};
        p["gate"]=text;p["delay"]=number;p["limit"]=number;p["timeout"]=number;
        add("pulse_propose_component","Draft a wait or notification for the workflow editor. Optional gate ready/time/net/cpu/ram/port, limit, delay and timeout in seconds. Requires review.",p,J::array({"revision","requestId","name","kind"}));
        auto wf=common;
        wf["trigger"]={{"type","string"},{"enum",J::array({"login","daily","memory","resume","app","manual"})}};
        wf["folders"]={{"type","array"},{"maxItems",4},{"items",{{"type","string"},{"maxLength",48}}},
                       {"description","Visual group path inside the host. Does not change the trigger."}};
        wf["canvasHost"]={{"type","string"},{"description","Visual WSL context only. Empty for Windows."}};
        wf["time"]=text;wf["threshold"]=number;wf["triggerApp"]=text;wf["startAt"]=number;
        J node={{"kind",{{"type","string"},{"enum",J::array({"note","wait","distro","unit","service","probe","compare","logic","branch","log","sub","repeat","parallel"})}}},
            {"name",text},{"machine",text},{"gate",{{"type","string"},{"enum",J::array({"time","ready","net","cpu","ram","port"})}}},
            {"limit",number},{"delay",number},{"timeout",number},{"okTo",number},{"failTo",number}};
        for(auto keyName:{"sensor","subject","arg","arg2","op","out"})node[keyName]=text;
        node["sensor"]["enum"]=J::array({"number","bool","cpu","memory","free","vm","disk","battery","ac","hour","online","tcp","serviceUp","appUp","distroUp","unitUp","wslFree","uptime"});
        node["value"]={{"type",J::array({"integer","boolean"})}};node["format"]=flag;
        node["loops"]=number;node["interval"]=number;
        J partSchema={{"type","object"},{"properties",{{"name",text},{"startAt",number},{"steps",{{"type","array"},{"items",{{"type","object"}}},{"minItems",1},{"maxItems",20}}}}},
            {"required",J::array({"name","startAt","steps"})},{"additionalProperties",false}};
        node["parts"]={{"type","array"},{"items",{{"oneOf",J::array({number,partSchema})}}},{"minItems",1},{"maxItems",4}};
        wf["steps"]={{"type","array"},{"minItems",1},{"maxItems",20},{"items",{{"type","object"},
            {"properties",node},{"required",J::array({"name","kind","okTo"})},{"additionalProperties",false}}}};
        add("pulse_propose_workflow","Draft a disabled workflow for local review. Zero-based startAt and okTo (-1 ends). Omit failTo to stop on error. All steps reachable, no cycles. Daily needs time HH:MM, memory threshold 1..100, app triggerApp. Distro requires machine=name, unit requires machine. No shell, paths or arguments. Delay 0..3600, timeout 1..3600 seconds. Gate limit is CPU %, free MiB or TCP port. Probe writes out. Compare arg with integer value using op ge/gt/le/lt/eq/ne into out. Logic and/or/not takes arg, arg2 and writes out. Branch tests boolean arg. Format true expands {id} in note/log. Parts are inline {name,startAt,steps} objects or saved check indices for sub, repeat (loops 1..10, interval seconds) or parallel (2..4). Only sub supports nested groups and host actions. Maximum depth 4. Optional index proposes a replacement.",wf,J::array({"revision","requestId","name","trigger","startAt","steps"}));
        add("pulse_inspect_workflow","Analyze a saved workflow by zero-based rule index. Returns structure without paths, names, message text or arguments.",{{"revision",text},{"index",number}},J::array({"revision","index"}));
        add("pulse_check_workflow","Check a proposed workflow without saving or executing. Same input as pulse_propose_workflow. Returns redacted topology and typed outputs.",wf,J::array({"revision","requestId","name","trigger","startAt","steps"}));
        J change={{"index",number},{"branch",number}};
        J edit={{"revision",text},{"requestId",text},{"index",number},{"copyAs",text},
            {"folders",wf.at("folders")},{"canvasHost",text},{"beforeQueue",flag},
            {"trigger",{{"type","string"},{"enum",J::array({"login","manual"})}}},
            {"path",{{"type","array"},{"maxItems",4},{"items",{{"type","object"},{"properties",change},{"required",J::array({"index","branch"})},{"additionalProperties",false}}}}},
            {"startAt",number},{"node",number},{"okTo",number},{"failTo",number},{"delay",number},{"timeout",number},{"on",flag}};
        add("pulse_revise_workflow","Draft a disabled copy or revision without reading private fields. Zero-based path of group indices and branches, then optional node to rewire, bypass or retime. failTo -1 clears failure. copyAs creates a copy. Optional folders, canvasHost, login/manual trigger and beforeQueue. Local review required.",edit,J::array({"revision","requestId","index"}));
    }
    return result;
}
J wiredCopy(const J& original){
    require(flow::validChain(original));
    auto wf=original;wf["on"]=true;
    if(wf.at("v")==1){
        wf["v"]=2;wf["startAt"]=0;
        int idx=0,n=int(wf.at("graph").size());
        for(auto& step:wf["graph"]){
            int next=++idx<n?idx:-1;
            step["okTo"]=step.at("on")==true&&step.value("finish",false)?-1:next;
            if(!step.contains("failTo")&&step.at("skip")==true&&next>=0)step["failTo"]=next;
            step.erase("finish");step["skip"]=false;
        }
    }
    wf.erase("board");
    return wf;
}
J topology(const J& wf){
    J outline=J::array();
    int idx=0;
    for(auto& e:wf.at("graph")){
        J info={{"index",idx++}};
        for(auto prop:{"kind","gate","okTo","failTo","on","delay","timeout","loops","interval"})
            if(e.contains(prop))info[prop]=e.at(prop);
        if(e.at("kind")=="probe")info["output"]=flow::graphOps::numeric(e.at("sensor"))?"integer":"boolean";
        if(flow::graphOps::group(e.at("kind"))){
            info["branches"]=e.at("parts").size();
            for(auto& child:e.at("parts"))info["parts"].push_back(topology(child));
        }
        outline.push_back(info);
    }
    return {{"startAt",wf.at("startAt")},{"steps",outline}};
}
J inspect(const J& args){
    require(args.size()==2&&args.at("revision")==stamp());
    auto list=load(ruleKey,J::array());
    require(list.is_array()&&modes::integer(args.at("index"),0,int(list.size())-1));
    auto& original=list.at(args.at("index").get<size_t>());
    auto wf=wiredCopy(original);
    auto result=topology(wf);
    result.update(J{{"trigger",wf.at("t")},{"enabled",original.at("on")},
        {"folderDepth",wf.contains("folders")?wf.at("folders").size():0},
        {"context",wf.value("canvasHost",wf.value("machine","")).empty()?"windows":"wsl"},
        {"connected",flow::validWires(wf)},{"canNest",flow::validPart(wf)},{"trace",J::array()}});
    // Registry records are untrusted. Export only numeric locations, durations and known statuses.
    auto route=flow::routeKey(original);
    auto runs=load(flow::runsKey,J::array());
    if(runs.is_array())for(auto& run:runs){
        if(!run.is_object()||run.value("id","")!=route||!run.contains("events")||!run.at("events").is_array())continue;
        J clean=J::array();
        for(auto& event:run.at("events")){
            if(!event.is_array()||event.size()!=3||!event[0].is_string()||!event[1].is_string()||!event[2].is_number_unsigned())continue;
            auto path=event[0].get<string>();
            if(path.size()<=24&&path.find_first_not_of("1234567890/")==string::npos&&flow::graphOps::oneOf(event[1],
                {"ok","yes","no","failed","disabled","profile","timeout","missing","invalid","paused","cancelled"})&&clean.size()<128)
                clean.push_back(event);
        }
        result["trace"]=clean;
    }
    return result;
}
J prepare(const string& kind,const J& args){
    if(kind=="pulse_revise_workflow"){
        require(args.is_object()&&args.dump().size()<=4096&&args.at("revision")==stamp()&&library::validName(args.at("requestId")));
        auto fields=tools(2).back().at("inputSchema").at("properties");
        for(auto& [keyName,v]:args.items()){
            auto t=fields.at(keyName).at("type");
            require(t=="array"?v.is_array():t=="integer"?v.is_number_integer():t=="boolean"?v.is_boolean():v.is_string());
        }
        auto list=load(ruleKey,J::array());require(list.is_array()&&modes::integer(args.at("index"),0,int(list.size())-1));
        int idx=args.at("index");
        auto draft=wiredCopy(list.at(idx));
        if(list.at(idx).contains("board"))draft["board"]=list.at(idx).at("board");
        if(args.contains("copyAs")){
            require(list.size()<64&&library::validName(args.at("copyAs")));
            draft["name"]=args.at("copyAs");draft.erase("canvasId");idx=-1;
        }
        for(auto prop:{"folders","canvasHost","beforeQueue"})if(args.contains(prop))draft[prop]=args.at(prop);
        if(args.contains("trigger")){
            auto t=args.at("trigger");require(t=="manual"||t=="login");
            draft["t"]=t=="manual"?7:0;draft["windows"]=true;draft["machine"]="";draft["c"]=0;
            if(t=="manual")draft.erase("beforeQueue");
        }
        require(!args.contains("beforeQueue")||draft.at("t")==0);
        auto* graph=&draft;
        if(args.contains("path")){
            require(args.at("path").size()<=4);
            for(auto& item:args.at("path")){
                require(item.size()==2&&modes::integer(item.at("index"),0,19)&&modes::integer(item.at("branch"),0,3));
                auto& node=graph->at("graph").at(item.at("index").get<size_t>());
                require(flow::graphOps::group(node.at("kind")));
                graph=&node.at("parts").at(item.at("branch").get<size_t>());
            }
        }
        if(args.contains("startAt"))(*graph)["startAt"]=args.at("startAt");
        for(auto prop:{"okTo","failTo","delay","timeout","on"})if(args.contains(prop)){
            require(modes::integer(args.at("node"),0,19));
            auto& target=graph->at("graph").at(args.at("node").get<size_t>());
            if(string(prop)=="failTo"&&args.at(prop)==-1)target.erase(prop);
            else target[prop]=args.at(prop);
        }
        require(flow::validChain(draft));draft["on"]=false;
        return {{"workflow",true},{"profile",false},{"index",idx},{"value",draft},{"id",args.at("requestId")}};
    }
    const bool component=kind=="pulse_propose_component";
    const bool workflow=kind=="pulse_propose_workflow";
    require(workflow||component||kind=="pulse_propose_rule"||kind=="pulse_propose_profile");
    const bool isProfile=kind=="pulse_propose_profile";
    require(args.is_object()&&args.dump().size()<=(workflow?16384u:2048u)&&args.at("revision")==stamp()&&
        library::validName(args.at("name"))&&library::validName(args.at("requestId")));
    auto schema=tools(2).at(workflow?4:component?3:isProfile?1:2).at("inputSchema").at("properties");
    for(auto& [keyName,v]:args.items()){
        require(schema.contains(keyName));auto type=schema.at(keyName).at("type");
        require(type=="array"?v.is_array():type=="integer"?v.is_number_integer():type=="boolean"?v.is_boolean():v.is_string());
    }
    if(workflow){
        auto list=load(ruleKey,J::array());require(list.is_array());
        if(args.contains("index"))require(modes::integer(args.at("index"),0,int(list.size())-1)&&
            flow::validChain(list.at(args.at("index").get<size_t>())));
        auto& draftSteps=args.at("steps");
        require(!draftSteps.empty()&&draftSteps.size()<=20);
        auto t=args.at("trigger");int trigger=t=="login"?0:t=="daily"?1:t=="memory"?3:t=="resume"?5:t=="app"?4:t=="manual"?7:-1;
        require(trigger>=0&&(trigger!=1||args.contains("time"))&&(trigger!=3||args.contains("threshold")));
        auto appName=args.value("triggerApp","");
        require(trigger!=4||(flow::textOK(appName)&&!appName.empty()));
        J wf={{"name",args.at("name")},{"windows",true},{"machine",""},{"unit",""},{"script",0},
              {"on",true},{"v",2},{"t",trigger},{"c",trigger==3?2:0},{"a",2},{"next",-1},
              {"triggerApp",appName},{"time",args.value("time","09:00")},{"limit",args.contains("threshold")?args.at("threshold"):J(85)},
              {"startAt",args.at("startAt")},{"graph",J::array()}};
        for(auto field:{"folders","canvasHost"}){
            if(args.contains(field))wf[field]=args.at(field);
            else if(args.contains("index")){
                const auto& prior=list.at(args.at("index").get<size_t>());
                if(prior.contains(field))wf[field]=prior.at(field);
            }
        }
        auto& allowed=schema.at("steps").at("items").at("properties");
        auto decode=[&](auto& self,const J& rows,int depth)->J{
        require(depth<=4&&rows.is_array()&&!rows.empty()&&rows.size()<=20);
        J graph=J::array();
        for(auto& row:rows){
            require(row.is_object());
            for(auto& [keyName,v]:row.items()){
                require(allowed.contains(keyName));
                auto& fieldType=allowed.at(keyName).at("type");
                require(keyName=="value"?v.is_number_integer()||v.is_boolean():fieldType=="array"?v.is_array():
                    fieldType=="boolean"?v.is_boolean():fieldType=="integer"?v.is_number_integer():v.is_string());
            }
            auto type=row.at("kind").get<string>();
            require(type=="note"||type=="wait"||type=="distro"||type=="unit"||type=="service"||flow::graphOps::operation(type));
            auto item=flow::migration(type,row.at("name"),row.value("machine",""),"");
            item["okTo"]=row.at("okTo");item["delay"]=0;item["gate"]="time";
            for(auto field:{"delay","gate","limit","timeout","failTo"})if(row.contains(field))item[field]=row.at(field);
            if(flow::graphOps::operation(type)){
                for(auto prop:{"sensor","subject","out","arg","arg2","op","value","loops","interval"})if(row.contains(prop))item[prop]=row.at(prop);
                if(type=="probe"&&row.at("sensor")=="appUp")require(row.contains("subject"));
            }
            if(row.contains("format"))item["format"]=row.at("format");
            if(flow::graphOps::group(type)){
                require(row.at("parts").size()<=4);item["parts"]=J::array();
                for(auto& ref:row.at("parts")){
                    if(ref.is_object()){
                        require(ref.size()==3&&library::validName(ref.at("name")));
                        auto nested=self(self,ref.at("steps"),depth+1);
                        item["parts"].push_back(J{{"name",ref.at("name")},{"v",2},{"on",true},{"startAt",ref.at("startAt")},{"graph",std::move(nested)}});
                        continue;
                    }
                    require(modes::integer(ref,0,int(list.size())-1));
                    auto part=wiredCopy(list.at(ref.get<size_t>()));require(flow::validPart(part));
                    item["parts"].push_back(part);
                }
            }
            graph.push_back(std::move(item));
        }
        return graph;
        };
        wf["graph"]=decode(decode,draftSteps,0);
        // Validate as enabled to reject unreachable actions, then return an inert draft.
        require(flow::validChain(wf));wf["on"]=false;
        return {{"workflow",true},{"profile",false},{"index",args.value("index",-1)},{"value",wf},{"id",args.at("requestId")}};
    }
    if(component){
        require(args.at("kind")=="note"||args.at("kind")=="wait");
        auto step=flow::migration(args.at("kind"),args.at("name"),"","");
        for(auto k:{"gate","delay","limit","timeout"})if(args.contains(k))step[k]=args.at(k);
        require(flow::valid(step));
        return {{"component",true},{"profile",false},{"index",-1},{"value",step},{"id",args.at("requestId")}};
    }
    auto cfg=load(modes::storage,modes::defaults());require(modes::valid(cfg));
    auto list=load(ruleKey,J::array());
    if(args.contains("index"))require(modes::integer(args.at("index"),isProfile?1:0,int(isProfile?cfg["profiles"].size():list.size())-1));
    int pos=args.value("index",-1);
    J candidate;
    if(isProfile){
        require(pos>=0||cfg["profiles"].size()<24);
        candidate=cfg["profiles"].at(pos<0?0:pos);
        if(pos<0||pos>=6)candidate["name"]=args.at("name");
        else require(candidate["name"]==args.at("name"));
        if(args.contains("budgetMiB"))candidate["budget"]=args.at("budgetMiB");
        if(args.contains("skipApps"))candidate["apps"]=args.at("skipApps");
        if(args.contains("skipOptional"))candidate["optional"]=args.at("skipOptional");
        if(pos<0)cfg["profiles"].push_back(candidate);else cfg["profiles"][pos]=candidate;
        require(modes::valid(cfg));
    }else{
        require(pos>=0||list.size()<64);
        if(pos>=0){
            auto& prev=list.at(pos);
            require(validRule(prev)&&!prev.contains("graph")&&prev.value("windows",false)&&prev["a"]==2&&prev["next"]==-1);
        }
        auto t=args.at("trigger");int trigger=t=="login"?0:t=="daily"?1:t=="memory"?3:t=="resume"?5:-1;
        require(trigger>=0&&(trigger!=1||args.contains("time"))&&(trigger!=3||args.contains("threshold")));
        candidate={{"windows",true},{"machine",""},{"name",args.at("name")},{"t",trigger},{"c",trigger==3?2:0},
            {"a",2},{"next",-1},{"unit",""},{"script",0},{"time",args.value("time","09:00")},{"on",pos>=0&&list[pos]["on"]==true},
            {"limit",args.contains("threshold")?args.at("threshold"):J(85)}};
        require(validRule(candidate));
    }
    return {{"profile",isProfile},{"index",pos},{"value",candidate},{"id",args.at("requestId")}};
}
J invoke(const string& name,const J& params,int level){
    require(level>0&&params.is_object());
    if(name=="pulse_summary"){require(params.empty());return description();}
    require(level==2);
    if(name=="pulse_inspect_workflow")return inspect(params);
    if(name=="pulse_check_workflow"){
        auto check=prepare("pulse_propose_workflow",params).at("value");
        auto result=topology(check);result["valid"]=true;result["queued"]=false;return result;
    }
    Guard lock;
    auto proposal=prepare(name,params);
    if(accessLevel()!=2||!stored(boxKey).empty()||stored(lastKey)==wide(proposal.at("id")))throw std::runtime_error("pending");
    auto payload=dump({{"name",name},{"params",params}});
    storeText(boxKey,payload);require(stored(boxKey)==payload);
    return {{"queued",true},{"applied",false},{"review","WSL Pulse > Settings > MCP"}};
}
struct Session{
    bool hello{},initializedClient{};
    J respond(const J& j){
        J id=j.is_object()&&j.contains("id")?j.at("id"):J(nullptr);
        auto error=[&](int code,string message)->J{return {{"jsonrpc","2.0"},{"id",id},{"error",{{"code",code},{"message",message}}}};};
        if(j.is_discarded())return error(-32700,"Parse error");
        if(!j.is_object()||!j.contains("method")||!j.at("method").is_string()||!j.contains("jsonrpc")||j.at("jsonrpc")!="2.0")
            return error(-32600,"Invalid request");
        string method=j.at("method");
        if(!j.contains("id")){
            if(hello&&method=="notifications/initialized")initializedClient=true;
            return nullptr;
        }
        if(!id.is_number_integer()&&!id.is_string())return error(-32600,"Invalid id");
        int level=accessLevel();if(!level)return error(-32001,"MCP disabled in WSL Pulse");
        J result=J::object();
        try{
            if(method=="initialize"&&!hello){
                string ver=j.at("params").at("protocolVersion");
                if(ver!="2025-03-26"&&ver!="2025-06-18")ver="2025-11-25";
                result={{"protocolVersion",ver},{"capabilities",{{"tools",J::object()}}},{"serverInfo",{{"name","wsl-pulse"},{"version",PULSE_VERSION}}}};
                hello=true;
            }else if(method=="ping"){}
            else if(!initializedClient)return error(-32002,"Initialize first");
            else if(method=="tools/list")result["tools"]=tools(level);
            else if(method=="tools/call"){
                auto& p=j.at("params");string name=p.at("name");
                string text;
                try{text=invoke(name,p.value("arguments",J::object()),level).dump();}
                catch(...){text="Invalid, duplicate, stale or unauthorized proposal. Read pulse_summary and review pending changes.";result["isError"]=true;}
                result["content"]=J::array({{{"type","text"},{"text",text}}});
            }else return error(-32601,"Unknown method");
        }catch(...){return error(-32602,"Invalid parameters");}
        return {{"jsonrpc","2.0"},{"id",id},{"result",result}};
    }
};
int run(){
    if(!accessLevel())return 3;
    auto input=GetStdHandle(STD_INPUT_HANDLE),output=GetStdHandle(STD_OUTPUT_HANDLE);
    if(GetFileType(input)!=FILE_TYPE_PIPE||GetFileType(output)!=FILE_TYPE_PIPE)return 4;
    Session session;
    char buf[4096];DWORD used{};string line;
    while(ReadFile(input,buf,sizeof(buf),&used,nullptr)&&used){
        for(DWORD i=0;i<used;++i){
            if(buf[i]!='\n'){if(line.size()>=32768)return 5;line+=buf[i];continue;}
            if(line.empty())continue;
            // Each graph adds a parts array, a branch, a steps array and a node.
            auto bounded=[](int n,J::parse_event_t,const J&){if(n>28)throw std::runtime_error("depth");return true;};
            J request;
            try{request=J::parse(line,bounded,false);}catch(...){return 6;}
            line.clear();
            auto response=session.respond(request);if(response.is_null())continue;
            auto text=response.dump()+"\n";DWORD written{};
            if(!WriteFile(output,text.data(),DWORD(text.size()),&written,nullptr)||written!=text.size())return 7;
        }
    }
    return 0;
}
void publish(bool review=false){
    wchar_t file[32768]{};GetModuleFileNameW(nullptr,file,32768);
    J info={{"review",review},{"level",accessLevel()},{"path",utf(file)}};
    auto raw=stored(boxKey);
    if(!raw.empty()&&accessLevel()==2){
        try{
            auto draftRequest=J::parse(utf(raw));
            info["draft"]=prepare(draftRequest.at("name"),draftRequest.at("params"));
        }catch(...){info["stale"]=true;}
        info["token"]=modes::token("d",utf(raw));
    }
    send({{"agent",info}});
}
void handle(const J& request){
    auto op=request.at("op");
    if(op=="access"){
        require(modes::integer(request.at("level"),0,2));int level=request.at("level");
        if(level>accessLevel())require(approve(tr(L"Allow local MCP clients to read the summary and use the selected access level?",L"Разрешить локальным MCP-клиентам читать сводку и использовать выбранный уровень доступа?")));
        Guard lock;
        remember(accessKey,level);require(accessLevel()==level);
        if(level<2)storeText(boxKey,L"");
        recordEvent(L"MCP",tr(L"Access changed",L"Доступ изменён"));
    }else if(op=="dismiss"){
        Guard lock;auto raw=stored(boxKey);
        require(!raw.empty()&&request.at("token")==modes::token("d",utf(raw)));
        auto req=J::parse(utf(raw),nullptr,false);
        if(req.is_object()&&req.contains("params")&&req["params"].is_object())storeText(lastKey,wide(req["params"].value("requestId","")));
        storeText(boxKey,L"");require(stored(boxKey).empty());
        recordEvent(L"MCP",tr(L"Draft cleared",L"Черновик удалён"));
    }
    if(op=="review"){
        require(accessLevel()==2&&request.at("token")==modes::token("d",utf(stored(boxKey))));
        modes::publish();
    }
    publish(op=="review");
}
} // namespace agent
