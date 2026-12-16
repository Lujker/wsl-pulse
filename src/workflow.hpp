// Included from sequence.hpp. Values belong to one run and cannot enter commands.
namespace graphOps {
bool operation(const string& type){
    return type=="probe"||type=="compare"||type=="logic"||type=="branch"||type=="log"||
           type=="parallel"||type=="repeat"||type=="sub";
}
bool group(const string& type){return type=="parallel"||type=="repeat"||type=="sub";}
bool symbol(const string& id){
    return !id.empty()&&id.size()<=24&&id.front()!='_'&&!(id.front()>='0'&&id.front()<='9')&&
        id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_")==string::npos;
}
bool oneOf(const string& v,std::initializer_list<const char*> names){
    return std::any_of(names.begin(),names.end(),[&](const char* n){return v==n;});
}
bool numeric(const string& id){
    return oneOf(id,{"number","cpu","memory","free","vm","disk","battery","wslFree","uptime","hour"});
}
bool scalar(const J& v){return v.is_number_integer()&&v>=-1000000000&&v<=1000000000;}
bool check(const J& row){
    auto type=row.at("kind").get<string>();
    if(!operation(type)||row.at("origin")!=""||row.at("args")!=""||row.at("name")==""||wide(row.at("name")).size()>128)return false;
    auto host=row.at("machine").get<string>();
    if(!host.empty()&&type!="probe")return false;
    if(type=="log")return true;
    if(group(type)){
        auto& branches=row.at("parts");
        if(!branches.is_array()||branches.empty()||branches.size()>4||
           (type=="parallel"?branches.size()<2:branches.size()!=1))return false;
        return type!="repeat"||(scalar(row.at("loops"))&&row.at("loops")>=1&&row.at("loops")<=10&&
            scalar(row.at("interval"))&&row.at("interval")>=0&&row.at("interval")<=300);
    }
    if(type!="branch"&&!symbol(row.at("out")))return false;
    if(type=="probe"){
        auto sensor=row.at("sensor").get<string>();
        auto subject=row.value("subject","");
        if(!textOK(subject))return false;
        if(oneOf(sensor,{"distroUp","unitUp","wslFree","uptime"})){
            if(!eligible(wide(host)))return false;
            return sensor!="unitUp"||!service(J{{"unit",subject}}).empty();
        }
        if(!host.empty())return false;
        if(sensor=="appUp"||sensor=="serviceUp")return !subject.empty()&&subject.find_first_of("\\/")==string::npos;
        if(sensor=="number")return scalar(row.at("value"));
        if(sensor=="bool")return row.at("value").is_boolean();
        if(sensor=="tcp")return scalar(row.at("value"))&&row.at("value")>0&&row.at("value")<=65535;
        return numeric(sensor)||sensor=="online"||sensor=="ac";
    }
    if(!symbol(row.at("arg")))return false;
    if(type=="branch")return true;
    auto op=row.at("op").get<string>();
    if(type=="compare")return oneOf(op,{"gt","ge","eq","lt","le","ne"})&&scalar(row.at("value"));
    return op=="not"||((op=="and"||op=="or")&&symbol(row.at("arg2")));
}
using Types=std::map<string,bool>; // true = integer, false = flag
bool declare(const J& nodes,Types& types){
    for(auto& row:nodes){
        string type=row.at("kind");
        if(group(type)){
            for(auto& part:row.at("parts"))if(!declare(part.at("graph"),types))return false;
        }else if(type=="probe"||type=="compare"||type=="logic"){
            if(!types.emplace(row.at("out").get<string>(),type=="probe"&&numeric(row.at("sensor"))).second)return false;
        }
    }
    return true;
}
bool typed(const J& nodes,const Types& types){
    for(auto& row:nodes){
        string type=row.at("kind");
        if(group(type)){for(auto& part:row.at("parts"))if(!typed(part.at("graph"),types))return false;}
        if(type=="branch"||type=="logic"||type=="compare"){
            auto expects=[&](const string& id){return types.contains(id)&&types.at(id)==(type=="compare")&&id!=row.value("out","");};
            if(!expects(row.at("arg"))||(type=="logic"&&row.at("op")!="not"&&!expects(row.at("arg2"))))return false;
        }
    }
    return true;
}
string message(const string& text,const J& vars){
    string result;
    for(size_t i=0;i<text.size();){
        auto end=text[i]=='{'?text.find('}',i):string::npos;
        if(end!=string::npos){
            auto id=text.substr(i+1,end-i-1);
            if(symbol(id)){result+=vars.contains(id)?vars.at(id).dump():"?";i=end+1;continue;}
        }
        result+=text[i++];
    }
    return result;
}
struct Session {
    std::mutex guard;
    Sample current;
    bool stop=false;
    bool choseNo=false; // Main branch only, read after joining the worker.
    ULONGLONG until{};
    J result=J::object(),events=J::array();
    std::vector<std::pair<string,string>> messages;
    void trace(const string& where,const string& detail){
        std::lock_guard lock(guard);
        if(events.size()==48)events.erase(events.begin());
        events.push_back(J::array({where,detail}));
    }
    bool alive(){
        std::lock_guard lock(guard);
        return !stop&&GetTickCount64()<=until;
    }
    Sample read(){
        std::lock_guard lock(guard);return current;
    }
    bool delay(int ms){
        for(int left=ms;left>0;left-=50){
            if(!alive())return false;
            Sleep(DWORD(std::min(left,50)));
        }
        return alive();
    }
};
using Run=std::shared_ptr<Session>;
Run task;
J values=J::object(),traceLog=J::array();
bool paused=false;
ULONGLONG pauseStart{};
void trace(const string& where,const string& detail){
    if(traceLog.size()==48)traceLog.erase(traceLog.begin());
    traceLog.push_back(J::array({where,detail}));
}
void reset(){
    values=J::object();traceLog=J::array();paused=false;task.reset();
}
J readSensor(const J& row,const Sample& metrics){
    auto sensor=row.at("sensor").get<string>();
    if(sensor=="number"||sensor=="bool")return row.at("value");
    if(sensor=="cpu"&&metrics.cpu>=0)return metrics.cpu;
    if(sensor=="memory"&&metrics.memory>=0)return metrics.memory;
    if(sensor=="free"&&metrics.memory>=0)return metrics.available/1048576;
    if(sensor=="vm"&&metrics.vm)return *metrics.vm/1048576;
    if(sensor=="online")return threshold("net",0,0,0);
    if(sensor=="tcp")return availablePort(row.at("value"));
    if(sensor=="appUp")return appRunning(wide(row.at("subject")));
    if(sensor=="serviceUp"){
        auto state=winState(row.at("subject"));if(state>=0)return state==1;
    }
    if(sensor=="hour"){SYSTEMTIME stamp{};GetLocalTime(&stamp);return stamp.wHour;}
    if(sensor=="disk"){
        ULARGE_INTEGER bytes{};
        auto root=std::filesystem::path(systemFile(L"cmd.exe")).root_path();
        if(GetDiskFreeSpaceExW(root.c_str(),&bytes,nullptr,nullptr))return bytes.QuadPart/1048576;
    }
    if(sensor=="battery"||sensor=="ac"){
        SYSTEM_POWER_STATUS powerData{};
        if(GetSystemPowerStatus(&powerData)){
            if(sensor=="battery"&&powerData.BatteryLifePercent<=100)return powerData.BatteryLifePercent;
            if(sensor=="ac"&&powerData.ACLineStatus<=1)return powerData.ACLineStatus==1;
        }
    }
    auto m=wide(row.at("machine"));
    if(m.empty()||!eligible(m))return nullptr;
    auto up=query(true);if(!up)return nullptr;
    bool runningDistro=std::find(up->begin(),up->end(),m)!=up->end();
    if(sensor=="distroUp")return runningDistro;
    if(!runningDistro)return nullptr;
    if(sensor=="unitUp"){
        int state=activeState(J{{"machine",row.at("machine")},{"unit",row.at("subject")}});
        if(state>=0)return state==1;
        return nullptr;
    }
    auto info=capture(systemFile(L"wsl.exe"),prefix(m)+(sensor=="wslFree"?L"df -Pk /":L"cat /proc/uptime"),true,true,4000);
    if(info&&!info->empty()){
        std::wistringstream line(info->back());wstring label;uint64_t total{},used{},avail{};
        if(sensor=="wslFree"){if(info->size()>1&&line>>label>>total>>used>>avail)return avail/1024;}
        else if(line>>total)return total;
    }
    return nullptr;
}
bool evaluate(const J& row,J& vars,const Run& run,const string& path){
    string type=row.at("kind");
    if(type=="wait")return true;
    if(type=="log"||type=="note"){
        auto text=row.at("name").get<string>();
        if(row.value("format",false))text=message(text,vars);
        std::lock_guard lock(run->guard);
        if(run->messages.size()>=24)return false;
        run->messages.emplace_back(type=="note"?row.value("delivery","windows"):"log",text);return true;
    }
    J value;
    if(type=="probe")value=readSensor(row,run->read());
    else{
        auto argument=row.at("arg").get<string>();
        if(!vars.contains(argument)){run->trace(path,"? "+argument);return false;}
        auto a=vars.at(argument);
        if(type=="compare"){
            if(!a.is_number_integer())return false;
            const auto& b=row.at("value");string op=row.at("op");
            value=op=="ge"?a>=b:op=="gt"?a>b:op=="lt"?a<b:op=="le"?a<=b:op=="eq"?a==b:a!=b;
        }else{
            if(!a.is_boolean())return false;
            if(type=="branch"){run->trace(path,argument+" = "+a.dump());return a.get<bool>();}
            auto op=row.at("op").get<string>();
            if(op=="not")value=!a.get<bool>();
            else {
                string other=row.at("arg2");
                if(!vars.contains(other)||!vars.at(other).is_boolean())return false;
                bool b=vars.at(other);
                value=op=="and"?(a.get<bool>()&&b):(a.get<bool>()||b);
            }
        }
    }
    string out=row.at("out");
    run->trace(path,out+" = "+(value.is_null()?"?":value.dump()));
    if(value.is_null()){vars.erase(out);return false;}
    vars[out]=value;return true;
}
struct Result {bool ok;J vars;};
Result lane(const J& part,J vars,const Run& run,string path){
    auto& nodes=part.at("graph");int index=part.at("startAt");
    bool ok=true;
    for(int count=0;index>=0&&count<20;count++){
        auto& row=nodes.at(index);
        auto loc=path+"."+std::to_string(index+1);
        if(!run->alive())return {false,vars};
        if(!row.at("on").get<bool>()){index=row.at("okTo");continue;}
        run->trace(loc,row.at("kind"));
        if(!run->delay(1000*row.at("delay").get<int>()))return {false,vars};
        auto until=GetTickCount64()+1000ull*row.at("timeout").get<int>();
        bool gatePassed=false;
        while(run->alive()&&GetTickCount64()<=until){
            auto snap=run->read();
            if(threshold(row.at("gate"),row.at("limit"),snap.cpu,snap.available)){gatePassed=true;break;}
            if(!run->delay(250))return {false,vars};
        }
        ok=gatePassed&&evaluate(row,vars,run,loc)&&GetTickCount64()<=until;
        bool branch=row.at("kind")=="branch";
        if(branch&&(!gatePassed||GetTickCount64()>until||!vars.contains(row.at("arg").get<string>())))
            return {false,vars};
        run->trace(loc,branch?(ok?"true":"false"):(ok?"OK":"×"));
        index=ok?row.at("okTo").get<int>():row.value("failTo",-1);
        if(branch)ok=true;
    }
    return {ok&&index<0&&run->alive(),vars};
}
bool execute(const J& row,J vars,const Run& run,string path){
    string type=row.at("kind");
    bool ok=true;
    if(type=="parallel"){
        std::vector<std::future<Result>> jobs;
        size_t id=0;
        for(auto& part:row.at("parts"))jobs.push_back(std::async(std::launch::async,lane,part,vars,run,path+"/"+std::to_string(++id)));
        auto base=vars;
        for(auto& f:jobs){
            auto result=f.get();if(!result.ok)ok=false;
            for(auto& [keyName,v]:result.vars.items())if(!base.contains(keyName))vars[keyName]=v;
        }
    }else if(type=="sub"||type=="repeat"){
        int times=type=="repeat"?row.at("loops").get<int>():1;
        auto originalVars=vars;
        for(int pass=1;pass<=times;pass++){
            if(pass>1&&!run->delay(1000*row.at("interval").get<int>()))return false;
            auto result=lane(row.at("parts")[0],originalVars,run,path+"/"+std::to_string(pass));
            vars=std::move(result.vars);ok=result.ok;if(!ok)break;
        }
    }else{
        ok=evaluate(row,vars,run,path);
        if(type=="branch"&&!ok){
            auto branchInput=row.at("arg").get<string>();
            run->choseNo=vars.contains(branchInput)&&vars.at(branchInput)==false;
        }
    }
    if(!run->alive())return false;
    run->result=std::move(vars);
    return ok;
}
} // graphOps
