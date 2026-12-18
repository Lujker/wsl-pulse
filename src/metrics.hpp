#pragma once
#include "core.hpp"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winternl.h>
#include <iphlpapi.h>
#include <array>
#include <map>
#include <memory>
#include <utility>
#include <atomic>
#include <mutex>

namespace pulse {
struct Handle {
    HANDLE value{};
    explicit Handle(HANDLE h = nullptr) : value(h) {}
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    ~Handle() { reset(); }
    void reset() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); value = nullptr; }
};

inline std::wstring systemFile(const wchar_t* name) {
    wchar_t path[MAX_PATH]{};
    auto n = GetSystemDirectoryW(path, MAX_PATH);
    if (!n || n >= MAX_PATH) return {};
    return std::wstring(path) + L"\\" + name;
}

using Output = std::optional<std::vector<std::wstring>>;
struct ScanPipe {
    std::mutex guard;
    std::string latest;
    std::atomic_bool cancel{};
};
// Registered by the desktop runtime. Recheck immediately before spawning a
// guest command, including probes that were queued before a manual stop.
inline bool (*allowGuest)(const std::wstring&)=nullptr;
inline Output capture(const std::wstring& exe, std::wstring cmd, bool bounded, bool utf8=false, DWORD timeout=6000,ScanPipe* progress=nullptr) {
    if (exe.empty()) return {};
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    Handle reader, writer;
    if (!CreatePipe(&reader.value, &writer.value, &sa, 65536) ||
        !SetHandleInformation(reader.value, HANDLE_FLAG_INHERIT, 0)) return {};
    Handle nullDevice(CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr));
    if (nullDevice.value == INVALID_HANDLE_VALUE) return {};
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdError=si.hStdInput=nullDevice.value;
    Handle signalRead,signalWrite;
    if(progress){
        if(!CreatePipe(&signalRead.value,&signalWrite.value,&sa,0)||!SetHandleInformation(signalWrite.value,HANDLE_FLAG_INHERIT,0))return {};
        si.hStdInput=signalRead.value;
    }
    si.hStdOutput = writer.value;
    PROCESS_INFORMATION process{};
    if(allowGuest && cmd.starts_with(L"wsl.exe -d ")){
        auto end=cmd.find(L' ',11);
        if(!allowGuest(cmd.substr(11,end-11)))return {};
    }
    if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                        nullptr, nullptr, &si, &process)) return {};
    Handle child(process.hProcess), thread(process.hThread);
    writer.reset();signalRead.reset();
    std::wstring output;
    std::string raw;
    auto stopAt = GetTickCount64() + timeout;
    for (;;) {
        if(progress&&signalWrite.value&&progress->cancel.load()){
            DWORD sent{};WriteFile(signalWrite.value,"cancel\n",7,&sent,nullptr);
            signalWrite.reset();stopAt=GetTickCount64()+10000;
        }
        bool done = WaitForSingleObject(child.value, 25) == WAIT_OBJECT_0;
        DWORD bytes = 0;
        if (PeekNamedPipe(reader.value, nullptr, 0, nullptr, &bytes, nullptr) && bytes) {
            std::array<wchar_t,2048> buf{};
            DWORD n = 0;
            if (!ReadFile(reader.value, buf.data(), std::min(bytes, DWORD(sizeof(buf))), &n, nullptr)
                || (!utf8 && n % 2) || output.size() > 65536 || raw.size()>2097152) return {};
            if(utf8){
                raw.append(reinterpret_cast<const char*>(buf.data()),n);
                if(progress)while(raw.starts_with("~")){
                    auto newline=raw.find('\n');if(newline==std::string::npos)break;
                    std::lock_guard lock(progress->guard);
                    progress->latest=raw.substr(1,newline-1);
                    raw.erase(0,newline+1);
                }
            }
            else output.append(buf.data(), n/2);
        } else if (done) break;
        if ((bounded||(progress&&!signalWrite.value)) && GetTickCount64() > stopAt) {
            // Stop waiting for the client. A submitted systemd job can still complete.
            TerminateProcess(child.value, 1);
            return {};
        }
    }
    DWORD code{};
    if (!GetExitCodeProcess(child.value, &code) || code) return {};
    if(utf8 && !raw.empty()) {
        auto n=MultiByteToWideChar(CP_UTF8,0,raw.data(),int(raw.size()),nullptr,0);
        if(n<=0) return {};
        output.resize(n);
        MultiByteToWideChar(CP_UTF8,0,raw.data(),int(raw.size()),output.data(),n);
    }
    return lines(output);
}

inline Output query(bool running) {
    return capture(systemFile(L"wsl.exe"),
        running ? L"wsl.exe --list --running --quiet" : L"wsl.exe --list --quiet", true);
}

struct Inventory {
    bool known = false;
    std::vector<Distribution> entries;
    int count() const {
        return int(std::count_if(entries.begin(), entries.end(), [](const auto& d){return d.running;}));
    }
};

inline Inventory inspect() {
    auto all = query(false);
    if (!all) return {};
    auto up = query(true);
    if (!up) return {};
    return {true, combine(*all, *up)};
}

inline Number value(FILETIME t) {
    return (Number(t.dwHighDateTime) << 32) | t.dwLowDateTime;
}

inline std::optional<Ticks> readCpu() {
    FILETIME i{}, k{}, u{};
    if (!GetSystemTimes(&i, &k, &u)) return {};
    return Ticks{value(i), value(k), value(u)};
}

// Use the process snapshot because protected VMs may deny OpenProcess.
// Collect per-process details only for a visible resource view.
struct App {
    std::wstring name;
    DWORD pid=0;
    int count=1;
    Number ram=0;
    double cpu=-1;
};
struct Processes {
    bool summary=false;
    std::map<DWORD,std::pair<Number,Number>> times;
    std::vector<App> items;
    Number last=0;
    void add(const SYSTEM_PROCESS_INFORMATION& p,const Processes& before,Number elapsed) {
        DWORD pid=DWORD(ULONG_PTR(p.UniqueProcessId));
        App row{std::wstring(p.ImageName.Buffer,p.ImageName.Length/sizeof(wchar_t)),pid,1,p.WorkingSetSize};
        Handle h(before.summary?nullptr:OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid));
        FILETIME birth{},end{},kernel{},user{};
        bool read=h.value && GetProcessTimes(h.value,&birth,&end,&kernel,&user);
        if(!read&&(before.summary||!_wcsicmp(row.name.c_str(),L"vmmemWSL")||!_wcsicmp(row.name.c_str(),L"vmmem"))){
            // The x64 NT process snapshot includes creation/user/kernel times immediately before ImageName.
            static_assert(offsetof(SYSTEM_PROCESS_INFORMATION,ImageName)==56);
            auto bytes=reinterpret_cast<const BYTE*>(&p);
            memcpy(&birth,bytes+32,8);memcpy(&user,bytes+40,8);memcpy(&kernel,bytes+48,8);
            FILETIME now{};GetSystemTimeAsFileTime(&now);
            read=value(birth)>0&&value(birth)<=value(now);
        }
        if(read){
            auto sum=value(kernel)+value(user);
            auto it=before.times.find(pid);
            if(elapsed && it!=before.times.end() && it->second.first==value(birth) && sum>=it->second.second)
                row.cpu=std::min(100.,100.*double(sum-it->second.second)/double(elapsed));
            times[pid]={value(birth),sum};
        }
        items.push_back(std::move(row));
    }
    std::vector<App> ranked(bool grouped,bool cpu) const {
        std::vector<App> result;
        std::map<std::wstring,size_t> index;
        for(auto& row:items) {
            if(grouped) {
                auto [it,first]=index.emplace(row.name,result.size());
                if(!first) {
                    auto& app=result[it->second];
                    ++app.count;
                    app.ram+=row.ram;
                    if(row.cpu>=0) app.cpu=std::max(0.,app.cpu)+row.cpu;
                    continue;
                }
            }
            result.push_back(row);
        }
        std::stable_sort(result.begin(),result.end(),[cpu](const App& a,const App& b){
            if(cpu && a.cpu!=b.cpu) return a.cpu>b.cpu;
            return a.ram>b.ram;
        });
        return result;
    }
};
inline std::optional<Number> resident(Processes* detail=nullptr) {
    std::vector<unsigned char> data(512 * 1024);
    for (;;) {
        ULONG required{};
        auto rc = NtQuerySystemInformation(SystemProcessInformation,
            data.data(), ULONG(data.size()), &required);
        if (rc >= 0) break;
        if (required <= data.size() || required > 64 * 1024 * 1024) return {};
        data.resize(required + 65536);
    }
    Processes current;
    if(detail) {
        current.summary=detail->summary;
        if(auto t=readCpu()) current.last=t->kernel+t->user;
    }
    Number elapsed=detail && current.last>detail->last?current.last-detail->last:0;
    Number specific{}, legacy{};
    for (size_t pos=0; pos+sizeof(SYSTEM_PROCESS_INFORMATION)<=data.size();) {
        auto p = reinterpret_cast<const SYSTEM_PROCESS_INFORMATION*>(data.data()+pos);
        auto& n = p->ImageName;
        if(detail && n.Buffer && n.Length && p->UniqueProcessId) current.add(*p,*detail,elapsed);
        if (n.Buffer && p->SessionId == 0) {
            if (n.Length == 16 && !_wcsnicmp(n.Buffer,L"vmmemWSL",8)) specific += p->WorkingSetSize;
            if (n.Length == 10 && !_wcsnicmp(n.Buffer,L"vmmem",5)) legacy += p->WorkingSetSize;
        }
        if (!p->NextEntryOffset) break;
        pos += p->NextEntryOffset;
    }
    if(detail) *detail=std::move(current);
    return specific ? specific : legacy;
}

struct Traffic { Number down, up; };
class Network {
    std::map<Number,Traffic> previous;
    ULONGLONG stamp = 0;
public:
    std::optional<Traffic> sample() {
        MIB_IF_TABLE2* raw{};
        if (GetIfTable2(&raw) != NO_ERROR) return {};
        std::unique_ptr<MIB_IF_TABLE2, decltype(&FreeMibTable)> table(raw, FreeMibTable);
        auto now = GetTickCount64();
        std::map<Number,Traffic> current;
        Traffic delta{};
        for (ULONG i=0; i<table->NumEntries; ++i) {
            const auto& row = table->Table[i];
            if (row.OperStatus != IfOperStatusUp || !row.InterfaceAndOperStatusFlags.HardwareInterface)
                continue;
            auto id = row.InterfaceLuid.Value;
            current[id] = {row.InOctets, row.OutOctets};
            if (auto it=previous.find(id); it!=previous.end()) {
                auto old = it->second;
                if (row.InOctets >= old.down) delta.down += row.InOctets - old.down;
                if (row.OutOctets >= old.up) delta.up += row.OutOctets - old.up;
            }
        }
        previous.swap(current);
        auto before = std::exchange(stamp, now);
        if (!before || now == before || previous.empty()) return {};
        auto ms = now - before;
        return Traffic{delta.down * 1000 / ms, delta.up * 1000 / ms};
    }
};

struct Sample {
    int cpu = -1, memory = -1;
    Number available = 0, total = 0;
    std::optional<Number> vm;
    std::optional<Traffic> network;
    Advice advice = Advice::Unknown;
};

class Monitor {
    Network network;
    Pressure pressure;
    std::optional<Ticks> previous;
public:
    Sample read(Processes* detail=nullptr) {
        Sample s;
        auto t = readCpu();
        if (previous && t) s.cpu = utilization(*previous,*t).value_or(-1);
        previous = t;
        MEMORYSTATUSEX m{};
        m.dwLength = sizeof(m);
        if (GlobalMemoryStatusEx(&m)) {
            s.memory = int(m.dwMemoryLoad);
            s.available = m.ullAvailPhys;
            s.total = m.ullTotalPhys;
        }
        s.vm = resident(detail);
        s.network = network.sample();
        s.advice = pressure.update(s.cpu, s.memory);
        return s;
    }
};
}
