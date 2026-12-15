// Stored copies are inert. Only the normal startup / sequence editors may commit them.
namespace library {
using center::require;
J planOf(const Policy& p){
    J units=J::array();
    for(auto& step:p.services)units.push_back({{"id",utf(step.unit.id())},{"optional",step.optional}});
    return {{"plan",units},{"delay",p.delay},{"recover",p.recover}};
}
bool validPlan(const J& value){
    try{
        if(!value.is_object()||value.size()!=3||!value.at("delay").is_number_integer()||
           value.at("delay")<0||value.at("delay")>300||!value.at("recover").is_boolean())return false;
        auto& units=value.at("plan");
        if(!units.is_array()||units.size()>profileLimit)return false;
        std::set<string> ids;
        for(auto& step:units){
            auto id=step.at("id").get<string>();
            auto parsed=service({{"unit",id}});
            if(step.size()!=2||!step.at("optional").is_boolean()||!ids.insert(id).second||
               parsed.size()!=1||utf(parsed.front().unit.id())!=id)return false;
        }
        return true;
    }catch(...){return false;}
}
bool validSequence(const J& value){
    if(!value.is_array()||value.size()>64||value.dump().size()>100000)return false;
    for(auto& step:value){
        if(!step.is_object())return false;
        for(auto k:{"name","machine","kind","origin","args","gate"})
            if(!step.contains(k)||!step.at(k).is_string()||!flow::textOK(step.at(k).get<string>()))return false;
        for(auto k:{"limit","timeout","delay"})
            if(!step.contains(k)||!step.at(k).is_number_integer()||step.at(k)<0||step.at(k)>65535)return false;
        for(auto k:{"on","skip"})if(!step.contains(k)||!step.at(k).is_boolean())return false;
    }
    return true;
}
bool validName(const string& label){
    auto w=wide(label);
    return !w.empty()&&w.size()<=48&&w.front()>L' '&&w.back()>L' '&&
        std::none_of(w.begin(),w.end(),[](wchar_t c){return c<32;});
}
J revise(J shelf,const J& request,bool sequence){
    auto valid=sequence?validSequence:validPlan;
    require(shelf.at("schema")==1&&shelf.at("revision").is_number_unsigned()&&valid(shelf.at("original")));
    auto& copies=shelf.at("copies");
    require(copies.is_array()&&copies.size()<=24);
    for(auto& row:copies)require(validName(row.at("label"))&&valid(row.at("value")));
    auto op=request.at("op").get<string>();
    if(op=="read")return shelf;
    require(request.at("revision")==shelf.at("revision"));
    auto name=request.at("label").get<string>();require(validName(name));
    auto it=std::find_if(copies.begin(),copies.end(),[&](auto& row){
        return !_wcsicmp(wide(row.at("label")).c_str(),wide(name).c_str());
    });
    if(op=="remove"){
        require(it!=copies.end()&&it->at("label")==name);
        copies.erase(it);
    }else{
        require(op=="add"&&it==copies.end()&&copies.size()<24&&valid(request.at("value")));
        copies.push_back({{"label",name},{"value",request.at("value")}});
    }
    shelf["revision"]=shelf.at("revision").get<uint64_t>()+1;
    return shelf;
}
void dispatch(const J& request,const wstring& machine){
    const bool sequence=machine.empty();
    J baseline;
    if(sequence){
        require(load(flow::seqKey,J::array())==flow::steps);
        baseline=flow::steps;
    }else{
        require(available(machine));
        auto& p=runtimes.at(machine).config;
        require(p.link.empty()&&Policy::read(machine).encode()==p.encode());
        baseline=planOf(p);
    }
    const wstring location=sequence?L"Library.v1/Sequence":L"Library.v1/WSL/"+machine;
    auto before=stored(location);
    J shelf;
    if(before.empty()){
        require(request.at("op")=="read");
        DWORD bytes{};
        auto code=RegGetValueW(HKEY_CURRENT_USER,key,location.c_str(),RRF_RT_REG_SZ,nullptr,nullptr,&bytes);
        require(code==ERROR_FILE_NOT_FOUND||code==ERROR_PATH_NOT_FOUND);
        shelf={{"schema",1},{"revision",0u},{"original",baseline},{"copies",J::array()}};
    }else shelf=J::parse(utf(before));
    auto updated=revise(shelf,request,sequence);
    if(before.empty()||updated!=shelf){
        auto data=dump(updated);
        require(data.size()<480000&&stored(location)==before);
        storeText(location,data);require(stored(location)==data);
    }
    send({{"library",updated},{"machine",utf(machine)},{"ticket",request.at("ticket")}});
}
} // namespace library
