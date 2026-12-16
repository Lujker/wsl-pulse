// Optional minute samples and half-hour peaks. Never record command lines or paths.
namespace timeline {
constexpr auto keyName=L"Insights.v1",enabledName=L"RecordInsights";
bool enabled=false,dirty=false,loaded=false;
ULONGLONG nextSample{},nextFlush{};
J entries=J::array();
long long minute(){return (static_cast<long long>(Runtime::clockSeconds())-11644473600LL)/60;}
bool valid(const J& row){
    if(!row.is_array()||row.size()!=10)return false;
    for(int k=0;k<10;++k){
        if(k==5||k==6||k==8){if(!row.at(k).is_string()||row.at(k).get_ref<const string&>().size()>192)return false;}
        else if(!row.at(k).is_number_integer()||row.at(k)<0||row.at(k)>1000000000000LL)return false;
    }
    return row[1]<=100&&row[2]<=100;
}
void prune(J& items,long long now){
    // Retain full minute detail for two hours and the highest RAM observation in each older half hour.
    J result=J::array();
    long long previous=-1;
    for(auto& row:items){
        if(!valid(row))continue;
        long long t=row[0];
        if(t<=now-43200||t>now||t<previous)continue;
        if(!result.empty()&&(t==previous||(t<=now-120&&t/30==previous/30))){
            if(row[2]>=result.back()[2])result.back()=row;
        }else result.push_back(row);
        previous=t;
    }
    items=std::move(result);
}
void init(){
    if(loaded)return;
    enabled=setting(enabledName,0)==1;
    entries=load(keyName,J::array());prune(entries,minute());
    loaded=true;
}
void flush(){
    if(!dirty||IsUserAnAdmin())return;
    auto dataText=dump(entries);
    while(dataText.size()>430000&&entries.size()>1){
        entries.erase(entries.begin(),entries.begin()+std::max<size_t>(1,entries.size()/10));
        dataText=dump(entries);
    }
    storeText(keyName,dataText);
    if(stored(keyName)==dataText)dirty=false;
}
void publish(){
    init();
    send({{"timeline",{{"enabled",enabled},{"samples",entries},{"now",minute()},{"pending",dirty}}}});
}
void update(ULONGLONG now){
    if(!enabled||now<nextSample||sample.memory<0||sample.cpu<0)return;
    nextSample=now+60000;
    auto ram=processes.ranked(true,false),cpu=processes.ranked(true,true);
    auto label=[](const wstring& name){
        auto s=utf(name);
        return s.size()<=192?s:string("…");
    };
    auto t=minute();
    entries.push_back(J::array({t,sample.cpu,sample.memory,sample.vm.value_or(0)/1048576,
        sample.network?(sample.network->up+sample.network->down)/1024:0,label(modes::title(modes::active())),
        ram.empty()?"":label(ram[0].name),ram.empty()?0:ram[0].ram/1048576,
        cpu.empty()||cpu[0].cpu<0?"":label(cpu[0].name),cpu.empty()?0:std::max(0,int(cpu[0].cpu))}));
    prune(entries,t);dirty=true;
    if(now>=nextFlush){flush();nextFlush=now+300000;}
    if(primary.visible()&&view==9)publish();
}
void handle(const J& req){
    init();auto op=req.at("op");
    if(op=="clear"){
        if(!approve(tr(L"Clear saved resource history?",L"Очистить сохранённую историю нагрузки?")))return;
        storeText(keyName,L"[]");center::require(stored(keyName)==L"[]");
        entries=J::array();dirty=false;nextSample=GetTickCount64()+60000;
    }else if(op=="enable"){
        bool on=req.at("value").get<bool>();
        remember(enabledName,on?1:0);center::require(setting(enabledName,0)==DWORD(on));
        enabled=on;
        if(on)nextSample=0;else flush();
    }
    publish();
}
}
void historyTick(){timeline::update(GetTickCount64());}
bool needsRanking(){
    timeline::init();
    return (primary.visible()&&(view==9||(view==4&&previewTile>=0)))||(timeline::enabled&&GetTickCount64()+3500>=timeline::nextSample);
}
