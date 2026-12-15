// Read-only for the account which installed the service. No writes to a user
// directory from LocalSystem. Collection is independent of manual actions.
namespace recorder {
using namespace pulse;
using std::wstring;
using std::string;
using std::to_wstring;
using J=nlohmann::json;
string utf(const wstring& x){
    string out(WideCharToMultiByte(CP_UTF8,0,x.data(),int(x.size()),nullptr,0,nullptr,nullptr),0);
    WideCharToMultiByte(CP_UTF8,0,x.data(),int(x.size()),out.data(),int(out.size()),nullptr,nullptr);return out;
}
#include "counters.hpp"
void collect(graphs::Ring& ring,HANDLE stop){
    Network net;
    Counters counters(false); // No vendor libraries or user components in the service.
    for(;;){
        auto started=GetTickCount64();
        J data=J::object();
        counters.read(data);
        if(data.contains("kernel")&&data.contains("user"))
            data["cpu"]=std::clamp(data.at("kernel").get<double>()+data.at("user").get<double>(),0.,100.);
        MEMORYSTATUSEX m{sizeof(m)};
        if(GlobalMemoryStatusEx(&m)){
            data["total"]=m.ullTotalPhys/1073741824.;
            data["memory"]=(m.ullTotalPhys-m.ullAvailPhys)/1073741824.;
        }
        if(auto bytes=net.sample()){
            data["down"]=bytes->down/1048576.;data["up"]=bytes->up/1048576.;
        }
        auto t=graphs::now();auto p=graphs::capture(data,t);
        if(p.valid(t))ring.write(p);
        auto elapsed=GetTickCount64()-started;
        if(WaitForSingleObject(stop,elapsed<5000?DWORD(5000-elapsed):1000)!=WAIT_TIMEOUT)break;
    }
}
void run(const wstring& sid,HANDLE stop){
    PSECURITY_DESCRIPTOR sd{};
    auto acl=L"D:P(A;;GA;;;SY)(A;;0x00000004;;;"+sid+L")";
    if(!ConvertStringSecurityDescriptorToSecurityDescriptorW(acl.c_str(),SDDL_REVISION_1,&sd,nullptr))return;
    SECURITY_ATTRIBUTES sa{sizeof(sa),sd,FALSE};
    auto id=graphs::channel(GetCurrentProcessId());
    pulse::Handle mapping(CreateFileMappingW(INVALID_HANDLE_VALUE,&sa,PAGE_READWRITE,0,sizeof(graphs::Ring),id.c_str()));
    auto rc=GetLastError();LocalFree(sd);
    if(!mapping.value||rc==ERROR_ALREADY_EXISTS)return;
    auto ring=static_cast<graphs::Ring*>(MapViewOfFile(mapping.value,FILE_MAP_WRITE,0,0,sizeof(graphs::Ring)));
    if(!ring)return;
    try{collect(*ring,stop);}catch(...){}
    UnmapViewOfFile(ring);
}
}
