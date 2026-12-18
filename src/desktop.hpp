// Included inside pulse.cpp's private namespace so there is one owner of every policy and lease.
#include "version.h"
namespace desk {
using namespace dashboard;
using Microsoft::WRL::Callback;
struct Surface {
    HWND window{};
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2> web;
    bool ready=false,failed=false,freeze=false,persistView=true;
    int targetPage=-1,view=1,wslPanel=-1,overviewSensors=0;
    wstring focus,initialUrl;
    string webRuntime;
    std::deque<J> inbox;
    void send(const J& j){if(web&&ready)web->PostWebMessageAsJson(dump(j).c_str());}
    void shutdown();
    void bounds();
    void dispatch(const J&);
    HRESULT attach(HWND,ICoreWebView2Controller*);
    bool show(int);
    LRESULT message(HWND,UINT,WPARAM,LPARAM);
    bool visible()const{return ready&&window&&!IsIconic(window);}
} primary;
auto& window=primary.window;
auto& web=primary.web;
auto& ready=primary.ready;
auto& failed=primary.failed;
auto& view=primary.view;
bool woke=false,initial=true,busy=false;
int interval=2;
bool pinned=setting(L"DeskPinned",0)!=0;
struct Prompt { wstring text; };
J pending;
wstring challenge,accepted;
ULONGLONG serial{},expires{};

J startup=load(startupKey,J::array()),nativeServices;
std::map<string,ULONGLONG> pendingApps;
std::map<wstring,std::set<string>> unitCatalog;
std::future<J> catalogJob,startupJob,scmJob,infoJob;
ULONGLONG nextScm{};
bool loginHandled=false,firstWindows=true;
// Match the dashboard subpages. The terminal has its own stream, Explorer only needs capacity.
constexpr int linuxPeriod(int pageId,int subId,bool focused){
    if(pageId==2&&subId==11)return 0;
    if(pageId==6||(pageId==2&&subId==4))return 30000;
    if(pageId<2)return 5000;
    return pageId<=3||(pageId==5&&focused)?10000:0;
}
ULONGLONG nextMetrics{},nextLinux{},nextInfo{},nextRule{};
std::future<J> snapshot,linuxScan,serviceScan;
std::shared_ptr<Sampler> sampler;
std::future<wstring> job;
std::map<string,Event> events;
std::map<string,int> unitStates;
struct StoppedProcess{wstring machine;DWORD pid;string token;};
std::map<string,StoppedProcess> suspended;
void resumeProcesses(){
    held.clear();
    for(auto& [id,p]:suspended)signalLinux(p.machine,p.pid,p.token,false,true);
    suspended.clear();
}
std::deque<std::pair<J,int>> queue;

J rules=load(ruleKey,J::array());
wstring jobName,serviceJob;
namespace flow {J config();extern J parked;extern std::future<bool> work;}
namespace center {extern std::future<J> task;J disk(const wstring&);J state();}
namespace admin {extern bool waiting;namespace persistent {extern Handle installer;}}
namespace workspace {extern std::future<J> work;}
bool working(){return workspace::work.valid()||admin::waiting||admin::persistent::installer.value||job.valid()||busy||center::task.valid()||flow::work.valid();}
void wake(){woke=true;}
void send(const J& j){primary.send(j);}
void notice(const wstring& text){send({{"notice",utf(text)}});}
wstring summary(const J& r){
    return wide(r.value("name",""))+L" · "+(r.value("windows",false)?L"Windows":wide(r.value("machine","")));
}
bool available(const wstring& name){
    return inventory.known&&eligible(name)&&runtimes.contains(name)&&
        std::any_of(inventory.entries.begin(),inventory.entries.end(),[&](auto& d){return d.name==name;});
}
J options(){
    J o={{"compact",compact},{"fullscreen",display.fullscreen},{"hover",display.hover},{"scan",display.scan},
        {"preview",prefs.preview},{"mask",prefs.mask},{"order",prefs.order}};
    for(int i=0;i<6;i++){
        auto& d=prefs.details[i];
        o["tiles"].push_back({{"name",utf(metricName(i))},{"group",d.group},{"enabled",d.enabled},
            {"expanded",d.expanded},{"blocks",d.blocks},{"buttons",d.buttons}});
    }
    for(int i=0;i<BlockCount;i++)o["blocks"].push_back(utf(blockName(i)));
    for(auto a:choices)if(allowed(a,hasController(),profile))o["actions"].push_back({{"id",int(a)},{"label",utf(label(a))}});
    return o;
}
void layout(const J& j){
    string field=j.at("field");int i=j.value("index",0),v=j.value("value",0),pos=j.value("slot",0);
    if(i<0||i>5||pos<0||pos>2)return;
    auto& d=prefs.details[i];
    if(field=="preview")prefs.preview=!prefs.preview;
    else if(field=="move")prefs.move(i,v);
    else if(field=="mask")prefs.toggle(i);
    else if(field=="enabled")d.enabled=!d.enabled;
    else if(field=="expanded")d.expanded=!d.expanded;
    else if(field=="compact")command(ToggleCompact);
    else if(field=="fullscreen")command(FullHide);
    else if(field=="group"&&v>=0&&v<=3)d.group=v;
    else if(field=="block"&&v>=0&&v<BlockCount&&pos<2)d.blocks[pos]=v;
    else if(field=="button"&&allowed(Action(v),hasController(),profile))d.buttons[pos]=Action(v);
    else if(field=="hover"&&v>=0&&v<=3)remember(L"HoverDelay",display.hover=v);
    else if(field=="scan"&&v>=0&&v<=3){remember(L"InventoryInterval",display.scan=v);nextScan=0;}
    else return;
    prefs.save();dismiss();locateStrip();drawStrip();
}
namespace emergency {extern std::set<wstring> bootErrors,stopping;void scheduleBoot(const wstring&,bool);}
// Distinguish an explicit start from routine health checks.
string activity(const wstring& name){
    auto& stops=emergency::stopping;
    if(stops.contains(name)||stops.contains(L"WSL")||stops.contains(L"WSL + Docker Desktop")||
       (name==L"docker-desktop"&&stops.contains(L"Docker Desktop")))return "force";
    if(!runtimes.contains(name))return {};
    const auto& rt=runtimes.at(name);
    if(rt.state==Run::Stopping)return rt.relaunch?"restart":"stop";
    if(rt.state==Run::Pending&&rt.armed)return "pending";
    if(rt.state==Run::Starting)return "start";
    return {};
}
void syncActivity(){
    static std::map<wstring,string> old;
    std::map<wstring,string> now;
    if(inventory.known)for(auto& d:inventory.entries){
        auto op=activity(d.name);if(!op.empty())now[d.name]=op;
    }
    if(old==now)return;
    old=std::move(now);nextMetrics=0;
}
J canvasState();
J configuration(){
    J machines=J::array();
    if(inventory.known)for(auto& d:inventory.entries){
        auto name=d.name;J m={{"name",utf(name)},{"running",d.running},{"managed",available(name)}};
        m["bootError"]=emergency::bootErrors.contains(name);
        m["activity"]=activity(name);
        m["blocked"]=guestBlocked(name);
        if(m["blocked"]==true)m["hold"]=utf(stored(L"Hold/"+name));
        if(available(name)){
            if(stored(L"BootPaused/"+name)==L"yes"&&stored(L"Hold/"+name)!=L"manual")m["bootError"]=true;
            auto& r=runtimes.at(name);auto& p=r.config;
            if(schedulesKnown&&stored(L"Hold/"+name)==L"manual"&&
               std::any_of(schedules.begin(),schedules.end(),[&](auto& t){return t.ours&&t.target==name&&t.enabled;}))
                m["bootError"]=true;
            m["recover"]=p.recover;m["boot"]=hasBoot(name);m["revision"]=utf(p.encode());
            m["start"]=p.login;m["keep"]=p.keep;m["delay"]=p.delay;m["paused"]=r.paused();
            m["hooks"]={{"boot",utf(stored(L"BootScript/"+name))},{"cron",utf(stored(L"CronScript/"+name))},{"period",utf(stored(L"CronPeriod/"+name))}};
            m["disk"]=center::disk(name);m["hold"]=utf(stored(L"Hold/"+name));m["external"]=stored(L"ExternalStop/"+name)==L"pause";
            m["state"]=utf(runtimeText(r.state));m["linked"]=!p.link.empty();
            m["plan"]=J::array();
            for(auto& step:p.services)m["plan"].push_back({{"id",utf(step.unit.id())},{"optional",step.optional}});
            m["watch"]=linesJson(lines(stored(L"Watch/"+name)));
            m["eco"]=economy(p);
        }
        machines.push_back(m);
    }
    LoginLink link;
    J pausedIds=J::array();
    for(auto& h:held)pausedIds.push_back(h.first);
    for(auto& h:suspended)pausedIds.push_back(h.first);
    J out={{"machines",machines},{"known",inventory.known},{"lang",russian?1:0},{"widget",widget},
        {"login",utf(autoLoginSetting())},{"pulse",link.state==LinkState::Owned},{"history",linesJson(lines(stored(L"StartupHistory")))},
        {"rules",rules},{"held",pausedIds},{"selected",utf(selected)},{"pressure",sample.memory}};
    out["confirmEmergency"]=setting(L"ConfirmEmergency",1)!=0;
    out["manualStop"]=setting(L"ManualStop",1)!=0;
    if(job.valid()&&!serviceJob.empty())out["serviceJob"]={{"machine",utf(jobName)},{"unit",utf(serviceJob)}};
    out["stopping"]=!emergency::stopping.empty();
    out["logical"]=GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    out["flow"]=flow::config();out["parked"]=J::array();for(auto& x:flow::parked)out["parked"].push_back(x.at("id"));
    out["canvasState"]=canvasState();
    out["layout"]=options();out["startup"]=startup;out["profile"]=profile;out["profileName"]=utf(stored(L"ManagedDistribution"));
    for(auto& line:report)out["report"].push_back(utf(line));
    return out;
}
int previewTile=-1;
// Draw through the real taskbar painters, with independent geometry and hit regions.
J tileImages(int tileIndex){
    if(tileIndex<0||tileIndex>=6)return nullptr;
    std::vector<Segment> parts;
    int length{};DWORD mask{};
    arrangeMetrics(1024,parts,length,mask);
    if(!length)return nullptr;
    constexpr int scale=144;
    auto image=[](Capsules& surface,bool opaque){
        auto pixels=static_cast<BYTE*>(surface.bits);
        if(!pixels)return string{};
        GdiFlush();
        if(opaque)for(int i=3;i<surface.w*surface.h*4;i+=4)pixels[i]=255;
        return encodePng(surface.w,surface.h,pixels,262144);
    };
    Capsules line(scale,length,false);
    paintStrip(line,parts,tileIndex);
    J out={{"tile",tileIndex},{"strip",image(line,false)},{"width",length},{"light",line.light},
           {"visible",bool(mask&(1u<<tileIndex))},{"segments",J::array()}};
    for(auto& part:parts)out["segments"].push_back({part.id,part.x,lengths[part.id],part.lane});
    if(prefs.preview&&prefs.details[tileIndex].enabled){
        Capsules popup(scale,miniWidth(tileIndex),false,miniHeight(tileIndex));
        if(popup.bits){
            decltype(miniUI) hit;
            paintMini({popup.dc,scale},tileIndex,hit);
            out["card"]=image(popup,true);out["cardWidth"]=miniWidth(tileIndex);
        }
    }
    return out;
}
void sendImages(){
    if(view==4&&previewTile>=0&&primary.visible())send({{"tileImages",tileImages(previewTile)}});
}
void sync(){send({{"config",configuration()}});sendImages();}
bool approve(const wstring& message){
    if(!busy)return false;
    if(!accepted.empty()&&accepted==message){accepted.clear();return true;}
    throw Prompt{message};
}
void balloon(const wstring& text);
void information(const wstring& message){
    if(primary.ready)primary.send({{"information",utf(message)}});
    else balloon(message);
}
bool controllable(const wstring& m){
    return available(m)&&!IsUserAnAdmin()&&schedulesKnown&&!searching.valid()&&!conflicts(m)&&
        runtimes.at(m).config.link.empty()&&!busyRuntime()&&!unitBusy()&&!operation.valid()&&
        !job.valid()&&!flow::work.valid()&&!center::task.valid()&&Policy::read(m).encode()==runtimes.at(m).config.encode();
}
bool power(const wstring& name,bool start,bool restart=false){
    if(!controllable(name))return false;
    auto& r=runtimes.at(name);
    if(start){
        if(!emergency::stopping.empty())return false;
        emergency::scheduleBoot(name,false);r.resume();
    }else r.suspend(true,restart);
    nextScan=nextLinux=nextInfo=0;return true;
}
bool policy(const wstring& name,bool keep,bool enabled){
    if(!controllable(name)||setup.step)return false;
    auto& r=runtimes.at(name);auto p=r.config;
    auto encoded=stored(L"Runtime/"+name);
    if(!encoded.empty()&&encoded!=p.encode())return false;
    if(keep){p.keep=p.recover=enabled;}
    else p.login=enabled;
    LoginLink link;
    if(p.login&&link.state!=LinkState::Owned){
        if(link.state!=LinkState::Absent||!approve(tr(L"Enable WSL Pulse at sign-in?",L"Включить WSL Pulse при входе?"))||!link.toggle())return false;
    }
    if(!p.save())return false;
    r.config=p;
    if(keep&&!r.paused()){
        if(enabled)r.resume();
        else {r.armed=false;r.lease.reset();r.state=Run::Idle;}
    }
    recordEvent(name,tr(L"Policy updated",L"Настройки запуска сохранены"));return true;
}
void record(const wstring& name,const wstring& message){
    recordEvent(name,message);notice(message);nextInfo=nextScan=nextLinux=0;
}
void runUnit(const wstring& m,Plan steps){
    jobName=m;serviceJob=steps.front().unit.id();nextMetrics=0;
    job=std::async(std::launch::async,[m,steps,ru=russian](){
        auto result=executePlan(m,steps);
        return steps.front().unit.id()+(result.done==steps.size()?(ru?L" · Готово":L" · OK"):(ru?L" · Ошибка":L" · Failed"));
    });
}
void balloon(const wstring& text){
    NOTIFYICONDATAW n=tray;n.uFlags=NIF_INFO;n.dwInfoFlags=NIIF_INFO;
    wcscpy_s(n.szInfoTitle,L"WSL Pulse");wcsncpy_s(n.szInfo,text.c_str(),_TRUNCATE);Shell_NotifyIconW(NIM_MODIFY,&n);
}
template<class T> bool done(std::future<T>& f){return f.valid()&&f.wait_for(std::chrono::milliseconds(0))==std::future_status::ready;}
#include "center.hpp"
bool allowStep(const J&);
namespace modes {
string token(const string&,const J&);
bool enabled(const string&,const J&);
bool machineEnabled(const Policy&);
}
bool deferStep(ULONGLONG,const J&);
#include "sequence.hpp"
namespace updates {std::array<int,3> version(const string&);}
#include "first_run.hpp"
#include "library.hpp"
#include "modes.hpp"
J canvasState(){
    J cfg={{"rules",J::array()},{"hosts",J::array()},{"queue",J::array()},
        {"draft",!stored(L"AgentDraft.v1").empty()&&setting(L"AgentAccess.v1",0)==2},{"profile",utf(modes::title(modes::active()))}};
    for(auto& r:rules){
        try{cfg["rules"].push_back({{"id",flow::routeKey(r)},{"allowed",validRule(r)&&modes::enabled("r",r)}});}
        catch(...){cfg["rules"].push_back({{"allowed",false}});}
    }
    for(auto& e:flow::steps){
        try{cfg["queue"].push_back(allowStep(e));}catch(...){cfg["queue"].push_back(false);}
    }
    for(auto& d:inventory.entries)if(available(d.name)&&!modes::machineEnabled(runtimes.at(d.name).config))
        cfg["hosts"].push_back(utf(d.name));
    return cfg;
}
#include "agent.hpp"
#include "timeline.hpp"
#include "updates.hpp"
#include "awake.hpp"
#include "admin.hpp"
#include "graph_cache.hpp"
#include "equipment.hpp"
#include "terminal.hpp"
#include "workspace.hpp"
#include "emergency.hpp"
#include "process_batch.hpp"
// The per-user sequence retains its original storage and transfer metadata.
// Only login events participate. No other rule or event is reordered.
std::vector<int> loginOrder(const J& entries){
    std::vector<int> before,after;
    int pos=0;
    for(const auto& row:entries){
        if(row.is_object()&&row.contains("t")&&row.at("t")==0)
            (row.contains("beforeQueue")&&row.at("beforeQueue")==true?before:after).push_back(pos);
        ++pos;
    }
    before.push_back(-1);
    before.insert(before.end(),after.begin(),after.end());
    return before;
}
J reorderLogin(const J& base,const J& order){
    auto slots=loginOrder(base);
    if(!order.is_array()||order.size()!=slots.size())throw std::runtime_error("order");
    std::sort(slots.begin(),slots.end());
    std::set<int> remaining(slots.begin(),slots.end());
    J updated=base;
    size_t dst=1;
    bool before=true;
    for(auto& n:order){
        if(!n.is_number_integer()||n< -1||n>=int(base.size())||!remaining.erase(n.get<int>()))throw std::runtime_error("index");
        if(n==-1){before=false;continue;}
        auto row=base.at(n.get<size_t>());
        if(before)row["beforeQueue"]=true;else row.erase("beforeQueue");
        updated.at(slots.at(dst++))=std::move(row);
    }
    return updated;
}
// Insert in reverse at the front so unrelated events cannot split the sign-in batch.
void enqueueLogin(const std::set<int>& due,bool queueReady){
    auto order=loginOrder(rules);
    for(auto it=order.rbegin();it!=order.rend();++it){
        if(*it==-1){
            if(!flow::started&&queueReady){
                flow::started=true;
                if(!flow::steps.empty())queue.push_front({nullptr,-1});
            }
        }else if(due.contains(*it))queue.push_front({rules.at(*it),0});
    }
}
void saveLoginOrder(const J& request){
    if(flow::running||std::any_of(queue.begin(),queue.end(),[](auto& entry){
        return entry.second==-1||entry.first.value("t",-1)==0;
    }))return notice(tr(L"Wait for sign-in actions to finish",L"Дождитесь завершения действий при входе"));
    if(request.at("base")!=rules||load(ruleKey,J::array())!=rules)throw std::runtime_error("changed");
    auto list=reorderLogin(rules,request.at("order"));
    if(list.dump().size()>150000)throw std::runtime_error("order");
    if(list==rules){sync();return;}
    auto data=dump(list);
    storeText(ruleKey,data);
    if(stored(ruleKey)!=data)throw std::runtime_error("save");
    rules=std::move(list);
    record(L"Pulse",tr(L"Sign-in order saved for next sign-in",L"Порядок сохранён для следующего входа"));
    sync();
}
void schedule(ULONGLONG now){
    if(IsUserAnAdmin())return;
    bool wslReady=inventory.known&&initialized&&schedulesKnown;
    const bool login=firstWindows&&signInSession;
    // Allow time for WSL inventory, but do not hold Windows workflows indefinitely.
    static const ULONGLONG grace=now+15000;
    if(login&&!wslReady&&now<grace)return;
    if(signInSession&&!flow::started&&!firstWindows&&initialized&&schedulesKnown){
        flow::started=true;
        if(!flow::steps.empty())queue.push_back({nullptr,-1});
    }
    if(!login&&rules.empty()&&queue.empty())return;
    if(done(serviceScan)){unitStates=serviceScan.get().get<std::map<string,int>>();}
    if(now>=nextRule){
        nextRule=now+3000;
        SYSTEMTIME tm;GetLocalTime(&tm);
        auto minute=std::format("{:02}:{:02}",tm.wHour,tm.wMinute);
        J check=J::array();
        std::set<int> due;
        for(size_t ruleIndex=0;ruleIndex<rules.size();++ruleIndex){
            auto& r=rules.at(ruleIndex);
            if(!validRule(r)||!r["on"].get<bool>()||!modes::enabled("r",r))continue;
            bool win=r.value("windows",false),first=win?firstWindows:initial;
            auto m=wide(r["machine"]);if(!win&&(!wslReady||!available(m)))continue;
            auto ruleId=r.dump();bool up=win||isUp(m);
            if(up&&(r["t"]==2||r["c"]==3))check.push_back(r);
            auto& state=events[ruleId];
            if(first&&r["t"]==1)state.clock=minute;
            bool fired=eventMatches(r,state,first&&signInSession,woke,up,
                r["t"]==4&&appRunning(wide(r.value("triggerApp",r.value("app","")))),sample.memory,
                up&&unitStates.contains(ruleId)?unitStates[ruleId]:-1,minute,now);
            if(fired&&login&&r.at("t")==0)due.insert(int(ruleIndex));
            else if(fired&&queue.size()<64)queue.push_back({r,0});
        }
        if(login)enqueueLogin(due,initialized&&schedulesKnown);
        if(!check.empty()&&!serviceScan.valid())serviceScan=std::async(std::launch::async,[check](){
            J states=J::object();for(auto& r:check)states[r.dump()]=activeState(r);return states;
        });
        woke=firstWindows=false;if(wslReady)initial=false;
    }
    if(queue.empty()||job.valid()||busyRuntime()||unitBusy()||operation.valid())return;
    if(flow::running)return;
    auto [r,index]=queue.front();queue.pop_front();
    if(index==-1){flow::start(now);return;}
    if(std::find(rules.begin(),rules.end(),r)==rules.end()||!modes::enabled("r",r))return;
    if(r.contains("graph")){
        bool ok=flow::beginChain(r,now);
        recordEvent(L"Pulse",summary(r)+(ok?tr(L" · Started",L" · Запущено"):tr(L" · Skipped",L" · Пропущено")));
        return;
    }
    auto m=wide(r["machine"]);auto title=summary(r);int act=r[index?"next":"a"];
    if(r.value("windows",false)){
        bool ok=true;
        if(act==1){
            auto id=r.at("unit").get<string>();
            if(winState(id)!=0)ok=false;
            else{
                jobName=L"Windows";serviceJob=wide(id);
                job=std::async(std::launch::async,windowsControl,wide(id),true,russian,false);
            }
        }else if(act==2)balloon(title);
        else if(act==3)ok=launchApp(wide(r["app"]));
        else ok=false;
        recordEvent(L"Windows",title+(ok?L" · dispatched":L" · skipped / failed"));
        if(ok&&!index&&r["next"]!=-1)queue.push_front({r,1});
        return;
    }
    if(!available(m))return;
    auto& rt=runtimes.at(m);
    bool ok=true;
    if(index&&r["a"]==0&&rt.state!=Run::Running)ok=false;
    if(rt.paused()||(act!=2&&act!=3&&!controllable(m)))ok=false;
    if(ok)switch(act){
        case 0:ok=power(m,true);break;
        case 1:if(!isUp(m))ok=false;else runUnit(m,service(r));break;
        case 2:balloon(title);break;
        case 3:ok=launchApp(wide(r["app"]));break;
        case 4:case 5:
            jobName=m;
            job=std::async(std::launch::async,script,act==5?0:r["script"].get<int>(),rt.config,russian);break;
        case 6:ok=isUp(m)&&power(m,false);break;
        default:ok=false;
    }
    recordEvent(m,title+(ok?L" · dispatched":L" · skipped / failed"));
    if(ok&&!index&&r["next"]!=-1)queue.push_front({r,1});
}
void editStartup(const J& j){
    if(load(startupKey,J::array())!=startup)throw std::runtime_error("changed");
    auto list=startup;
    int i=j.at("index");
    if(i<0||i>int(list.size())||i>=64)return;
    if(i<int(list.size())&&j.at("old")!=list[i])throw std::runtime_error("stale");
    if(j.contains("entry")){
        auto entry=j.at("entry");
        if(entry.value("on",false))for(auto& step:flow::steps)if(step["kind"]=="app"&&sameWindowsPath(wide(step.at("name")),wide(entry.at("path"))))throw std::runtime_error("duplicate");
        if(!validEntry(entry)){
            // A missing executable may still be disabled or removed.
            if(i==int(list.size()))throw std::runtime_error("app");
            auto disabled=list[i];disabled["on"]=false;
            if(entry!=disabled)throw std::runtime_error("app");
        }
        auto path=wide(entry.at("path"));
        for(int k=0;k<int(list.size());k++)if(i!=k&&!_wcsicmp(wide(list[k].at("path")).c_str(),path.c_str()))
            return notice(tr(L"Already in startup",L"Уже в автозапуске"));
        if(entry["on"]==true){
            LoginLink link;
            if(link.state!=LinkState::Owned)return notice(tr(L"Enable Pulse at sign-in first",L"Сначала включите запуск Pulse при входе"));
            if(!approve(tr(L"Start at sign-in?",L"Запускать при входе?")+wstring(L"\n\n")+path+L"\n+ "+to_wstring(entry["delay"].get<int>())+L" s"))return;
        }
        list[i]=entry;
    }else if(i<int(list.size()))list.erase(i);
    auto data=dump(list);
    if(data.size()>30000)throw std::runtime_error("size");
    storeText(startupKey,data);
    if(stored(startupKey)!=data)throw std::runtime_error("write");
    startup=list;
    recordEvent(L"Windows",tr(L"Startup updated",L"Автозапуск обновлён"));
}
void runStartup(ULONGLONG now){
    if(!loginHandled){
        loginHandled=true;
        if(!signInSession||IsUserAnAdmin())return;
        for(auto& e:startup)if(validEntry(e)&&e["on"]==true&&modes::enabled("a",e))pendingApps[e.dump()]=now+1000ull*e["delay"].get<int>();
    }
    for(auto it=pendingApps.begin();it!=pendingApps.end();){
        if(now<it->second){++it;continue;}
        auto e=J::parse(it->first);
        if(!modes::guarded(modes::entry("a",e))&&modes::defer(now)){++it;continue;}
        it=pendingApps.erase(it);
        if(!modes::enabled("a",e)||std::find(startup.begin(),startup.end(),e)==startup.end()||load(startupKey,J::array())!=startup)continue;
        auto path=wide(e.at("path"));
        if(!appRunning(path))recordEvent(L"Windows",std::filesystem::path(path).filename().wstring()+
            (launchApp(path)?tr(L" · Started",L" · Запущено"):tr(L" · Failed",L" · Ошибка")));
    }
}
bool editProfile(const wstring& m,const J& j,Policy* candidate=nullptr){
    if(!controllable(m))return false;
    auto& rt=runtimes.at(m);auto p=rt.config;
    auto source=stored(L"Runtime/"+m);
    if((!source.empty()&&source!=p.encode())||j.at("revision")!=utf(p.encode()))return false;
    if(candidate){
        p.keep=j.at("keep").get<bool>();p.login=j.at("login").get<bool>();
        if(p.login&&!rt.config.login&&LoginLink{}.state!=LinkState::Owned)return false;
    }
    p.delay=j.at("delay");p.recover=p.keep&&j.at("recover").get<bool>();
    auto& list=j.at("plan");if(!list.is_array()||list.size()>profileLimit)return false;
    std::set<string> seen;wstring additions;
    p.services.clear();
    for(auto& item:list){
        auto id=item.at("id").get<string>();
        auto parsed=service({{"unit",id}});
        if(parsed.empty()||!seen.insert(id).second)return false;
        if(std::none_of(rt.config.services.begin(),rt.config.services.end(),[&](auto& step){return utf(step.unit.id())==id;})){
            if(!unitCatalog[m].contains(id)||!isUp(m))return false;
            additions+=L"\n"+wide(id);
        }
        parsed.front().optional=item.at("optional").get<bool>();p.services.push_back(parsed.front());
    }
    if(candidate){*candidate=p;return p.valid();}
    if(!p.valid()||(!additions.empty()&&!approve(m+tr(L"\nAdd to startup? System units run as Linux root.",L"\nДобавить в автозапуск? Системные службы запускаются от root.")+additions)))return false;
    if(stored(L"Runtime/"+m)!=source||!p.save())return false;
    rt.config=p;record(m,tr(L"Startup updated",L"Автозапуск обновлён"));return true;
}
void poll(){
    try{
        auto now=GetTickCount64();
        if(busy)return;
        if(done(batch::detail)){
            auto line=batch::detail.get();
            information(line.empty()?tr(L"Process unavailable",L"Процесс недоступен"):line);
        }
        if(done(batch::worker))batch::report(batch::worker.get());
        emergency::tick();admin::tick();center::finish();firstRun::tick();workspace::tick();
        updates::tick(now);
        if(done(job)){
            auto msg=job.get();serviceJob.clear();
            if(!queue.empty()&&queue.front().second==1&&
               (msg.ends_with(L" · Failed")||msg.ends_with(L" · Ошибка")||msg==L"Check failed"||
                msg==L"WSL offline"||(jobName==L"Windows"&&!msg.ends_with(L" · Request accepted")&&!msg.ends_with(L" · Запрос принят"))||msg.starts_with(L"Backup ")))queue.pop_front();
            record(jobName,msg);sync();
        }
        modes::pollModes(now);
        if(!center::task.valid()){runStartup(now);flow::tick(now);if(!flow::work.valid())schedule(now);}
        if(done(infoJob))primary.send({{"detail",infoJob.get()}});
        if(done(startupJob))send({{"sources",startupJob.get()}});
        if(done(catalogJob))send({{"catalog",catalogJob.get()}});
        if(done(scmJob)){auto list=scmJob.get();nativeServices=list["rows"];send({{"windows",nativeServices},{"serviceIcons",list["icons"]}});}
        if(primary.visible()&&((view==5&&primary.focus.empty())||(view==6&&nativeServices.is_array()))&&!primary.freeze&&now>=nextScm&&!scmJob.valid()){
            nextScm=now+(view==6?30000:8000);scmJob=std::async(std::launch::async,windowsServices);
        }
        archive::tick(now,primary.visible()&&!primary.freeze);equipment::poll(now);
        if(done(linuxScan)){auto j=linuxScan.get();
            for(auto& d:j)if(d.contains("units")){
                auto& ids=unitCatalog[wide(d["machine"])];ids.clear();
                for(auto& u:d["units"])ids.insert(u["id"].get<string>());
            }
            if(!primary.freeze)primary.send({{"linux",j}});

        }
        bool mainActive=primary.visible()&&!primary.freeze;
        if(!primary.visible())return;
        syncActivity();
        if(now>=nextMetrics&&!snapshot.valid()){
            nextMetrics=now+modes::refresh(interval)*1000;sync();
            if(mainActive&&view<=1){
                if(!sampler)sampler=std::make_shared<Sampler>();
                snapshot=std::async(std::launch::async,[s=sampler,pageId=view,widgets=primary.overviewSensors]{auto data=s->read(pageId==1,pageId==0?widgets:0);data["view"]=pageId;return data;});
            }
        }
        const int period=linuxPeriod(view,primary.wslPanel,!primary.focus.empty());
        if(mainActive&&period&&now>=nextLinux&&!linuxScan.valid()&&inventory.known&&!busyRuntime()&&!job.valid()&&!center::task.valid()){
            nextLinux=now+period;
            bool diskOnly=view==2&&primary.wslPanel==4;
            auto names=inventory.entries;
            bool info=now>=nextInfo;
            if(info)nextInfo=now+30000;
            linuxScan=std::async(std::launch::async,[names,info,diskOnly,tab=view,machine=primary.focus]{
                J a=J::array();
                for(auto& d:names)if(d.running&&eligible(d.name)&&!guestBlocked(d.name)&&(tab<2||tab==6||d.name==machine))
                    a.push_back(diskOnly?diskUsage(d.name):tab==6?startupUnits(d.name):linuxData(d.name,info,info&&tab==2));
                return a;
            });
        }
    } catch(...){notice(L"Data unavailable");}
}
void describeSteps(wstring& details,const J& nodes,int depth=0){
    for(auto& step:nodes)if(step.at("on")==true){
        if(step.at("machine")!=""&&!available(wide(step.at("machine"))))throw std::runtime_error("target");
        details+=L"\n"+wstring(size_t(depth)*3,L' ')+wide(step.at("kind"))+L" · "+wide(step.at("machine"))+L" · "+wide(step.at("name"))+L" "+wide(step.at("args"));
        if(step.at("kind")=="builtin")
            details+=L" · "+wstring(std::array{L"Health check",L"Backup /home",L"Listening ports"}[step.at("script").get<int>()]);
        if(flow::graphOps::group(step.at("kind")))for(auto& part:step.at("parts"))
            describeSteps(details,part.at("graph"),depth+1);
    }
}
void editRules(const J& request,wstring* preview=nullptr){
    auto list=request.at("rules");
    if(request.contains("base")&&request.at("base")!=rules)throw std::runtime_error("changed");
    if(!list.is_array()||list.size()>64||list.dump().size()>150000||load(ruleKey,J::array())!=rules)throw std::runtime_error("rules");
    for(auto& r:list){
        if(std::find(rules.begin(),rules.end(),r)!=rules.end())continue;
        if(r.is_object()&&r.contains("on")&&r.at("on")==false){
            auto enabled=r;enabled["on"]=true;
            if(std::find(rules.begin(),rules.end(),enabled)!=rules.end())continue;
        }
        if(!validRule(r)||(!r.value("windows",false)&&!available(wide(r.at("machine")))))throw std::runtime_error("rule");
        if(r.contains("graph")){
            if(!flow::validChain(r))throw std::runtime_error("graph");
            if(r.at("on")==true){
                wstring details=tr(L"Enable workflow with the following actions?",L"Включить цепочку с этими действиями?");
                details+=L"\n"+summary(r);
                if(r.at("t")==0)details+=tr(L" · Runs at Windows sign-in",L" · Запуск при входе в Windows");
                if(r.at("t")==7)details+=tr(L" · Manual only",L" · Только вручную");
                describeSteps(details,r.at("graph"));
                if(preview)*preview+=L"\n"+details;
                else if(!approve(details))return;
            }
            continue;
        }
        if(r["on"]==true){
            if(r.value("windows",false)&&(r["t"]==2||r["c"]==3||r["a"]==1||r["next"]==1)&&winState(r.at("unit"))<0)
                throw std::runtime_error("service");
            auto prompt=tr(L"Enable this automation?",L"Включить автоматизацию?")+wstring(L"\n\n")+summary(r);
            for(auto k:{"a","next"}){
                int a=r[k];if(a<0)continue;
                prompt+=wstring(L"\n")+std::array{L"Start WSL",L"Start service",L"Notify",L"Launch app",L"Run script",L"Health check",L"Stop WSL"}[a];
                if(a==3)prompt+=L" · "+wide(r["app"]);
                if(a==1)prompt+=L" · "+wide(r["unit"]);
                if(a==4)prompt+=L" · "+wstring(std::array{L"Health check",L"Backup /home",L"Listening ports"}[r["script"].get<int>()]);
            }
            if(preview)*preview+=L"\n"+prompt;
            else if(!approve(prompt))return;
        }
    }
    if(preview)return;
    auto data=dump(list);storeText(ruleKey,data);
    if(stored(ruleKey)!=data)throw std::runtime_error("save");
    rules=list;initial=false;nextRule=0;record(L"Rules",tr(L"Saved",L"Сохранено"));
}
#include "studio.hpp"
void Surface::dispatch(const J& j){
    string type=j.at("cmd");auto m=wide(j.value("machine",""));
    if(type=="cancelDownload"){
        if(center::task.valid()&&center::progress.cancel(j.at("transfer").get<ULONGLONG>()))
            send({{"centerProgress",center::progress.snapshot()}});
        else notice(tr(L"Download finished. Registration cannot be interrupted.",L"Загрузка закончилась. Регистрацию прерывать нельзя."));
        return;
    }
    if(type=="targetCheck"){center::probe(j);return;}
    if(type=="studioLoad"){send({{"studio",studio::layout()}});return;}
    if(type=="studio"){
        try{studio::apply(j);send({{"studioResult",true},{"studio",studio::layout()},{"config",configuration()}});}
        catch(const Prompt&){throw;}
        catch(...){send({{"studioResult",false},{"config",configuration()}});}
        return;
    }
    if(type=="ready"){
        ready=true;
        send({{"version",PULSE_VERSION},{"webRuntime",webRuntime},{"center",center::state()},{"exports",load(L"Exports.v1",J::array())},{"init",load(L"Desktop.v1",J::object())},{"page",targetPage},{"pinned",pinned},{"startupPage",targetPage==3},{"config",configuration()}});
        modes::status();updates::publish();awake::publish();admin::publish();equipment::publish();archive::publish();awake::navigate();nextMetrics=nextLinux=nextInfo=0;return;
    }
    if(!ready)return;
    if(type=="frame"){
        auto action=j.at("action").get<string>();
        if(action=="pin"&&SetWindowPos(window,pinned?HWND_NOTOPMOST:HWND_TOPMOST,0,0,0,0,
             SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE)){
            pinned=!pinned;remember(L"DeskPinned",pinned);send({{"pinned",pinned}});
        }
        if(action=="min")ShowWindow(window,SW_MINIMIZE);
        if(action=="max")ShowWindow(window,IsZoomed(window)?SW_RESTORE:SW_MAXIMIZE);
        if(action=="close")PostMessageW(window,WM_CLOSE,0,0);
        return;
    }
    if(IsUserAnAdmin())return;
    if(type=="serviceEvents"){
        if(!batch::detail.valid()&&nativeServices.is_array())for(auto& row:nativeServices)if(row.at("id")==j.at("unit")){
            batch::detail=std::async(std::launch::async,batch::serviceEvents,wide(row["id"]),wide(row["name"]),russian);break;
        }
        return;
    }
    if(type=="processFolder"||type=="processCommand"){batch::inspect(j,type=="processFolder");return;}
    if(type=="emergency"){emergency::stop(j);return;}
    if(type=="stopOptions"){
        auto field=j.at("field").get<string>();
        if(field!="confirmEmergency"&&field!="manualStop")return;
        bool value=j.at("value");
        if(field=="confirmEmergency"&&!value&&!approve(tr(L"Disable emergency confirmation? Unsaved changes may be lost.",L"Отключить подтверждение? Возможна потеря несохранённых данных.")))return;
        remember(field=="confirmEmergency"?L"ConfirmEmergency":L"ManualStop",value);sync();return;
    }
    if(type=="bootRepair"&&available(m)&&(emergency::bootErrors.contains(m)||stored(L"BootPaused/"+m)==L"yes"||(hasBoot(m)&&stored(L"Hold/"+m)==L"manual"))){
        if(changeBoot(window,m,stored(L"Hold/"+m)==L"manual"?-4:-5))emergency::bootErrors.erase(m);
        scanScheduler();sync();return;
    }
    if(type=="dockerResume"&&emergency::stopping.empty()){
        auto cli=workspace::dockerClient();
        if(cli.empty()||job.valid()||!approve(tr(L"Resume and start Docker Desktop?",L"Снять паузу и запустить Docker Desktop?")))return;
        jobName=L"Docker Desktop";
        job=std::async(std::launch::async,[cli]()->wstring{
            if(!capture(cli,L"docker.exe desktop start --detach",true,true,10000))return L"Docker Desktop · Failed";
            return L"Docker Desktop · OK";
        });
        clearGuest(L"docker-desktop");
        return;
    }
    if(type=="view"){
        int next=std::clamp(j.at("page").get<int>(),0,9);
        bool changed=next!=view;
        int nextPanel=next==2?j.value("wslPanel",-1):-1;
        if(next!=view||m!=focus||nextPanel!=wslPanel)nextScm=nextMetrics=nextLinux=nextInfo=0;
        int sensors=next==0?j.value("overviewSensors",0)&3:0;
        if(sensors!=overviewSensors)nextMetrics=0;
        overviewSensors=sensors;
        wslPanel=nextPanel;
        view=next;
        int tile=j.value("tile",-1);
        previewTile=view==4&&tile>=0&&tile<6?tile:-1;
        sendImages();
        focus=m;interval=std::clamp(j.at("interval").get<int>(),1,10);
        freeze=j.at("freeze").get<bool>();
        if(changed&&view<=1)archive::publish();
        if(changed&&(view==8||view==9)){modes::publish();modes::status();}
        if(persistView&&j.contains("prefs")&&j["prefs"].is_object()){
            auto prefsText=dump(j["prefs"]);if(prefsText.size()<24000&&stored(L"Desktop.v1")!=prefsText)storeText(L"Desktop.v1",prefsText);
        }
        return;
    }
    if(type=="console"){console::handle(j);return;}
    if(type=="dragFile"){workspace::dragOut(m,wide(j.at("folder")));return;}
    if(type=="favorites"){
        if(!bootName(m)||!available(m))return;
        auto keyPath=L"Places/"+m;
        if(j.contains("paths")){
            const auto& paths=j.at("paths");
            if(!paths.is_array()||paths.size()>24||paths.dump().size()>16000)return;
            for(auto& path:paths)if(!path.is_string()||!wide(path).starts_with(L"/")||wide(path).size()>1024)return;
            storeText(keyPath.c_str(),dump(paths));
        }
        send({{"places",load(keyPath.c_str(),J::array())},{"machine",utf(m)}});return;
    }
    if(type=="workspace"){workspace::handle(j,m);return;}
    if(type=="firstRun"){firstRun::handle(j);return;}
    if(type=="graphCache"){archive::handle(j);return;}
    if(type=="permissions"){admin::persistent::manage(j);return;}
    if(type=="adminMode"){admin::toggle(j.at("on").get<bool>());return;}
    if(type=="adminManual"){admin::manual(j);return;}
    if(type=="awake"){awake::handle(j);return;}
    if(type=="pulseUpdate"){updates::handle(j);return;}
    if(type=="timeline"){timeline::handle(j);return;}
    if(type=="agent"){agent::handle(j);return;}
    if(type=="mode"){modes::handle(j);return;}
    if(type=="library"){library::dispatch(j,m);return;}
    if(type=="flow")flow::change(j);
    else if(type=="center"){
        if(flow::running)return notice(tr(L"Wait for the startup sequence",L"Дождитесь завершения очереди"));
        if(workspace::work.valid())return notice(tr(L"Wait for diagnostics",L"Дождитесь окончания диагностики"));
        if(firstRun::child.value)return notice(tr(L"Finish setup first",L"Сначала завершите установку"));
        center::dispatch(j);
    }
    else if(type=="layout")layout(j);
    else if(type=="sources"){
        flow::refresh();nextInfo=nextLinux=0;
    }else if(type=="catalog"){
        if(!catalogJob.valid())catalogJob=std::async(std::launch::async,[]{return appCatalog();});
    }else if(type=="listWindows"){
        if(!scmJob.valid())scmJob=std::async(std::launch::async,windowsServices);
    }else if(type=="refreshServices"){nextInfo=nextLinux=nextScm=0;}
    else if(type=="startup")editStartup(j);
    else if(type=="control"){
        int i=j.at("index");if(i>=0&&i<5&&m==stored(L"ManagedDistribution"))startOperation(StartProfile+i);
    }else if(type=="check"&&available(m)){
        loginLink.emplace();
        configCheck(runtimes.at(m).config,loginLink->state==LinkState::Owned,true);
    }else if(type=="inspectUnit"&&available(m)&&isUp(m)){
        auto unit=service(j);
        if(!unit.empty()&&!infoJob.valid()&&unitCatalog[m].contains(j.at("unit").get<string>())){
            infoJob=std::async(std::launch::async,[m,u=unit.front().unit]{
                auto a=sampleUnit(m,u,false);
                J det={{"id",utf(u.id())},{"machine",utf(m)},{"pid",utf(a.pid)},{"tasks",utf(a.tasks)},
                    {"state",utf(a.state)},{"sub",utf(a.sub)},{"mode",utf(a.startup)}};
                if(a.ram)det["memory"]=*a.ram/1048576.;
                if(a.cpuNs)det["cpuTime"]=*a.cpuNs/1000000000.;
                return det;
            });
        }
    }else if(type=="pinUnit"&&available(m)){
        auto unit=service(j);
        if(!unit.empty()){
            Watch pins;pins.select(m);
            auto id=unit.front().unit.id();
            if(!pins.stars.erase(id)&&unitCatalog[m].contains(utf(id)))pins.stars.insert(id);
            pins.save();if(watch.machine==m)watch=pins;
        }
    }else if(type=="winUnit"&&!job.valid()&&nativeServices.is_array()){
        auto id=j.at("unit").get<string>();bool start=j.at("start");
        for(auto& row:nativeServices)if(row["id"]==id&&
          (start?(row["state"]==SERVICE_STOPPED&&row["mode"]!=SERVICE_DISABLED):
                 (row["state"]==SERVICE_RUNNING&&row["stop"]==true))){
            bool restart=j.value("restart",false)&&!start;
            if(restart&&(admin::protectedName(wide(id))||row["mode"]==SERVICE_DISABLED))return;
            if(admin::active)return admin::service(row,restart?admin::Action::Restart:start?admin::Action::Start:admin::Action::Stop);
            if(approve(wstring(restart?tr(L"Restart service?",L"Перезапустить службу?"):start?tr(L"Start service?",L"Запустить службу?"):tr(L"Stop service?",L"Остановить службу?"))+
                L"\n\n"+wide(row["name"])+L"\n"+wide(id))){
                jobName=L"Windows";
                job=std::async(std::launch::async,windowsControl,wide(id),start,russian,restart);
                nextScm=0;
            }
            break;
        }
    }else if(type=="runManual"){
        const auto index=j.at("index").get<size_t>();
        if(index>=rules.size()||rules.at(index)!=j.at("rule")||rules!=load(ruleKey,J::array()))
            return notice(tr(L"Workflow changed",L"Сценарий изменился"));
        auto candidate=rules.at(index);
        // dispatch owns busy during both the initial request and its confirmed replay.
        if(candidate.at("t")!=7||candidate.at("on")!=true||!flow::validChain(candidate)||
           !modes::enabled("r",candidate)||flow::running||job.valid()||flow::work.valid()||workspace::work.valid()||
           admin::waiting||center::task.valid()||busyRuntime()||unitBusy()||operation.valid()||IsUserAnAdmin())
            return notice(tr(L"Check the workflow, profile and running actions",L"Проверьте сценарий, профиль и выполняющиеся действия"));
        auto prompt=wstring(tr(L"Run once?",L"Выполнить один раз?"))+L"\n"+summary(candidate);
        describeSteps(prompt,candidate.at("graph"));
        if(!approve(prompt))return;
        if(load(ruleKey,J::array())!=rules||index>=rules.size()||rules.at(index)!=candidate||
           !modes::enabled("r",candidate)||!flow::beginChain(candidate,GetTickCount64()))
            return notice(tr(L"Cannot start workflow",L"Не удалось запустить сценарий"));
        if(j.contains("breaks")&&j.at("breaks").is_array()&&j.at("breaks").size()<=100){
            for(auto& point:j.at("breaks"))if(point.is_string()&&point.get<string>().size()<25)flow::stops.insert(point.get<string>());
            if(flow::running&&flow::stops.contains(flow::location(flow::cursor))){
                flow::graphOps::paused=true;flow::graphOps::pauseStart=GetTickCount64();
            }
        }
        recordEvent(L"Pulse",summary(candidate)+tr(L" · Manual start",L" · Запуск вручную"));sync();
    }else if(type=="loginOrder")saveLoginOrder(j);
    else if(type=="rules")editRules(j);
    else if(type=="lang"){if(russian!=j.at("ru").get<bool>())command(Language);}
    else if(type=="widget")command(Widget);
    else if(type=="login")setupAction(AccountInfo);
    else if(type=="pulse"){
        if(!setup.step){
            loginLink.emplace();
            if(loginLink->state==LinkState::Owned&&(!flow::steps.empty()||std::any_of(startup.begin(),startup.end(),[](auto& e){return e.value("on",false);})||std::any_of(runtimes.begin(),runtimes.end(),[](auto& pair){return pair.second.config.login;}))){
                notice(tr(L"Disable startup apps and distribution sign-in first.",L"Сначала отключите автозапуск приложений и дистрибутивов."));
            }else setupAction(StageLink);
        }
    }
    else if(type=="support")command(Support);
    else if(type=="repository")launch(L"https://github.com/Lujker/wsl-pulse");
    else if(type=="releases")launch(L"https://github.com/Lujker/wsl-pulse/releases");
    else if(type=="browse"){
        wchar_t file[MAX_PATH]{};OPENFILENAMEW of{};of.lStructSize=sizeof(of);of.hwndOwner=window;
        of.lpstrFile=file;of.nMaxFile=MAX_PATH;of.lpstrFilter=L"Application\0*.exe\0\0";
        of.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST;
        if(GetOpenFileNameW(&of)&&localApp(file))send({{"app",utf(file)}});
    }else if(type=="process"){
        batch::dispatch(j);
    }else if(available(m)){
        bool ok=false;
        if(type=="profile"){
            ok=editProfile(m,j);if(ok)send({{"saved",utf(m)}});
        }
        if(type=="boot"&&runtimes.at(m).paused()&&j.at("delay")!=-1)return notice(tr(L"Resume before enabling boot",L"Сначала снимите паузу"));
        if(type=="boot"&&schedulesKnown&&!searching.valid()&&bootName(m)){
            int delay=j.at("delay");
            if(((delay==-1&&hasBoot(m))||((delay==0||delay==15||delay==30||delay==60||delay==120)&&controllable(m)))&&
               approve(m+(delay<0?tr(L"\nRemove Pulse boot task?",L"\nУдалить задачу Pulse?"):
                 tr(L"\nStart WSL before sign-in? Requires administrator approval. Remove this task before uninstalling Pulse.",
                    L"\nЗапускать WSL до входа? Потребуются права администратора. Удалите задачу перед удалением Pulse.")))){
                ok=changeBoot(window,m,delay);scanScheduler();
            }
        }
        if(type=="start"||type=="keep")ok=policy(m,type=="keep",j.at("value"));
        if(type=="power"||type=="restart"){
            if((type=="restart"||!j.at("start").get<bool>())&&std::any_of(console::sessions.begin(),console::sessions.end(),[&](const auto& pair){
                return pair.second->machine==m&&!pair.second->finished;
            })&&!approve(m+tr(L"\nThis will end the open terminal sessions and their processes. Continue?",L"\nОткрытые сеансы терминала и их процессы завершатся. Продолжить?")))return;
            int pause=j.value("pause",setting(L"ManualStop",1)?-1:0);
            if(pause!=0&&pause!=30&&pause!=60&&pause!=-1&&pause!=-2)return;
            if(view==9&&type=="power"&&j.at("start")==false){
                auto& p=runtimes.at(m).config;
                if(modes::guarded(modes::mid(m))||modes::necessary(p))return notice(tr(L"Protected",L"Защищено"));
            }
            if(type=="power"&&j.at("start")==false&&pause==-2&&!policy(m,true,false))return;
            ok=power(m,j.at("start"),type=="restart");
            if(ok&&type=="power"&&j.at("start")==false){
                if(view==9)modes::measure(GetTickCount64());
                if(pause&&pause!=-2)runtimes.at(m).holdFor(pause);
                if(pause==-1)emergency::scheduleBoot(m,true);
                std::erase_if(queue,[&](auto& queued){return queued.first.value("machine","")==utf(m);});
            }
        }
        if(type=="unit"&&controllable(m)&&isUp(m)){
            auto steps=service(j);
            bool restart=j.value("restart",false);
            auto verb=restart?tr(L"Restart",L"Перезапустить"):j.at("start")==true?tr(L"Start",L"Запустить"):tr(L"Stop",L"Остановить");
            if(!steps.empty()&&approve(m+L"\n"+steps[0].unit.id()+L" · "+verb+
                (steps[0].unit.user?L"":tr(L"\nUses Linux root.",L"\nВыполняется от root в Linux.")))){
                steps[0].action=restart?Change::Restart:j.at("start")==true?Change::Start:Change::Stop;
                runUnit(m,steps);ok=true;
            }
        }
        if(!ok)notice(tr(L"Action cancelled or blocked. Check Startup and pending jobs.",L"Действие отменено или недоступно. Проверьте запуск и активные операции."));
    }
    sync();
}
void Surface::shutdown(){
    console::closeAll();
    ready=false;
    inbox.clear();initialUrl.clear();
    if(controller)controller->Close();
    web.Reset();controller.Reset();pending=nullptr;challenge.clear();accepted.clear();focus.clear();view=1;freeze=false;
    if(window){auto hwnd=window;window=nullptr;DestroyWindow(hwnd);}
}
void Surface::bounds(){
    if(!window||!controller)return;
    RECT r{};GetClientRect(window,&r);
    // Keep a client-coloured resize target outside the child WebView.
    if(!IsZoomed(window)&&r.right>8&&r.bottom>8)InflateRect(&r,-4,-4);
    controller->put_Bounds(r);
}
LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_NCCREATE)SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    auto surface=reinterpret_cast<Surface*>(GetWindowLongPtrW(h,GWLP_USERDATA));
    return surface?surface->message(h,msg,wp,lp):DefWindowProcW(h,msg,wp,lp);
}
LRESULT Surface::message(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_NCCALCSIZE){
        if(!wp)return 0;
        auto& rc=reinterpret_cast<NCCALCSIZE_PARAMS*>(lp)->rgrc[0];
        if(IsZoomed(h)){
            MONITORINFO mi{sizeof(mi)};
            if(GetMonitorInfoW(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),&mi))rc=mi.rcWork;
        }
        return 0;
    }
    if(msg==WM_NCACTIVATE)return DefWindowProcW(h,msg,wp,-1);
    if(msg==WM_NCPAINT)return 0;
    if(msg==WM_ERASEBKGND){
        RECT rc{};GetClientRect(h,&rc);
        FillRect(reinterpret_cast<HDC>(wp),&rc,reinterpret_cast<HBRUSH>(GetClassLongPtrW(h,GCLP_HBRBACKGROUND)));
        return 1;
    }
    if(msg==WM_NCHITTEST){
        if(IsZoomed(h))return HTCLIENT;
        RECT rc{};GetWindowRect(h,&rc);
        int x=short(LOWORD(lp)),y=short(HIWORD(lp));
        bool l=x<rc.left+4,r=x>=rc.right-4,t=y<rc.top+4,b=y>=rc.bottom-4;
        if(t||b){
            if(x<rc.left+12)return t?HTTOPLEFT:HTBOTTOMLEFT;
            if(x>=rc.right-12)return t?HTTOPRIGHT:HTBOTTOMRIGHT;
            return t?HTTOP:HTBOTTOM;
        }
        return l?HTLEFT:r?HTRIGHT:HTCLIENT;
    }
    if(msg==WM_SIZE){bounds();if(controller)controller->put_IsVisible(wp!=SIZE_MINIMIZED);return 0;}
    if(msg==WM_GETMINMAXINFO){reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize={660,540};return 0;}
    if(msg==WM_SETFOCUS&&controller){controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);return 0;}
    if(msg==WM_TIMER&&wp==console::timer){console::pump();return 0;}
    if(msg==WM_CLOSE){
        if(console::active()){ShowWindow(h,SW_HIDE);return 0;}
        if(!IsZoomed(h)&&!IsIconic(h)){
            RECT r{};GetWindowRect(h,&r);remember(L"DeskWidth",r.right-r.left);remember(L"DeskHeight",r.bottom-r.top);
        }
        shutdown();return 0;
    }
    if(msg==WM_APP+88){failed=true;shutdown();MessageBoxW(nullptr,L"WebView2 initialization failed.",L"WSL Pulse",MB_ICONERROR);return 0;}
    if(msg==WM_APP+89){
        if(inbox.empty()||busy)return 0;
        auto request=std::move(inbox.front());inbox.pop_front();
        if(ready||request["cmd"]=="ready"){
            busy=true;
            try{
                if(request.value("cmd","")=="answer"){
                    if(!pending.is_null()&&request.at("serial")==serial&&GetTickCount64()<expires){
                        auto original=std::move(pending);pending=nullptr;
                        if(request.at("yes")==true){
                            accepted=challenge;
                            request=std::move(original);
                            dispatch(request);
                        }else if(original.value("cmd","")=="studio")send({{"studioResult",false}});
                        else sync();
                    }else {send({{"studioResult",false}});notice(tr(L"Confirmation expired",L"Время подтверждения истекло"));}
                }else dispatch(request);
            }catch(const Prompt& prompt){
                // Keep the validated request in the host. A reply can only replay that request once.
                pending=std::move(request);challenge=prompt.text;expires=GetTickCount64()+120000;
                J review={{"prompt",utf(challenge)},{"serial",++serial}};
                if(pending.value("cmd","")=="center"&&center::installOp(pending.value("op","")))review["installationReview"]=pending;
                send(review);
            }catch(...){notice(tr(L"Unable to apply changes. Check the selected values.",L"Проверьте выбранные значения."));sync();}
            accepted.clear();busy=false;
            if(window&&!inbox.empty())PostMessageW(window,WM_APP+89,0,0);
        }
        return 0;
    }
    return DefWindowProcW(h,msg,wp,lp);
}
HRESULT Surface::attach(HWND h,ICoreWebView2Controller* c){
    controller=c;auto hr=c->get_CoreWebView2(&web);if(FAILED(hr))return hr;
    ComPtr<ICoreWebView2Settings> settings;
    if(SUCCEEDED(web->get_Settings(&settings))){
        ComPtr<ICoreWebView2Settings9> frame;
        if(SUCCEEDED(settings.As(&frame)))frame->put_IsNonClientRegionSupportEnabled(TRUE);
        settings->put_AreDevToolsEnabled(FALSE);settings->put_AreDefaultContextMenusEnabled(FALSE);
        settings->put_AreHostObjectsAllowed(FALSE);settings->put_IsStatusBarEnabled(FALSE);
        settings->put_AreDefaultScriptDialogsEnabled(FALSE);
    }
    EventRegistrationToken t{};
    if(FAILED(web->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
        [this](ICoreWebView2*,ICoreWebView2NavigationStartingEventArgs* a)->HRESULT{
            LPWSTR u{};a->get_Uri(&u);

            // NavigateToString bootstraps the packaged document using a data URI.
            if(u&&initialUrl.empty()&&(!wcscmp(u,L"about:blank")||
                std::wstring_view(u).starts_with(L"data:text/html;charset=utf-8;base64,")))initialUrl=u;
            else a->put_Cancel(TRUE);
            CoTaskMemFree(u);return S_OK;
        }).Get(),&t)))return E_FAIL;
    web->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(
        [](ICoreWebView2*,ICoreWebView2NewWindowRequestedEventArgs* a)->HRESULT{return a->put_Handled(TRUE);}).Get(),&t);
    web->add_PermissionRequested(Callback<ICoreWebView2PermissionRequestedEventHandler>(
        [](ICoreWebView2*,ICoreWebView2PermissionRequestedEventArgs* a)->HRESULT{return a->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);}).Get(),&t);
    if(FAILED(web->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(
        [this,h](ICoreWebView2*,ICoreWebView2WebMessageReceivedEventArgs* args)->HRESULT{
            LPWSTR source{},raw{};args->get_Source(&source);

            if(h==window&&source&&!initialUrl.empty()&&(!wcscmp(source,L"about:blank")||initialUrl==source)&&
               SUCCEEDED(args->get_WebMessageAsJson(&raw))&&raw&&wcslen(raw)<320000){
                auto j=J::parse(utf(raw),nullptr,false);
                if(j.is_object()&&inbox.size()<64){
                    if(j["cmd"]=="workspace"&&j.contains("op")&&j["op"]=="fileop"&&j.contains("action")&&j["action"]=="import"){
                        j.erase("source");
                        ComPtr<ICoreWebView2WebMessageReceivedEventArgs2> a2;
                        ComPtr<ICoreWebView2ObjectCollectionView> extra;
                        ComPtr<IUnknown> obj;ComPtr<ICoreWebView2File> dropped;UINT32 count{};LPWSTR filePath{};
                        if(SUCCEEDED(args->QueryInterface(IID_PPV_ARGS(&a2)))&&SUCCEEDED(a2->get_AdditionalObjects(&extra))&&extra&&
                           SUCCEEDED(extra->get_Count(&count))&&count==1&&SUCCEEDED(extra->GetValueAtIndex(0,&obj))&&obj&&
                           SUCCEEDED(obj.As(&dropped))&&SUCCEEDED(dropped->get_Path(&filePath))&&filePath)j["source"]=utf(filePath);
                        CoTaskMemFree(filePath);
                    }
                    if(j.contains("cmd")&&j["cmd"]=="ready")inbox.push_front(std::move(j));else inbox.push_back(std::move(j));
                    PostMessageW(h,WM_APP+89,0,0);
                }
            }
            CoTaskMemFree(source);CoTaskMemFree(raw);return S_OK;
        }).Get(),&t)))return E_FAIL;
    ComPtr<ICoreWebView2Controller4> drops;
    if(SUCCEEDED(controller.As(&drops)))drops->put_AllowExternalDrop(TRUE);
    bounds();c->put_IsVisible(TRUE);
    auto module=GetModuleHandleW(nullptr);auto res=FindResourceW(module,MAKEINTRESOURCEW(101),RT_RCDATA);
    auto bytes=LockResource(LoadResource(module,res));if(!bytes)return E_FAIL;
    auto html=wide(string(static_cast<const char*>(bytes),SizeofResource(module,res)));
    auto resourceText=[&](int id){
        auto r=FindResourceW(module,MAKEINTRESOURCEW(id),RT_RCDATA);
        auto p=LockResource(LoadResource(module,r));
        return p?wide(string(static_cast<const char*>(p),SizeofResource(module,r))):wstring{};
    };
    auto at=html.find(L"</head>");
    if(at==wstring::npos)return E_FAIL;
    html.insert(at,L"<style>"+resourceText(108)+L"</style><script>\n"+resourceText(106)+L"\n"+resourceText(107)+L"\n</script>");
    html.insert(at,L"<script>\n"+resourceText(111)+L"\n</script>");
    return web->NavigateToString(html.c_str());
}
bool Surface::show(int target){
    if(IsUserAnAdmin())return false;
    targetPage=target;
    if(window){
        if(!IsWindowVisible(window))ShowWindow(window,SW_SHOW);
        if(IsIconic(window))ShowWindow(window,SW_RESTORE);
        SetForegroundWindow(window);if(target>=0)send({{"page",target},{"scope",utf(focus)},{"startupPage",target==3}});return true;
    }
    auto instance=GetModuleHandleW(nullptr);
    WNDCLASSW cls{};cls.hInstance=instance;cls.lpfnWndProc=proc;cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    cls.lpszClassName=L"WslPulseMain";cls.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));
    static auto brush=CreateSolidBrush(RGB(30,30,31));cls.hbrBackground=brush;RegisterClassW(&cls);
    RECT work{};SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    int w=std::min<int>(setting(L"DeskWidth",MulDiv(1080,dpi,96)),work.right-work.left);
    int h=std::min<int>(setting(L"DeskHeight",MulDiv(850,dpi,96)),work.bottom-work.top);
    window=CreateWindowExW(0,cls.lpszClassName,L"WSL Pulse",WS_POPUP|WS_THICKFRAME|WS_SYSMENU|WS_MINIMIZEBOX|WS_MAXIMIZEBOX|WS_CLIPCHILDREN,
        (work.left+work.right-w)/2,(work.top+work.bottom-h)/2,w,h,nullptr,nullptr,instance,this);
    if(!window)return false;
    BOOL dark=TRUE;DwmSetWindowAttribute(window,20,&dark,sizeof(dark));
    COLORREF gray=RGB(30,30,31);
    DwmSetWindowAttribute(window,35,&gray,sizeof(gray));
    constexpr COLORREF noBorder=0xfffffffe; // DWMWA_COLOR_NONE
    DwmSetWindowAttribute(window,34,&noBorder,sizeof(noBorder));
    SetWindowPos(window,nullptr,0,0,0,0,SWP_FRAMECHANGED|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER);
    if(pinned)SetWindowPos(window,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    ShowWindow(window,SW_SHOW);SetForegroundWindow(window);
    PWSTR folder{};
    if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&folder))){shutdown();return false;}
    wstring data=wstring(folder)+L"\\WSL Pulse\\WebView";
#ifdef PULSE_TEST
    data+=L"-Test";
#endif
    CoTaskMemFree(folder);
    auto hr=CreateCoreWebView2EnvironmentWithOptions(nullptr,data.c_str(),nullptr,
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
        [this,h=window](HRESULT result,ICoreWebView2Environment* env)->HRESULT{
            if(h!=window)return S_OK;
            webRuntime.clear();
            PWSTR version{};
            if(SUCCEEDED(result)&&env&&SUCCEEDED(env->get_BrowserVersionString(&version))&&version)
                webRuntime=utf(version);
            CoTaskMemFree(version);
            if(FAILED(result)||!env||FAILED(env->CreateCoreWebView2Controller(h,
                Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                [this,h](HRESULT status,ICoreWebView2Controller* c)->HRESULT{
                    if(h==window&&(FAILED(status)||!c||FAILED(attach(h,c))))PostMessageW(h,WM_APP+88,0,0);
                    return S_OK;
                }).Get())))PostMessageW(h,WM_APP+88,0,0);
            return S_OK;
        }).Get());
    if(FAILED(hr)){shutdown();return false;}
    return true;
}
bool show(int target){return primary.show(target);}
void requestControl(int id){
    if(id==Status){startOperation(id);return;}
    if(!primary.window)return;
    primary.inbox.push_back({{"cmd","control"},{"machine",utf(stored(L"ManagedDistribution"))},{"index",id-StartProfile}});
    if(ready)PostMessageW(window,WM_APP+89,0,0);
}
void shutdown(){archive::detach();archive::file.reset();timeline::flush();primary.shutdown();}
}
