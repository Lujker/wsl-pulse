// Owned by the tray thread. Closing the dashboard must not cancel an active timer.
namespace awake {
using center::require;
constexpr auto storage=L"Awake.v1";
constexpr int maxMinutes=365*24*60;
long long now(){return static_cast<long long>(Runtime::clockSeconds())-11644473600LL;}
struct Rule {
    int mode=0,minutes=60;
    long long until=0; // 0 off, -1 indefinite, otherwise UTC expiry in seconds.
    bool active(long long t)const{return until==-1||until>t;}
    J json()const{return {{"mode",mode},{"minutes",minutes},{"until",until}};}
};
struct Plan {
    std::array<Rule,2> rules{};
    J json()const{return J::array({rules[0].json(),rules[1].json()});}
    EXECUTION_STATE flags(long long t,bool unlocked)const{
        EXECUTION_STATE mask=ES_CONTINUOUS;
        if(rules[0].active(t)||rules[1].active(t))mask|=ES_SYSTEM_REQUIRED;
        if(rules[1].active(t)&&unlocked)mask|=ES_DISPLAY_REQUIRED;
        return mask;
    }
    bool expire(long long t){
        bool changed=false;
        for(auto& rule:rules)if(rule.until>0&&rule.until<=t){rule.until=0;changed=true;}
        return changed;
    }
    static Plan decode(const J& input,long long t){
        Plan result;require(input.is_array()&&input.size()==2);
        for(int i=0;i<2;++i){
            auto& x=input.at(i);
            require(modes::integer(x.at("mode"),0,2)&&modes::integer(x.at("minutes"),1,maxMinutes));
            auto& end=x.at("until");
            require(end.is_number_integer()&&end>=-1&&end<=t+60LL*maxMinutes);
            require(end==0||(x.at("mode")==0?end==-1:end>0));
            result.rules[i]={x.at("mode").get<int>(),x.at("minutes").get<int>(),end.get<long long>()};
        }
        return result;
    }
    void edit(const J& input,long long t){
        require(modes::integer(input.at("index"),0,1)&&input.at("enabled").is_boolean());
        auto& item=rules[input.at("index").get<size_t>()];
        if(input.at("enabled")==false){item.until=0;return;}
        require(modes::integer(input.at("mode"),0,2));
        int kind=input.at("mode");
        auto next=item;
        next.mode=kind;next.until=-1;
        if(kind==1){
            require(modes::integer(input.at("minutes"),1,maxMinutes));
            next.minutes=input.at("minutes");
            next.until=t+next.minutes*60LL;
        }else if(kind==2){
            auto& end=input.at("until");
            require(end.is_number_integer()&&end>t&&end<=t+26*3600);
            next.until=end.get<long long>();
        }
        item=next;
    }
};
Plan currentPlan;
bool unlocked=false,registered=false,failedRequest=false,failedSave=false;
EXECUTION_STATE applied=ES_CONTINUOUS;
ULONGLONG retryAt{},sessionCheck{};
bool sessionUnlocked(){
    LPWSTR raw{};DWORD bytes{};
    if(!WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE,WTS_CURRENT_SESSION,WTSSessionInfoEx,&raw,&bytes))return false;
    auto info=reinterpret_cast<WTSINFOEXW*>(raw);
    bool active=bytes>=sizeof(WTSINFOEXW)&&info->Level==1&&
        info->Data.WTSInfoExLevel1.SessionState==WTSActive&&
        info->Data.WTSInfoExLevel1.SessionFlags==WTS_SESSIONSTATE_UNLOCK;
    WTSFreeMemory(raw);return active;
}
void publish(){
    send({{"awake",{{"rules",currentPlan.json()},{"unlocked",unlocked},{"failed",failedRequest},{"notSaved",failedSave}}}});
}
void save(){
    auto text=dump(currentPlan.json());storeText(storage,text);
    failedSave=stored(storage)!=text;
}
void refresh(bool notify=false,bool force=false){
    auto t=now();
    if(currentPlan.expire(t)){save();notify=true;}
    auto desired=currentPlan.flags(t,unlocked);
    if(force||desired!=applied||failedRequest){
        if(!force&&failedRequest&&GetTickCount64()<retryAt){if(notify)publish();return;}
        bool error=SetThreadExecutionState(desired)==0;
        if(error!=failedRequest)notify=true;
        failedRequest=error;
        if(!error)applied=desired;
        else retryAt=GetTickCount64()+5000;
    }
    if(notify)publish();
}
void session(bool active){
    if(unlocked==active)return;
    unlocked=active;refresh(true,true);
}
void tick(){
    if(!registered&&currentPlan.rules[1].until&&GetTickCount64()>=sessionCheck){
        sessionCheck=GetTickCount64()+5000;
        registered=WTSRegisterSessionNotification(panel,NOTIFY_FOR_THIS_SESSION)!=FALSE;
        session(sessionUnlocked());
    }
    if(currentPlan.rules[0].until||currentPlan.rules[1].until||failedRequest)refresh();
}
void start(){
    try{currentPlan=Plan::decode(load(storage,Plan{}.json()),now());}
    catch(...){currentPlan=Plan{};failedSave=true;}
    registered=WTSRegisterSessionNotification(panel,NOTIFY_FOR_THIS_SESSION)!=FALSE;
    unlocked=sessionUnlocked();
    refresh();
}
void stop(){
    if(registered)WTSUnRegisterSessionNotification(panel);
    if(applied!=ES_CONTINUOUS||failedRequest)SetThreadExecutionState(ES_CONTINUOUS);
    registered=false;applied=ES_CONTINUOUS;
}
void handle(const J& request){
    if(request.at("op")=="read"){refresh(true);return;}
    require(request.at("op")=="set");
    auto next=currentPlan;next.edit(request,now());currentPlan=next;
    save();refresh(true,true);
    int index=request.at("index");auto& r=currentPlan.rules[index];
    auto detail=r.until<0?wstring(tr(L"Indefinite",L"Без ограничения")):r.until==0?wstring(tr(L"Off",L"Выключено")):
        to_wstring((r.until-now()+59)/60)+tr(L" min",L" мин");
    recordEvent(index?tr(L"Display",L"Экран"):tr(L"Keep awake",L"Сон"),detail+
        (failedRequest||failedSave?tr(L" · Error",L" · Ошибка"):tr(L" · OK",L" · Готово")));
}

HMENU root{},children[2]{};
bool openSettings=false;
constexpr int durations[]={15,30,60,120,240};
wstring title(int index,long long t){
    auto& r=currentPlan.rules[index];
    wstring name=index?tr(L"Keep display on",L"Не отключать экран"):tr(L"Keep awake",L"Не усыплять ПК");
    name+=L"  ·  ";
    if(!r.active(t))return name+tr(L"Off",L"Выкл.");
    if(failedRequest)return name+tr(L"Error",L"Ошибка");
    if(index&&!unlocked)name+=tr(L"Locked · ",L"Заблокировано · ");
    if(r.until<0)return name+tr(L"Indefinite",L"Без ограничения");
    auto left=r.until-t;
    return name+std::format(L"{:02}:{:02}:{:02}",left/3600,left/60%60,left%60);
}
UINT positions[2]{};
long long lastTime{};
void updateMenu(){
    if(!root)return;
    auto t=now();if(lastTime==t)return;lastTime=t;
    for(int i=0;i<2;++i){
        auto labelText=title(i,t);
        MENUITEMINFOW item{sizeof(item)};item.fMask=MIIM_STRING;item.dwTypeData=labelText.data();
        SetMenuItemInfoW(root,positions[i],TRUE,&item);
        auto& r=currentPlan.rules[i];
        int markedItem=!r.active(t)?0:r.until==-1?1:-1;
        for(int j=0;j<5;++j)if(r.until>t&&r.mode==1&&r.minutes==durations[j])markedItem=2+j;
        for(int j=0;j<=6;++j)CheckMenuItem(children[i],5200+i*10+j,MF_BYCOMMAND|(markedItem==j?MF_CHECKED:MF_UNCHECKED));
    }
}
void menuItems(HMENU m){
    root=m;lastTime=0;
    for(int i=0;i<2;++i){
        auto sub=children[i]=CreatePopupMenu();auto base=5200+i*10;
        AppendMenuW(sub,MF_STRING,base,tr(L"Off",L"Выключить"));
        AppendMenuW(sub,MF_STRING,base+1,tr(L"Indefinitely",L"Без ограничения"));
        AppendMenuW(sub,MF_SEPARATOR,0,nullptr);
        for(int j=0;j<5;++j){
            int d=durations[j];auto text=d<60?to_wstring(d)+tr(L" min",L" мин"):to_wstring(d/60)+tr(L" h",L" ч");
            AppendMenuW(sub,MF_STRING,base+2+j,text.c_str());
        }
        AppendMenuW(sub,MF_STRING,base+7,tr(L"Custom timer…",L"Свой таймер…"));
        positions[i]=GetMenuItemCount(m);
        AppendMenuW(m,MF_POPUP,reinterpret_cast<UINT_PTR>(sub),title(i,now()).c_str());
    }
    updateMenu();
}
void navigate(){
    if(openSettings&&primary.ready){primary.send({{"awakeSettings",true}});openSettings=false;}
}
J choice(int id){
    int traySlot=id%10;
    require(id>=5200&&id<5220&&traySlot<7);
    return {{"op","set"},{"index",(id-5200)/10},{"enabled",traySlot!=0},{"mode",traySlot>=2?1:0},{"minutes",traySlot>=2?durations[traySlot-2]:60}};
}
void picked(int id){
    if(id%10==7){openSettings=true;if(show(4))navigate();else openSettings=false;}
    else if(id%10<7)handle(choice(id));
}
} // namespace awake
