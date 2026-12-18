#pragma once
#include "runtime.hpp"
#pragma warning(push)
#pragma warning(disable:4459)
#include <json.hpp>
#pragma warning(pop)
#include <tcpestats.h>
#include <pdh.h>
#include <psapi.h>
#pragma comment(lib,"psapi.lib")
#include <winioctl.h>
#include <gdiplus.h>
#include <tlhelp32.h>
#include <wincrypt.h>
#include <cmath>
#include <deque>
#include <functional>
#include <filesystem>

namespace dashboard {
using namespace pulse;
using std::wstring;
using std::string;
using std::to_wstring;
using J=nlohmann::json;
inline string utf(const wstring& x) {
    string s(WideCharToMultiByte(CP_UTF8,0,x.data(),int(x.size()),nullptr,0,nullptr,nullptr),0);
    WideCharToMultiByte(CP_UTF8,0,x.data(),int(x.size()),s.data(),int(s.size()),nullptr,nullptr);
    return s;
}
inline wstring wide(const string& s) {
    wstring w(MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),nullptr,0),0);
    MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),w.data(),int(w.size()));return w;
}
inline wstring dump(const J& j) {return wide(j.dump(-1,' ',false,J::error_handler_t::replace));}
inline J load(const wchar_t* keyName,J fallback) {
    auto j=J::parse(utf(stored(keyName)),nullptr,false);
    return j.type()==fallback.type()?j:fallback;
}
inline J linesJson(const Output& o) {
    J a=J::array();if(o) for(auto& x:*o) a.push_back(utf(x));return a;
}
inline wstring pathOf(HANDLE h) {
    wchar_t file[32768]{};DWORD len=32768;
    if(!QueryFullProcessImageNameW(h,0,file,&len)) return {};
    return file;
}
inline string appName(const wstring& path,const wchar_t* field=L"FileDescription") {
    DWORD unused{},len=GetFileVersionInfoSizeW(path.c_str(),&unused);
    if(!len||len>4*1024*1024) return {};
    std::vector<BYTE> data(len);
    if(!GetFileVersionInfoW(path.c_str(),0,len,data.data()))return {};
    struct Translation { WORD lang,code; };
    Translation* t{};UINT n{};wchar_t* name{};
    if(!VerQueryValueW(data.data(),L"\\VarFileInfo\\Translation",reinterpret_cast<void**>(&t),&n)||n<sizeof(*t))return {};
    auto tag=std::format(L"\\StringFileInfo\\{:04x}{:04x}\\{}",t->lang,t->code,field);
    if(VerQueryValueW(data.data(),tag.c_str(),reinterpret_cast<void**>(&name),&n)&&n>1&&n<256)return utf(name);
    return {};
}
inline string encodePng(int w,int h,BYTE* pixels,DWORD limit=32768) {
    Gdiplus::Bitmap icon(w,h,w*4,PixelFormat32bppPARGB,pixels);
    ComPtr<IStream> stream;
    CLSID png{0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
    if(FAILED(CreateStreamOnHGlobal(nullptr,TRUE,&stream))||icon.Save(stream.Get(),&png)!=Gdiplus::Ok)return {};
    STATSTG stat{};
    if(FAILED(stream->Stat(&stat,STATFLAG_NONAME))||stat.cbSize.QuadPart>limit)return {};
    DWORD n=stat.cbSize.LowPart,len{};
    std::vector<BYTE> b(n);ULONG got{};
    if(FAILED(stream->Seek({},STREAM_SEEK_SET,nullptr))||FAILED(stream->Read(b.data(),n,&got))||got!=n)return {};
    auto flags=CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF;
    if(!CryptBinaryToStringA(b.data(),n,flags,nullptr,&len)||!len)return {};
    string data(len,0);if(!CryptBinaryToStringA(b.data(),n,flags,data.data(),&len))return {};
    data.resize(len);return data;
}
inline string appIcon(const wstring& path) {
    ComPtr<IShellItemImageFactory> item;
    HBITMAP image{};
    if(FAILED(SHCreateItemFromParsingName(path.c_str(),nullptr,IID_PPV_ARGS(&item)))||
       FAILED(item->GetImage({64,64},SIIGBF_ICONONLY,&image)))return {};
    BITMAP bm{};
    GetObjectW(image,sizeof(bm),&bm);
    int w=bm.bmWidth,h=bm.bmHeight;
    if(w<1||w>256||h<1||h>256){DeleteObject(image);return {};}
    BITMAPINFO dib{};auto& header=dib.bmiHeader;
    header.biSize=sizeof(header);header.biWidth=w;header.biHeight=-h;
    header.biPlanes=1;header.biBitCount=32;header.biCompression=BI_RGB;
    std::vector<BYTE> pixels(w*h*4);
    auto dc=GetDC(nullptr);
    int copied=GetDIBits(dc,image,0,h,pixels.data(),&dib,DIB_RGB_COLORS);
    ReleaseDC(nullptr,dc);DeleteObject(image);
    if(copied!=h)return {};
    return encodePng(w,h,pixels.data());
}
// Optional NVML backend. Load only the copy installed in the Windows system directory.
#include "counters.hpp"
struct Sampler {
    Processes processes;
    Monitor monitor;
    std::unique_ptr<Counters> counters;
    struct Meta{string name,icon;};
    std::map<wstring,Meta> meta;
    std::map<string,Number> lastIO;
    using Connection=std::array<DWORD,5>;
    std::map<Connection,Number> lastBytes;
    // Read existing TCP counters only. Never enable tracing or elevate Pulse.
    std::map<DWORD,double> tcpRates(ULONGLONG ms){
        std::map<DWORD,double> rates;
        DWORD length{};
        GetExtendedTcpTable(nullptr,&length,FALSE,AF_INET,TCP_TABLE_OWNER_PID_CONNECTIONS,0);
        if(!length||length>16777216)return rates;
        std::vector<BYTE> buffer(length);
        if(GetExtendedTcpTable(buffer.data(),&length,FALSE,AF_INET,TCP_TABLE_OWNER_PID_CONNECTIONS,0))return rates;
        auto table=reinterpret_cast<MIB_TCPTABLE_OWNER_PID*>(buffer.data());
        std::map<Connection,Number> current;
        for(DWORD i=0;i<table->dwNumEntries;++i){
            const auto& c=table->table[i];
            if(c.dwState!=MIB_TCP_STATE_ESTAB)continue;
            MIB_TCPROW row{};
            row.dwState=c.dwState;row.dwLocalAddr=c.dwLocalAddr;row.dwLocalPort=c.dwLocalPort;
            row.dwRemoteAddr=c.dwRemoteAddr;row.dwRemotePort=c.dwRemotePort;
            TCP_ESTATS_DATA_RW_v0 flags{};TCP_ESTATS_DATA_ROD_v0 data{};
            auto result=GetPerTcpConnectionEStats(&row,TcpConnectionEstatsData,
                reinterpret_cast<PUCHAR>(&flags),0,sizeof(flags),nullptr,0,0,reinterpret_cast<PUCHAR>(&data),0,sizeof(data));
            if(result==ERROR_ACCESS_DENIED)break;
            if(result||!flags.EnableCollection)continue;
            Connection id{c.dwOwningPid,c.dwLocalAddr,c.dwLocalPort,c.dwRemoteAddr,c.dwRemotePort};
            auto bytes=data.DataBytesIn+data.DataBytesOut;
            current[id]=bytes;
            if(ms&&lastBytes.contains(id)&&bytes>=lastBytes.at(id))
                rates[c.dwOwningPid]+=double(bytes-lastBytes.at(id))*1000./double(ms)/1048576.;
        }
        lastBytes.swap(current);return rates;
    }
    ULONGLONG stamp{};
    ULONGLONG ioSample{},volumesDue{};
    std::map<std::pair<DWORD,Number>,Number> overviewIO;
    J busiestIO;
    J volumes=J::array();
    J read(bool details,int widgets=0) {
        Apartment apartment;
        processes.summary=!details&&(widgets&1);
        auto m=monitor.read(details||processes.summary?&processes:nullptr);
        J out={{"total",m.total/1073741824.},{"memory",(m.total-m.available)/1073741824.},{"cpu",m.cpu},{"rows",J::array()}};
        out["logical"]=GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
        if(m.vm)out["vmGB"]=*m.vm/1073741824.;
        if(m.network){out["down"]=m.network->down/1048576.;out["up"]=m.network->up/1048576.;}
        if(!counters)counters=std::make_unique<Counters>();
        counters->read(out,processes.summary);
        auto now=GetTickCount64();
        // Overview never requests command lines, executable paths, icons or TCP tables.
        if(processes.summary){
            J top=J::array();
            for(bool byCpu:{false,true}){
                int remaining=3;
                for(auto& app:processes.ranked(true,byCpu)){
                    if(!_wcsicmp(app.name.c_str(),L"vmmemWSL")||!_wcsicmp(app.name.c_str(),L"vmmem"))continue;
                    if(byCpu?app.cpu<=0:app.ram==0)break;
                    top.push_back({{"exe",utf(app.name)},{"count",app.count},{"key",byCpu?"cpu":"mem"},
                        {"value",byCpu?app.cpu:app.ram/1048576.}});
                    if(!--remaining)break;
                }
            }
            for(auto& app:processes.items)if(app.pid==counters->peakProcess){
                top.push_back({{"exe",utf(app.name)},{"key","gpu"},{"value",counters->peakEngine}});
                break;
            }
            // Read I/O less frequently. Process I/O includes cached and device traffic.
            if(now-ioSample>=5000||!ioSample){
                decltype(overviewIO) current;
                double best=0;
                busiestIO=nullptr;
                for(auto& app:processes.items){
                    auto birth=processes.times.find(app.pid);
                    if(birth==processes.times.end())continue;
                    Handle h(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,app.pid));
                    IO_COUNTERS c{};
                    FILETIME start{},end{},kernel{},user{};
                    if(!h.value||!GetProcessTimes(h.value,&start,&end,&kernel,&user)||
                       value(start)!=birth->second.first||!GetProcessIoCounters(h.value,&c))continue;
                    auto identity=std::make_pair(app.pid,value(start));
                    auto bytes=c.ReadTransferCount+c.WriteTransferCount;
                    current[identity]=bytes;
                    auto previous=overviewIO.find(identity);
                    if(previous==overviewIO.end()||bytes<=previous->second||now-ioSample>30000)continue;
                    auto rate=(bytes-previous->second)*1000./double(now-ioSample)/1048576.;
                    if(rate>best){
                        best=rate;
                        busiestIO={{"exe",utf(app.name)},{"key","io"},{"value",best}};
                    }
                }
                ioSample=now;overviewIO.swap(current);
            }
            if(!busiestIO.is_null())top.push_back(busiestIO);
            out["leaders"]=std::move(top);
        }
        if(widgets&2){
            if(now>=volumesDue){
                volumes=J::array();volumesDue=now+30000;
                auto drives=GetLogicalDrives();
                for(int i=0;i<26;++i)if(drives&(1u<<i)){
                    wstring root=L"A:\\";root[0]=wchar_t(L'A'+i);
                    ULARGE_INTEGER freeBytes{},total{};
                    if(GetDriveTypeW(root.c_str())==DRIVE_FIXED&&GetDiskFreeSpaceExW(root.c_str(),&freeBytes,&total,nullptr)&&total.QuadPart)
                        volumes.push_back({{"drive",utf(root.substr(0,2))},{"free",freeBytes.QuadPart/1048576.},{"total",total.QuadPart/1048576.}});
                }
            }
            out["volumes"]=volumes;
        }
        auto tcp=details?tcpRates(now-stamp):std::map<DWORD,double>{};
        std::map<string,Number> io;
        int budget=24;
        if(meta.size()>600)meta.clear();
        std::map<DWORD,DWORD> parents;
        if(details){
            Handle snap(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0));
            PROCESSENTRY32W pe{sizeof(pe)};
            if(Process32FirstW(snap.value,&pe))do{
                parents[pe.th32ProcessID]=pe.th32ParentProcessID;
            }while(Process32NextW(snap.value,&pe));
        }
        for(auto& p:processes.items){
            if(!details)break;
            bool vm=!_wcsicmp(p.name.c_str(),L"vmmemWSL")||!_wcsicmp(p.name.c_str(),L"vmmem");
            Number birth=processes.times.contains(p.pid)?processes.times.at(p.pid).first:0;
            auto id=std::format("p{}-{}",p.pid,birth);
            J row={{"id",id},{"pid",p.pid},{"exe",utf(p.name)},{"mem",p.ram/1048576.},{"vm",vm}};
            if(auto it=parents.find(p.pid);it!=parents.end()&&processes.times.contains(it->second)&&
               processes.times.at(it->second).first<=birth)row["ppid"]=it->second;
            if(p.cpu>=0)row["cpu"]=p.cpu;
            if(tcp.contains(p.pid))row["net"]=tcp.at(p.pid);
            Handle h(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,p.pid));
            if(h.value&&birth){
                auto path=pathOf(h.value);
                if(path.size()>3&&path[1]==L':'&&GetDriveTypeW(path.substr(0,3).c_str())==DRIVE_FIXED){
                    if(!meta.contains(path)&&budget-->0)meta[path]={appName(path),appIcon(path)};
                    if(auto it=meta.find(path);it!=meta.end()){
                        row["name"]=it->second.name;out["icons"][utf(path)]=it->second.icon;
                    }
                    row["path"]=utf(path);
                }
                IO_COUNTERS c{};
                if(GetProcessIoCounters(h.value,&c)){
                    auto bytes=c.ReadTransferCount+c.WriteTransferCount;io[id]=bytes;
                    if(lastIO.contains(id)&&bytes>=lastIO[id]&&now>stamp)
                        row["disk"]=(bytes-lastIO[id])*1000./double(now-stamp)/1048576.;
                }
            }
            out["rows"].push_back(std::move(row));
        }
        lastIO.swap(io);stamp=now;return out;
    }
};
// Fixed read-only probes, never pass process names or UI strings to a Linux shell.
inline J startupUnits(const wstring& name){
    J result={{"machine",utf(name)}};
    if(!eligible(name)||!runningNow(name))return result;
    auto c=discover(name);
    if(c.running&&(c.userOk||c.systemOk)){
        auto& units=result["units"];units=J::array();
        for(auto& u:c.units)if(addressable(u))
            units.push_back({{"id",utf(u.id())},{"state",utf(u.active)},{"start",utf(u.startup)}});
    }
    return result;
}
inline void setDiskUsage(J& out,const Output& usage){
    if(usage&&usage->size()>1){
        std::wistringstream in(usage->back());wstring dev;double total{},used{};
        if(in>>dev>>total>>used){out["usedMB"]=used/1024.;out["totalMB"]=total/1024.;}
    }
}
inline J diskUsage(const wstring& name){
    J out={{"machine",utf(name)},{"diskOnly",true}};
    if(eligible(name)&&runningNow(name))
        setDiskUsage(out,capture(systemFile(L"wsl.exe"),prefix(name)+L"df -Pk /",true,true,5500));
    return out;
}
inline void parseCounters(J& out,const std::vector<wstring>& lines){
    double total=0;
    for(auto& line:lines){
        std::wistringstream in(line);wstring nic;double rx{},tx{},ignore{};
        if(!(in>>nic>>rx))continue;
        if(!nic.empty()&&nic.front()>=L'0'&&nic.front()<=L'9'&&nic.find(L':')==wstring::npos){
            out["uptime"]=wcstoul(nic.c_str(),nullptr,10);continue;
        }
        if(nic==L"lo:"||!nic.ends_with(L":"))continue;
        for(int i=0;i<7;i++)in>>ignore;
        if(in>>tx)total+=rx+tx;
    }
    out["bytes"]=total;
}
inline J linuxData(const wstring& name,bool wantUnits,bool wantInfo) {
    J out={{"machine",utf(name)},{"procs",J::array()}};
    if(!eligible(name))return out;
    auto exe=systemFile(L"wsl.exe");
    auto probe=[&](const wstring& args)->Output{
        if(!runningNow(name))return {};
        return capture(exe,prefix(name)+args,true,true,5500);
    };
    // Read the kernel start tick before ps. A PID reused during sampling
    // will fail the independent check immediately before the action.
    auto ticks=runningNow(name)?capture(exe,L"wsl.exe -d "+name+L" --exec /bin/sh -c \"for f in /proc/[0-9]*/stat; do read -r x < $f || continue; p=${x%% *}; x=${x##*) }; set -- $x; u=-; if read -r g < /proc/$p/cgroup; then case $g in *.service) u=${g##*/};; esac; fi; echo $p ${20} $2 ${22} $u; done\"",true,true,5500):Output{};
    std::map<unsigned,string> born,units;
    if(ticks)for(auto& line:*ticks){
        unsigned pid{};unsigned long long time{};std::wistringstream in(line);
        if(in>>pid>>time){
            born[pid]=std::to_string(time);
            unsigned ppid{},pages{};wstring svc;
            if(in>>ppid>>pages>>svc&&svc.ends_with(L".service"))units[pid]=utf(svc);
        }
    }
    auto data=probe(L"env LC_ALL=C /usr/bin/ps -eo pid=,ppid=,user:32=,rss=,pcpu=,lstart=,comm= --sort=-rss");
    if(data)for(auto& line:*data){
        std::wistringstream in(line);unsigned pid{},ppid{};double rss{},cpu{};wstring comm,owner;
        if(!(in>>pid>>ppid>>owner>>rss>>cpu))continue;
        wstring token,part;
        for(int i=0;i<5&&in>>part;i++)token+=part;
        std::getline(in>>std::ws,comm);
        if(comm.empty())continue;
        out["procs"].push_back({{"pid",pid},{"ppid",ppid},{"user",utf(owner)},{"unit",units[pid]},{"token",born.contains(pid)?born[pid]:utf(token)},{"exe",utf(comm)},{"mem",rss/1024.},{"cpu",cpu}});
    }
    // Minimal distributions often ship BusyBox ps without GNU columns.
    if(out["procs"].empty()&&ticks&&runningNow(name)){
        auto names=capture(exe,L"wsl.exe -d "+name+L" --exec /bin/sh -c \"for f in /proc/[0-9]*/comm; do read -r c < $f || continue; x=${f%/*}; echo ${x##*/} $c; done\"",true,true);
        std::map<unsigned,string> commands;
        if(names)for(auto& line:*names){
            unsigned pid{};wstring comm;std::wistringstream in(line);
            if(in>>pid&&std::getline(in>>std::ws,comm))commands[pid]=utf(comm);
        }
        for(auto& line:*ticks){
            unsigned pid{},ppid{};double pages{};wstring token;std::wistringstream in(line);
            if(in>>pid>>token>>ppid>>pages&&commands.contains(pid))
                out["procs"].push_back({{"pid",pid},{"ppid",ppid},{"user",""},{"token",utf(token)},{"exe",commands[pid]},{"mem",pages/256.},{"cpu",nullptr}});
        }
    }
    // A live Linux distribution always has PID 1. Do not report a probe failure as a mass exit.
    if(out["procs"].empty())out["processScanFailed"]=true;
    if(auto counters=probe(L"cat /proc/net/dev /proc/uptime"))parseCounters(out,*counters);
    if(wantUnits){
        out.update(startupUnits(name));
        if(out.contains("units")){
            std::map<string,unsigned> first;
            for(auto& [pid,id]:units)if(!id.empty()&&!first.contains(id))first[id]=pid;
            for(auto& item:out["units"]){
                auto nameOfUnit=item.at("id").get<string>();nameOfUnit.erase(0,nameOfUnit.find('/')+1);
                if(first.contains(nameOfUnit))item["pid"]=first[nameOfUnit];
            }
        }
    }
    if(wantInfo){
        setDiskUsage(out,probe(L"df -Pk /"));
        out["kernel"]=linesJson(probe(L"uname -r"));
        out["ip"]=linesJson(probe(L"hostname -I"));
        out["ports"]=linesJson(probe(L"ss -H -lntu"));
        out["storage"]=linesJson(probe(L"df -h /"));
        out["logs"]=linesJson(probe(L"journalctl --no-pager -n 40 -p warning -o short-iso"));
    }
    return out;
}
}
