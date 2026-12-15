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
            {"workflow",r.contains("graph")},{"editable",editable}});
    }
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
    }
    return result;
}
J prepare(const string& kind,const J& args){
    const bool component=kind=="pulse_propose_component";
    require(component||kind=="pulse_propose_rule"||kind=="pulse_propose_profile");
    const bool isProfile=kind=="pulse_propose_profile";
    require(args.is_object()&&args.dump().size()<=2048&&args.at("revision")==stamp()&&
        library::validName(args.at("name"))&&library::validName(args.at("requestId")));
    auto schema=tools(2).at(component?3:isProfile?1:2).at("inputSchema").at("properties");
    for(auto& [keyName,v]:args.items()){
        require(schema.contains(keyName));auto type=schema.at(keyName).at("type");
        require(type=="integer"?v.is_number_integer():type=="boolean"?v.is_boolean():v.is_string());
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
            auto bounded=[](int n,J::parse_event_t,const J&){if(n>18)throw std::runtime_error("depth");return true;};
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
