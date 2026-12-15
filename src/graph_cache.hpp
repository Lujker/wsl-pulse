// Dashboard history. The user cache contains 24 hours of aggregate numbers only.
namespace archive {
using graphs::Ring;
using graphs::Point;
bool enabled=true,initialized=false,boot=false;
long long seen{},cleared{};
DWORD sourcePid{};
Handle section,file;
Ring* source{};
auto local=std::make_unique<Ring>();
ULONGLONG nextCopy{},nextIdle{};
bool memoryOnly=false;
void detach(){
    if(source)UnmapViewOfFile(source);
    source=nullptr;section.reset();sourcePid=0;seen=0;boot=false;
}
void openFile(const std::filesystem::path& path){
    file.value=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,nullptr,OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(file.value==INVALID_HANDLE_VALUE){file.reset();return;}
    BY_HANDLE_FILE_INFORMATION info{};
    if(!GetFileInformationByHandle(file.value,&info)||info.nNumberOfLinks!=1||
       (info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)){file.reset();return;}
    if(info.nFileSizeHigh||info.nFileSizeLow>sizeof(Ring)){file.reset();return;}
    DWORD bytes{};
    if(!ReadFile(file.value,local.get(),sizeof(Ring),&bytes,nullptr)){file.reset();return;}
    memoryOnly=false;
}
void open(){
    initialized=true;
#ifdef PULSE_TEST
    memoryOnly=true;return;
#else
    enabled=setting(graphs::cacheSetting,1)==1;
    auto since=stored(L"GraphClear.v1");cleared=_wtoi64(since.c_str());
    PWSTR base{};memoryOnly=true;
    if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&base)))return;
    std::filesystem::path folder=std::filesystem::path(base)/L"WSL Pulse";CoTaskMemFree(base);
    std::error_code ec;std::filesystem::create_directories(folder,ec);
    if(ec||GetFileAttributesW(folder.c_str())&FILE_ATTRIBUTE_REPARSE_POINT)return;
    auto path=folder/L"graph-cache-v1.dat";
    if(!enabled)return;
    openFile(path);
#endif
}
void save(const Point& p,bool deferred=false){
    auto index=graphs::slot(p.time);
    if(p.time<=cleared||(p.time<=local->rows[index].time&&local->rows[index].time<=graphs::now()))return;
    local->write(p);
    if(!deferred&&file.value){
        LARGE_INTEGER pos{};pos.QuadPart=index*sizeof(Point);DWORD bytes{};
        if(!SetFilePointerEx(file.value,pos,nullptr,FILE_BEGIN)||!WriteFile(file.value,&p,sizeof(p),&bytes,nullptr)||bytes!=sizeof(p)){
            file.reset();memoryOnly=true;
        }
    }
}
void connect(DWORD pid){
    if(source&&sourcePid==pid)return;
    detach();if(!pid)return;
    auto name=graphs::channel(pid);
    section.value=OpenFileMappingW(FILE_MAP_READ,FALSE,name.c_str());
    if(!section.value)return;
    source=static_cast<Ring*>(MapViewOfFile(section.value,FILE_MAP_READ,0,0,sizeof(Ring)));
    if(!source){section.reset();return;}
    sourcePid=pid;
}
void copy(ULONGLONG clock,bool force=false){
    if(!initialized)open();
    if(!enabled||(!force&&clock<nextCopy))return;
    nextCopy=clock+5000;
    auto& service=admin::persistent::state;
    connect(service.owned&&service.running?service.pid:0);
    if(!source)return;
    auto at=graphs::now(),last=at/graphs::spacing;
    if(seen>at)seen=0;
    long long first=std::max(last-static_cast<long long>(graphs::capacity)+1,seen/graphs::spacing);
    bool batch=last-first>=64,changed=false;
    for(auto b=first;b<=last;++b){
        auto p=source->read(b,at);
        if(!p.time||p.time<=seen)continue;
        seen=p.time;
        if(p.time<=cleared||p.time==local->rows[graphs::slot(p.time)].time)continue;
        changed=true;save(p,batch);
    }
    if(batch&&changed&&file.value){
        LARGE_INTEGER zero{};DWORD written{};
        if(!SetFilePointerEx(file.value,zero,nullptr,FILE_BEGIN)||
           !WriteFile(file.value,local.get(),sizeof(Ring),&written,nullptr)||written!=sizeof(Ring)){
            file.reset();memoryOnly=true;
        }
    }
    boot=seen>at-16000;
}
J pack(const Point& p){
    J row=J::array({p.time});
    for(auto v:p.values)row.push_back(v<0?J(nullptr):J(std::round(double(v)*1000000)/1000000));
    return row;
}
// Keep JSON conversion off the UI thread for long ranges. A generation
// number prevents a late result from repopulating a cleared or closed view.
unsigned generation{};
std::future<std::pair<unsigned,wstring>> loading;
std::vector<Point> collect(int seconds){
    auto at=graphs::now(),last=at/graphs::spacing;
    std::vector<Point> points;points.reserve(seconds/5+1);
    if(enabled)for(long long b=(at-seconds*1000)/graphs::spacing;b<=last;++b){
        auto p=local->read(b,at);if(p.time<=cleared||!p.time||p.time<at-seconds*1000)continue;
        points.push_back(p);
    }
    return points;
}
wstring encode(const std::vector<Point>& points,int seconds,bool on,bool running,bool ram){
    auto head=J{{"range",seconds},{"boot",running},{"enabled",on},{"memoryOnly",ram}}.dump();
    head.pop_back();
    auto data=string("{\"graphCache\":")+head+",\"rows\":[";
    data.reserve(256+points.size()*120);
    bool first=true;
    for(const auto& point:points){
        if(!first)data+=',';
        first=false;data+=pack(point).dump();
    }
    data+="]}}";return wide(data);
}
int requested{};
void publish(int seconds=900){
    copy(GetTickCount64(),true);++generation;requested=0;
    if(seconds>900){
        if(loading.valid()){requested=seconds;return;}
        loading=std::async(std::launch::async,[points=collect(seconds),seconds,serialNo=generation,on=enabled,running=boot,ram=memoryOnly]{
            return std::make_pair(serialNo,encode(points,seconds,on,running,ram));
        });
        return;
    }
    if(primary.ready&&primary.web)primary.web->PostWebMessageAsJson(encode(collect(seconds),seconds,enabled,boot,memoryOnly).c_str());
}
void handle(const J& j){
    auto op=j.at("op");
    if(op=="read"){
        int seconds=j.at("seconds");center::require(seconds==900||seconds==3600||seconds==86400);
        publish(seconds);return;
    }
    center::require(op=="clear"||op=="enable");
    if(op=="clear"&&!approve(tr(L"Clear the 24-hour chart cache?",L"Очистить графики за последние сутки?")))return;
    if(op=="enable"){
        bool on=j.at("on").get<bool>();remember(graphs::cacheSetting,on);
        center::require(setting(graphs::cacheSetting,!on)==DWORD(on));enabled=on;
    }
    cleared=graphs::now();storeText(L"GraphClear.v1",to_wstring(cleared));
    if(file.value){
        LARGE_INTEGER zero{};
        center::require(SetFilePointerEx(file.value,zero,nullptr,FILE_BEGIN)&&SetEndOfFile(file.value));
    }
    local=std::make_unique<Ring>();file.reset();detach();initialized=false;publish();
}
void tick(ULONGLONG clock,bool visible){
    if(done(loading)){
        auto [id,data]=loading.get();
        if(id==generation&&primary.ready&&primary.web)primary.web->PostWebMessageAsJson(data.c_str());
        if(requested)publish(requested);
    }
    auto prior=boot;copy(clock);
    bool activeView=visible&&view<=1;
    if(visible&&boot!=prior&&!loading.valid())publish();
    if(done(snapshot)){
        auto j=snapshot.get();
        if(enabled&&!boot){
            auto time=graphs::now();auto p=graphs::capture(j,time);
            if(p.valid(time)&&local->rows[graphs::slot(time)].time/graphs::spacing!=time/graphs::spacing)save(p);
        }
        if(activeView&&ready&&j.value("view",-1)==view)primary.send({{"metrics",std::move(j)}});
    }
    if(!activeView&&enabled&&!boot&&clock>=nextIdle&&!snapshot.valid()){
        if(!sampler)sampler=std::make_shared<Sampler>();
        nextIdle=clock+5000;
        snapshot=std::async(std::launch::async,[s=sampler]{return s->read(false);});
    }
}
}
