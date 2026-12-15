#pragma once
#include "discovery.hpp"

namespace pulse {
using std::wstring;
enum class Change { Start, Stop, Restart };
struct Step {
    Unit unit;
    Change action;
    bool optional=false;
};
using Plan=std::vector<Step>;
inline bool addressable(const Unit& unit) {
    auto& s=unit.name;
    bool kind=(s.size()>8 && s.ends_with(L".service") && !s.ends_with(L"@.service")) ||
        (s.size()>6 && s.ends_with(L".timer") && !s.ends_with(L"@.timer"));
    return kind && s.size()<=255 && s.front()!=L'-' && std::all_of(s.begin(),s.end(),[](wchar_t c){
            return (c>=L'a'&&c<=L'z') || (c>=L'A'&&c<=L'Z') || (c>=L'0'&&c<=L'9') ||
                c==L'-' || c==L'_' || c==L'.' || c==L'@' || c==L':';
        });
}
inline bool listed(const Catalog& c,const Unit& u) {
    return c.running && addressable(u) && std::any_of(c.units.begin(),c.units.end(),
        [&](auto& item){return item.id()==u.id();});
}
inline wstring planKey(const wstring& machine,int slot) {
    return L"Scenario/"+std::to_wstring(slot)+L"/"+machine;
}
inline wstring serialize(const Plan& plan) {
    wstring data;
    for(auto& step:plan) data+=std::to_wstring(step.optional?3:int(step.action))+step.unit.id()+L"\n";
    return data;
}
inline constexpr size_t profileLimit=32;
inline Plan parsePlan(const wstring& data,bool runtime=false) {
    Plan out;
    std::set<wstring> seen;
    for(auto& line:lines(data)) {
        if(runtime?(line[0]!=L'0' && line[0]!=L'3'):(line[0]<L'0'||line[0]>L'2')) return {};
        if(out.size()>=(runtime?profileLimit:8)) return {};
        auto id=line.substr(1);
        if(!seen.insert(id).second || (!id.starts_with(L"user/") && !id.starts_with(L"system/"))) return {};
        Unit u;u.user=id.starts_with(L"user/");u.name=id.substr(id.find(L'/')+1);
        if(!addressable(u)) return {};
        out.push_back({u,runtime?Change::Start:Change(line[0]-L'0'),runtime && line[0]==L'3'});
    }
    return out;
}
inline std::optional<Number> counter(const wstring& value) {
    if(value.empty() || value.size()>20 || value.find_first_not_of(L"0123456789")!=wstring::npos) return {};
    auto n=wcstoull(value.c_str(),nullptr,10);
    if(n==~Number(0)) return {};
    return n;
}
struct Reading {
    wstring machine,id,state,sub,startup,pid,tasks,invocation;
    std::optional<Number> ram,cpuNs;
    ULONGLONG stamp=0;
    bool ok=false;
    Output journal;
    double load=-1;
    void compare(const Reading& old) {
        if(machine==old.machine && id==old.id && invocation==old.invocation && ok && old.ok &&
            cpuNs && old.cpuNs && *cpuNs>=*old.cpuNs && stamp>old.stamp)
            load=double(*cpuNs-*old.cpuNs)/10000./double(stamp-old.stamp);
    }
};
inline wstring prefix(const wstring& machine,bool systemWrite=false) {
    return L"wsl.exe -d "+machine+(systemWrite?L" -u root":L"")+L" --exec /usr/bin/";
}
inline Reading sampleUnit(const wstring& machine,const Unit& unit,bool journal) {
    Reading r;
    r.machine=machine;r.id=unit.id();
    if(!addressable(unit) || !runningNow(machine)) return r;
    auto exe=systemFile(L"wsl.exe");
    auto cmd=prefix(machine);
    auto scope=unit.user?L" --user ":L" --system ";
    if(journal) {
        r.journal=capture(exe,cmd+L"journalctl"+scope+
            L"--quiet --no-pager -r -p err -n 20 -o short-iso --unit="+unit.name,true,true);
        return r;
    }
    auto output=capture(exe,cmd+L"systemctl"+scope+
        L"show --no-pager -p LoadState,ActiveState,SubState,UnitFileState,MainPID,MemoryCurrent,"
        L"CPUUsageNSec,TasksCurrent,InvocationID -- "+unit.name,true,true);
    r.stamp=GetTickCount64();
    if(!output) return r;
    std::map<wstring,wstring> fields;
    for(auto& row:*output) {
        auto sep=row.find(L'=');
        if(sep!=wstring::npos) fields[row.substr(0,sep)]=row.substr(sep+1);
    }
    r.state=fields[L"ActiveState"];r.sub=fields[L"SubState"];
    r.ok=!r.state.empty() && fields[L"LoadState"]!=L"not-found";
    r.pid=fields[L"MainPID"];r.tasks=fields[L"TasksCurrent"];
    r.startup=fields[L"UnitFileState"];r.invocation=fields[L"InvocationID"];
    r.ram=counter(fields[L"MemoryCurrent"]);r.cpuNs=counter(fields[L"CPUUsageNSec"]);
    return r;
}
struct Outcome { size_t done=0; wstring failed; };
inline Outcome executePlan(const wstring& machine,const Plan& plan) {
    Outcome result;
    if(plan.empty() || !validMachine(machine)) return result;
    auto fresh=discover(machine);
    for(auto& step:plan) {
        if(!listed(fresh,step.unit) || unsigned(step.action)>2) {
            result.failed=step.unit.id();return result;
        }
    }
    for(auto& step:plan) {
        const auto& u=step.unit;
        auto verb=std::array{L"start",L"stop",L"restart"}[int(step.action)];
        auto cmd=prefix(machine,!u.user)+L"systemctl "+(u.user?L"--user ":L"--system ")+
            L"--no-ask-password "+verb+L" -- "+u.name;
        if(!runningNow(machine) || !capture(systemFile(L"wsl.exe"),cmd,true,true,60000)) {
            result.failed=u.id();return result;
        }
        ++result.done;
    }
    return result;
}
}
