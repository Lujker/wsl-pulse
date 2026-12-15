#pragma once
#include "metrics.hpp"
#include "preferences.hpp"
#include <set>
#include <sstream>

namespace pulse {
struct Unit {
    std::wstring name,active,sub,startup;
    bool user{};
    std::wstring id() const {return (user?L"user/":L"system/")+name;}
};
struct Catalog {
    std::wstring machine;
    bool running=false,userOk=false,systemOk=false,partial=false;
    std::vector<Unit> units;
};
inline std::wstring stored(const std::wstring& name) {
    DWORD n=0;
    if(RegGetValueW(HKEY_CURRENT_USER,key,name.c_str(),RRF_RT_REG_SZ,nullptr,nullptr,&n)!=ERROR_SUCCESS ||
       n<sizeof(wchar_t) || n>1048576) return {};
    std::wstring result(n/sizeof(wchar_t),0);
    if(RegGetValueW(HKEY_CURRENT_USER,key,name.c_str(),RRF_RT_REG_SZ,nullptr,result.data(),&n)!=ERROR_SUCCESS) return {};
    result.resize(wcslen(result.c_str()));
    return result;
}
inline void storeText(const std::wstring& name,const std::wstring& data) {
    RegSetKeyValueW(HKEY_CURRENT_USER,key,name.c_str(),REG_SZ,data.c_str(),DWORD((data.size()+1)*sizeof(wchar_t)));
}
struct Watch {
    std::wstring machine;
    std::set<std::wstring> stars;
    bool live=false;
    void select(const std::wstring& name) {
        machine=name;
        stars.clear();
        for(auto& id:lines(stored(L"Watch/"+name))) stars.insert(id);
        live=setting((L"Live/"+name).c_str(),0)!=0;
    }
    void save() const {
        if(machine.empty()) return;
        std::wstring data;
        for(auto& s:stars) data+=s+L"\n";
        storeText(L"Watch/"+machine,data);
        remember((L"Live/"+machine).c_str(),live);
    }
};
inline bool validMachine(const std::wstring& name) {
    return !name.empty() && name.size()<=256 && name.front()!=L'-' &&
        name.find_first_of(L" \"\\/\r\n\t")==std::wstring::npos;
}
inline void mergeUnits(Catalog& result,bool user,const Output& loaded,const Output& files) {
    std::map<std::wstring,Unit> units;
    if(files) for(auto& line:*files) {
        std::wistringstream in(line);
        std::wstring name,start;
        if(!(in>>name>>start) || (!name.ends_with(L".service") && !name.ends_with(L".timer"))) continue;
        units[name]={name,L"",L"",start,user};
    }
    if(loaded) for(auto& line:*loaded) {
        std::wistringstream in(line);
        std::wstring name,load,active,sub;
        if(!(in>>name>>load>>active>>sub) || (!name.ends_with(L".service") && !name.ends_with(L".timer")) || load==L"not-found") continue;
        auto& row=units[name];
        row.name=name;row.active=active;row.sub=sub;row.user=user;
    }
    for(auto& [name,u]:units) result.units.push_back(std::move(u));
    (user?result.userOk:result.systemOk)=loaded.has_value();
    if(!files || !loaded) result.partial=true;
}
inline bool runningNow(const std::wstring& name) {
    if(!validMachine(name)) return false;
    auto running=query(true);
    return running && std::find(running->begin(),running->end(),name)!=running->end();
}
// Only an explicit inspection (or an opted-in refresh on the visible page).
// No shell, sudo, arbitrary service commands, or writes inside the distribution.
inline Catalog discover(std::wstring name) {
    Catalog result;
    result.machine=name;
    if(!validMachine(name)) return result;
    auto exe=systemFile(L"wsl.exe");
    for(bool user:{true,false}) {
        // Some WSL versions treat quotes around the distro as literal characters.
        auto cmd=L"wsl.exe -d "+name+L" --exec /usr/bin/systemctl "+
            (user?L"--user ":L"")+L"--no-legend --no-pager --plain --full --type=service,timer ";
        if(!runningNow(name)) return result;
        auto loaded=capture(exe,cmd+L"list-units --all",true,true);
        if(!runningNow(name)) return result;
        auto files=capture(exe,cmd+L"list-unit-files",true,true);
        mergeUnits(result,user,loaded,files);
    }
    result.running=runningNow(name);
    std::stable_sort(result.units.begin(),result.units.end(),[](auto& a,auto& b){
        auto score=[](const Unit& u){return u.active==L"failed"?0:u.active==L"active"?1:2;};
        return score(a)<score(b);
    });
    return result;
}
}
