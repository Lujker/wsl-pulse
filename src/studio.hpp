// Included by desktop.hpp. Layout data is inert. Only validated Pulse settings drive execution.
namespace studio {
constexpr wchar_t storage[]=L"CanvasStudio.v1";
J layout(){
    auto data=load(storage,J::object());
    return data.is_object()?data:J::object();
}
void check(bool value){if(!value)throw std::runtime_error("studio");}
void apply(const J& j){
    const auto& board=j.at("layout");
    auto previous=layout();
    check(board.is_object()&&board.at("v")==6&&board.at("nodes").is_array()&&board.at("links").is_array()
        &&board.at("nodes").size()<=2048&&board.at("links").size()<=4096&&board.dump().size()<=420000);
    const auto revision=previous.value("token",0ull);
    check(j.at("token")==revision&&revision<9007199254740991ull);
    const auto& nextRules=j.at("rules");
    const auto& nextQueue=j.at("steps");
    const auto& plans=j.at("plans");
    check(plans.is_array()&&plans.size()<=128&&rules==j.at("base")&&flow::steps==j.at("old"));
    bool rulesChanged=rules!=nextRules,queueChanged=flow::steps!=nextQueue;
    wstring prompt;
    std::map<wstring,Policy> updates;
    if(rulesChanged||queueChanged||!plans.empty()){
        check(!flow::running&&!flow::work.valid()&&!setup.step&&!IsUserAnAdmin());
        if(rulesChanged){
            prompt+=tr(L"\nWorkflows",L"\nСценарии");
            editRules(j,&prompt);
        }
        if(queueChanged)flow::save(j,&prompt);
        for(auto& row:plans){
            auto name=wide(row.at("name"));Policy candidate;
            check(!updates.contains(name)&&editProfile(name,row,&candidate));
            prompt+=L"\n\n"+name+tr(L"\nSign-in / keep / recover · ",L"\nВход / удержание / восстановление · ");
            for(bool flag:{candidate.login,candidate.keep,candidate.recover})prompt+=flag?L"+ ":L"− ";
            prompt+=L" · "+to_wstring(candidate.delay)+L" s";
            prompt+=tr(L"\nStartup plan (system units run as root)",L"\nПлан запуска (системные юниты от root)");
            for(auto& step:candidate.services)prompt+=L"\n"+step.unit.id()+(step.optional?L" · ?":L"");
            updates.emplace(name,std::move(candidate));
        }
        check(approve(tr(L"Apply automation changes?",L"Применить изменения автоматизаций?")+prompt));
    }
    check(load(ruleKey,J::array())==rules&&load(flow::seqKey,J::array())==flow::steps&&layout()==previous);
    // Stage all writes after validation and confirmation. Roll back verified writes if a later one fails.
    struct Write{wstring name,before,after;};
    std::vector<Write> writes;
    auto stage=[&](const wstring& name,wstring value){writes.push_back({name,stored(name),std::move(value)});};
    if(rulesChanged)stage(ruleKey,dump(nextRules));
    if(queueChanged)stage(flow::seqKey,dump(nextQueue));
    for(auto& [name,candidate]:updates)stage(L"Runtime/"+name,candidate.encode());
    auto data=board;data["token"]=revision+1;stage(storage,dump(data));
    size_t written=0;
    try{
        for(auto& item:writes){
            check(item.before==stored(item.name));
            storeText(item.name,item.after);check(stored(item.name)==item.after);++written;
        }
    }catch(...){
        while(written){
            auto& item=writes[--written];
            if(stored(item.name)==item.after)storeText(item.name,item.before);
        }
        throw;
    }
    if(rulesChanged){rules=nextRules;initial=false;nextRule=0;}
    if(queueChanged){flow::steps=nextQueue;flow::outcome.clear();}
    for(auto& [name,candidate]:updates){
        auto& rt=runtimes.at(name);bool changed=rt.config.keep!=candidate.keep;rt.config=candidate;
        if(!changed||rt.paused())continue;
        if(candidate.keep)rt.resume();
        else {rt.armed=false;rt.lease.reset();rt.state=Run::Idle;}
    }
    recordEvent(L"Pulse",tr(L"Automation board saved",L"Доска автоматизаций сохранена"));
    nextInfo=nextScan=nextLinux=0;
}
}
