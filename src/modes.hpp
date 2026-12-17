// A profile only filters already approved work. Its single value is the commit boundary.
// Identifiers are local change detectors, never permissions to launch a command.
namespace modes {
using center::require;
constexpr wchar_t storage[]=L"Environment.v1";
string token(const string& kind,const J& identity){
    uint64_t n=14695981039346656037ull;
    for(unsigned char c:identity.dump()){n^=c;n*=1099511628211ull;}
    return kind+std::format("{:016x}",n);
}
string mid(const wstring& m){return token("m",utf(m));}
string uid(const wstring& m,const wstring& id){return token("u",J::array({utf(m),utf(id)}));}
string entry(const string& kind,const J& row){
    if(kind=="q")return token(kind,J::array({row.at("kind"),row.at("machine"),row.at("name"),row.at("args")}));
    if(kind=="a")return token(kind,row.at("path"));
    auto copy=row;copy.erase("on");copy.erase("beforeQueue");
    // Neither position nor visual grouping may reset profile exclusions.
    if(copy.contains("graph")){
        copy.erase("folders");copy.erase("canvasHost");copy.erase("canvasId");
        auto stripLayout=[](auto& self,J& graph,int depth)->void{
            graph.erase("board");
            if(depth>=4)return;
            for(auto& step:graph.at("graph"))if(step.contains("parts"))
                for(auto& part:step.at("parts"))if(part.is_object()&&part.contains("graph"))self(self,part,depth+1);
        };
        stripLayout(stripLayout,copy,0);
    }
    return token(kind,copy);
}
J defaults(){
    J profiles=J::array();
    int index=0;
    for(auto name:{"Original","Work","Development","Gaming","Eco","Night"}){
        profiles.push_back({{"name",name},{"skip",J::array()},{"optional",index>=3},
          {"apps",index==3||index==5},{"budget",index==3?3072:index==4?2048:index==1?1024:0},
          {"refresh",index==2?1:index>=3?5:0},{"trigger",""},{"value",""}});
        ++index;
    }
    return {{"version",1},{"rev",0},{"active",0},{"previous",0},{"profiles",profiles},{"hotkeys",false},
        {"protected",J::array()},{"warn",false},{"threshold",85},{"duration",60},{"autoEco",false}};
}
bool integer(const J& v,int low,int high){return v.is_number_integer()&&v>=low&&v<=high;}
bool listed(const J& list,const string& id){return std::find(list.begin(),list.end(),id)!=list.end();}
bool tokens(const J& list){
    if(!list.is_array()||list.size()>512)return false;
    for(auto& val:list){
        if(!val.is_string())return false;
        auto& id=val.get_ref<const string&>();
        if(id.size()!=17||string("muqar").find(id.front())==string::npos||id.find_first_not_of("0123456789abcdef",1)!=string::npos)return false;
    }
    return true;
}
bool valid(const J& cfg){
    try{
        auto& all=cfg.at("profiles");
        if(cfg.at("version")!=1||!integer(cfg.at("rev"),0,2000000000)||!all.is_array()||all.size()<6||all.size()>24||
           !integer(cfg.at("active"),0,int(all.size())-1)||!integer(cfg.at("previous"),0,int(all.size())-1)||
           !cfg.at("hotkeys").is_boolean()||!tokens(cfg.at("protected"))||!cfg.at("warn").is_boolean()||
           !cfg.at("autoEco").is_boolean()||!integer(cfg.at("threshold"),50,99)||!integer(cfg.at("duration"),10,600)||
           all[0]!=defaults()["profiles"][0]||cfg.dump().size()>180000)return false;
        std::set<wstring> names;
        for(auto& p:all){
            string name=p.at("name"),t=p.at("trigger"),v=p.at("value");
            auto lower=wide(name);for(auto& c:lower)c=wchar_t(towlower(c));
            if(!library::validName(name)||!names.insert(lower).second||!tokens(p.at("skip"))||
               !p.at("optional").is_boolean()||!p.at("apps").is_boolean()||
               !integer(p.at("budget"),0,65536)||!integer(p.at("refresh"),0,10))return false;
            if(t=="clock"){
                if(v.size()!=5||v[2]!=':'||v.find_first_not_of("0123456789:")!=string::npos||
                    v.find_last_of(':')!=2||v.find(':')!=2||v.substr(0,2)>"23"||v.substr(3)>"59")return false;
            }else if(t=="app"){
                if(v.size()<5||v.size()>128||!v.ends_with(".exe")||v.find_first_of("\\/:*?\"<>|")!=string::npos||!flow::textOK(v))return false;
            }else if(!t.empty()||!v.empty())return false;
        }
        return true;
    }catch(...){return false;}
}
wstring rawState=stored(storage);
J initialState(){
    if(!rawState.empty()){
        auto cfg=J::parse(utf(rawState),nullptr,false);
        if(valid(cfg))return cfg;
    }
    return defaults();
}
J data=initialState();
int active(){return data.at("active").get<int>();}
const J& profileAt(int n){return data.at("profiles").at(n);}
const J& selectedMode(){return profileAt(active());}
bool guarded(const string& id){return listed(data.at("protected"),id);}
bool omit(const string& id,bool fallback=false){
    return active()&&!guarded(id)&&(fallback||listed(selectedMode().at("skip"),id));
}
bool necessary(const Policy& p){
    return std::any_of(p.services.begin(),p.services.end(),[&](auto& step){
        return !step.optional||guarded(uid(p.name,step.unit.id()));
    });
}
bool machineEnabled(const Policy& p){return !active()||!omit(mid(p.name))||necessary(p);}
bool enabled(const string& kind,const J& row){
    if(!active())return true;
    auto id=entry(kind,row);
    auto m=wide(row.value("machine",""));
    if(guarded(id))return true;
    if(kind=="r"&&row.value("windows",false))m.clear();
    if(!m.empty()){
        if(guarded(mid(m)))return true;
        if(runtimes.contains(m)&&!machineEnabled(runtimes.at(m).config))return false;
    }
    bool app=kind=="a"||(kind=="q"&&row.at("kind")=="app")||
        (kind=="r"&&(row.at("a")==3||row.at("next")==3));
    return !omit(id,app&&selectedMode().at("apps")==true);
}
int refresh(int normal){auto r=selectedMode().at("refresh").get<int>();return r?r:normal;}
ULONGLONG blockedSince{};
bool defer(ULONGLONG now){
    int budget=selectedMode().at("budget");
    if(!budget||sample.memory<0||sample.available>=uint64_t(budget)*1048576){blockedSince=0;return false;}
    if(!blockedSince)blockedSince=now;
    return now-blockedSince<120000;
}
int temporary=-1,returnTo=-1;
bool memorySwitch=false;
bool alarm=false,muted=false;
ULONGLONG nextCheck{},snooze{},measureUntil{};
long long beforeMiB{},changeMiB{};
bool measured=false;
std::set<int> unavailable;
std::set<string> runningApps;
string lastMinute;
wstring title(int i){
    static const wchar_t* ru[]={L"Исходный",L"Работа",L"Разработка",L"Игры",L"Экономия",L"Ночной"};
    if(russian&&i<6)return ru[i];
    return wide(profileAt(i).at("name"));
}
J targets(){
    J choicesList=J::array();
    auto add=[&](string id,string name,string parent,string kind,bool lock,bool opt=false){
        choicesList.push_back({{"id",id},{"name",name},{"parent",parent},{"kind",kind},{"lock",lock},{"optional",opt}});
    };
    for(auto& [m,r]:runtimes)if(available(m)&&r.config.link.empty()){
        auto& p=r.config;
        add(mid(m),utf(m),"","machine",std::any_of(p.services.begin(),p.services.end(),[](auto& step){return !step.optional;}));
        for(auto& step:p.services)add(uid(m,step.unit.id()),utf(step.unit.id()),mid(m),"unit",!step.optional,step.optional);
    }
    for(auto& e:startup)if(e.value("on",false))add(entry("a",e),e.at("path"),"","app",false);
    for(auto& e:flow::steps)if(e.value("on",false)){
        auto m=wide(e.at("machine"));
        add(entry("q",e),e.at("name"),m.empty()?"":mid(m),e.at("kind")=="app"?"queueApp":"queue",false);
    }
    for(auto& r:rules)if(r.value("on",false)){
        auto m=wide(r.at("machine"));
        add(entry("r",r),r.at("name"),r.value("windows",false)||m.empty()?"":mid(m),(r.at("a")==3||r.at("next")==3)?"appRule":"rule",false);
    }
    return choicesList;
}
void publish(){
    if(view==4||view==8||view==9)send({{"modes",data},{"targets",targets()},{"unavailable",unavailable}});
}
// Keep only aggregate RAM usage in memory. A missing sample breaks continuity.
struct MemoryTrace {
    std::deque<std::pair<ULONGLONG,int>> points;
    void append(ULONGLONG now,int ram){
        while(!points.empty()&&(points.size()>=301||now-points.front().first>900000))points.pop_front();
        points.emplace_back(now,ram);
    }
    J snapshot(ULONGLONG now) const {
        J result=J::array();
        for(auto [at,ram]:points)if(now-at<=900000)result.push_back(J::array({now-at,ram}));
        return result;
    }
} memoryTrace;
void status(){
    J top=J::array();
    if(view==9){
        for(auto& row:processes.ranked(true,false)){
            if(!row.ram||row.name.empty())continue;
            top.push_back({{"name",utf(row.name)},{"ram",row.ram/1048576}});
            if(top.size()==4)break;
        }
    }
    send({{"modeStatus",{{"active",active()},{"title",utf(title(active()))},{"alarm",alarm},{"measured",measured},
        {"delta",changeMiB},{"measuring",measureUntil!=0},{"memory",sample.memory},{"cpu",sample.cpu},
        {"total",sample.total/1048576},{"free",sample.available/1048576},{"recentRam",view==9?memoryTrace.snapshot(GetTickCount64()):J::array()},{"top",top},{"vm",sample.vm.value_or(0)/1048576},{"rev",data.at("rev")},{"returnTo",returnTo},{"refresh",selectedMode().at("refresh")},{"temporary",temporary>=0}}}});
}
void persist(J updated){
    require(!IsUserAnAdmin()&&updated.at("rev")==data.at("rev")&&rawState==stored(storage));
    require(rawState.empty()||valid(J::parse(utf(rawState),nullptr,false)));
    updated["rev"]=data.at("rev").get<int>()+1;
    require(valid(updated));
    auto text=dump(updated);
    storeText(storage,text);require(stored(storage)==text);
    rawState=text;data=std::move(updated);blockedSince=0;
}
bool blocked(){return flow::running||flow::work.valid()||center::task.valid()||job.valid()||busyRuntime()||operation.valid()||unitBusy();}
void measure(ULONGLONG now){
    measured=false;
    if(sample.memory<0)return;
    beforeMiB=static_cast<long long>(sample.available/1048576);measureUntil=now+30000;
}
void change(int n,bool automatic=false,bool transient=false){
    require(n>=0&&size_t(n)<data["profiles"].size()&&!blocked());
    if(n==active()&&(temporary<0||automatic))return;
    if(transient){
        auto prev=active();
        data["active"]=n;temporary=n;returnTo=prev;
    }else if(automatic&&temporary>=0){
        data["active"]=returnTo;temporary=returnTo=-1;
    }else{
        auto next=data;next["previous"]=temporary>=0?returnTo:active();next["active"]=n;
        persist(next);temporary=returnTo=-1;
    }
    if(!automatic){muted=true;alarm=false;snooze=GetTickCount64()+900000;}
    blockedSince=0;measure(GetTickCount64());
    recordEvent(L"Pulse",tr(L"Profile · ",L"Профиль · ")+title(active()));
    publish();status();sync();
}
void handle(const J& j){
    string op=j.at("op");
    if(op=="read"){publish();status();return;}
    if(op=="later"){alarm=false;snooze=GetTickCount64()+900000;status();return;}
    require(j.at("rev")==data.at("rev")&&j.at("active")==active()&&!blocked());
    if(op=="apply"){change(j.at("index"));return;}
    require(op=="save"&&temporary<0);
    auto next=j.at("data");
    require(valid(next));
    for(auto field:{"active","previous"}){
        int from=data.at(field),to=next.at(field);
        if(next.at("profiles").size()==data.at("profiles").size())require(from==to);
        else require(next.at("profiles").at(to).at("name")==profileAt(from).at("name"));
    }
    auto& profiles=next.at("profiles");
    for(int i=0;i<6;++i)require(profiles.at(i).at("name")==defaults()["profiles"][i]["name"]);
    require(approve(tr(L"Save profile preferences? Existing services and processes will stay running.",
        L"Сохранить параметры профилей? Запущенные службы и приложения продолжат работать.")));
    bool hot=next["hotkeys"]!=data["hotkeys"];
    persist(next);if(hot||data["hotkeys"]==true)registerModes();
    alarm=false;muted=false;snooze=0;
    recordEvent(L"Pulse",tr(L"Profiles saved",L"Профили сохранены"));
    publish();status();sync();
}
struct PressureWindow {
    ULONGLONG since{},last{};
    int limit{},duration{};
    bool high{};
    bool observe(ULONGLONG now,int ram,int threshold,int seconds){
        if(now-last>15000||limit!=threshold||duration!=seconds||ram<0){since=0;high=false;}
        limit=threshold;duration=seconds;last=now;
        if(ram<threshold){since=0;if(ram<threshold-4)high=false;}
        else if(!since)since=now;
        else if(now-since>=1000ull*seconds)high=true;
        return high;
    }
} pressureWindow;
// All application triggers share one process snapshot. Keep the prior match if enumeration fails.
std::set<string> matchingApps(const J& profiles){
    std::set<string> matches;
    if(std::none_of(profiles.begin(),profiles.end(),[](auto& p){return p.at("trigger")=="app";}))return matches;
    Handle snap(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0));
    PROCESSENTRY32W e{sizeof(e)};
    if(!Process32FirstW(snap.value,&e))return runningApps;
    std::set<wstring> files;
    do{
        wstring file=e.szExeFile;
        for(auto& c:file)c=wchar_t(towlower(c));
        files.insert(std::move(file));
    }while(Process32NextW(snap.value,&e));
    if(GetLastError()!=ERROR_NO_MORE_FILES)return runningApps;
    for(auto& p:profiles)if(p.at("trigger")=="app"){
        auto file=wide(p.at("value"));
        for(auto& c:file)c=wchar_t(towlower(c));
        if(files.contains(file))matches.insert(p.at("value").get<string>());
    }
    return matches;
}
void pollModes(ULONGLONG now){
    if(now<nextCheck||IsUserAnAdmin())return;
    nextCheck=now+3000;
    if(measureUntil&&now>=measureUntil&&sample.memory>=0){
        changeMiB=static_cast<long long>(sample.available/1048576)-beforeMiB;measured=true;measureUntil=0;
    }
    memoryTrace.append(now,sample.memory);
    const bool high=pressureWindow.observe(now,sample.memory,data["threshold"],data["duration"]);
    if(!high){alarm=false;muted=false;}
    if(active()==4)alarm=false;
    bool notify=high&&data["warn"]==true&&!muted&&now>=snooze&&active()!=4;
    if(notify&&!alarm){alarm=true;snooze=now+900000;balloon(tr(L"Memory pressure · Open Optimizer in Pulse",L"Мало памяти · Откройте оптимизатор Pulse"));}
    if(primary.visible())status();
    if(blocked()||!initialized||!schedulesKnown)return;
    SYSTEMTIME t;GetLocalTime(&t);
    string clock=std::format("{:02}:{:02}",t.wHour,t.wMinute);
    int target=-1,scheduled=-1;
    auto apps=matchingApps(data.at("profiles"));
    for(int i=1;i<int(data["profiles"].size());++i){
        auto& p=profileAt(i);string trigger=p["trigger"],value=p["value"];
        if(trigger=="clock"&&value==clock&&lastMinute!=clock)scheduled=i;
        if(trigger=="app"&&apps.contains(value)){
            if(!runningApps.contains(value)&&target<0)target=i;
        }
    }
    lastMinute=clock;runningApps=std::move(apps);
    if(temporary>=0){
        if((memorySwitch?!high:
              !runningApps.contains(profileAt(temporary)["value"].get<string>())))change(returnTo,true);
        return;
    }
    if(scheduled>=0)change(scheduled,true);
    else if(target>=0){memorySwitch=false;change(target,true,true);}
    else if(high&&data["autoEco"]==true&&!muted&&active()!=4){memorySwitch=true;change(4,true,true);}
}
} // namespace modes
bool autoMachine(const Policy& p){return modes::machineEnabled(p);}
std::set<wstring> omitted(const Policy& p){
    std::set<wstring> ids;
    if(modes::active()&&!modes::guarded(modes::mid(p.name)))
        for(auto& step:p.services)if(step.optional&&modes::omit(modes::uid(p.name,step.unit.id()),modes::selectedMode()["optional"]==true))
            ids.insert(step.unit.id());
    return ids;
}
bool allowStep(const J& e){return e.at("on")==true&&modes::enabled("q",e);}
bool deferStep(ULONGLONG now,const J& e){return !modes::guarded(modes::entry("q",e))&&modes::defer(now);}
void registerModes(){
    modes::unavailable.clear();
    for(int i=0;i<10;++i){
        UnregisterHotKey(panel,5000+i);
        if(modes::data["hotkeys"]==true&&i<int(modes::data["profiles"].size())&&
           !RegisterHotKey(panel,5000+i,MOD_ALT|MOD_CONTROL|MOD_NOREPEAT,'0'+i))modes::unavailable.insert(i);
    }
}
void modeMenu(HMENU root){
    auto list=CreatePopupMenu();
    for(int i=0;i<int(modes::data["profiles"].size());++i){
        auto name=modes::title(i);
        for(size_t p=0;(p=name.find(L'&',p))!=wstring::npos;p+=2)name.insert(p,1,L'&');
        if(modes::data["hotkeys"]==true&&i<10&&!modes::unavailable.contains(i))name+=L"\tCtrl+Alt+"+to_wstring(i);
        AppendMenuW(list,MF_STRING|(i==modes::active()?MF_CHECKED:0),5000+i,name.c_str());
    }
    AppendMenuW(list,MF_SEPARATOR,0,nullptr);
    AppendMenuW(list,MF_STRING,5030,tr(L"Edit profiles",L"Настроить профили"));
    AppendMenuW(list,MF_STRING,5031,tr(L"Optimizer",L"Оптимизация"));
    AppendMenuW(root,MF_POPUP,reinterpret_cast<UINT_PTR>(list),tr(L"Profiles",L"Профили"));
}
void chooseMode(int i){
    if(i==30||i==31){show(i==30?8:9);return;}
    try{modes::change(i);balloon(modes::title(i));}
    catch(...){balloon(tr(L"Profile unavailable. Check active jobs.",L"Профиль недоступен. Проверьте активные задачи."));}
}
