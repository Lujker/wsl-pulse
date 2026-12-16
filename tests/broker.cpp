// Real ACL, framing and peer checks on a private endpoint. No service is installed.
// The request is rejected before any action by using a protected service ID.
#define wmain brokerEntry
#include "../src/broker.cpp"
#undef wmain
#include <future>
#include <cassert>
#include <iostream>
namespace {
#include "../src/broker_client.hpp"
}
int main(){
    DWORD size{};Handle token{};
    assert(OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token.value));
    alignas(TOKEN_USER) BYTE info[1024]{};wchar_t* sid{};
    assert(GetTokenInformation(token.value,TokenUser,info,sizeof(info),&size));
    assert(ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(info)->User.Sid,&sid));
    account=sid;LocalFree(sid);
    auto branch=L"Software\\PulseBrokerFixture-"+std::to_wstring(GetCurrentProcessId());
    HKEY root{},key{};DWORD created{};
    assert(!RegCreateKeyExW(HKEY_CURRENT_USER,branch.c_str(),0,nullptr,REG_OPTION_VOLATILE,KEY_ALL_ACCESS,nullptr,&root,&created));
    assert(created==REG_CREATED_NEW_KEY&&!RegOverridePredefKey(HKEY_USERS,root));
    assert(!RegCreateKeyExW(root,(account+L"\\Software\\WSL Pulse").c_str(),0,nullptr,REG_OPTION_VOLATILE,KEY_ALL_ACCESS,nullptr,&key,nullptr));
    auto put=[&](const wchar_t* name,DWORD value){assert(!RegSetValueExW(key,name,0,REG_DWORD,reinterpret_cast<BYTE*>(&value),sizeof(value)));};
    Request r{};r.previous=3;wcscpy_s(r.name,serviceId);
    granted=Services;assert(!authorized(r));
    put(scopeKey,maskAll);put(preference,1);assert(authorized(r));
    Request task{};task.action=Action::TaskOn;wcscpy_s(task.name,L"Example");wcscpy_s(task.target,L"revision");
    granted=15;assert(!authorized(task));
    granted=Scheduled;put(scopeKey,15);assert(!authorized(task));
    put(scopeKey,Scheduled);assert(authorized(task));
    task.action=Action::TaskOff;assert(authorized(task));
    task.action=Action::LinkOn;assert(!authorized(task));
    granted=Services;put(scopeKey,maskAll);
    r.action=Action::Disable;assert(!authorized(r));
    r.action=Action::Stop;put(scopeKey,MachineRun);assert(!authorized(r));
    put(scopeKey,Services);assert(authorized(r)&&protectedName(r.name));
    r.ru=10;assert(!authorized(r));r.ru=0;
    wchar_t file[32768]{};assert(GetModuleFileNameW(nullptr,file,32768));
    expected=hashFile(file);assert(expected.size()==64);
    assert(matches(GetCurrentProcess()));expected[0]=L'!';assert(!matches(GetCurrentProcess()));expected=hashFile(file);
    auto name=wstring(endpoint)+L"-fixture-"+std::to_wstring(GetCurrentProcessId());
    Handle stopEvent{CreateEventW(nullptr,TRUE,FALSE,nullptr)};halt=stopEvent.value;
    {
        auto cache=std::make_unique<graphs::Ring>();
        auto future=std::async(std::launch::async,[&]{recorder::collect(*cache,halt);});
        Sleep(5600);SetEvent(halt);future.get();ResetEvent(halt);
        auto t=graphs::now();
        size_t readings=0;
        for(auto& point:cache->rows)if(point.valid(t))++readings;
        assert(readings>0);
        std::cout<<"Boot graph sampler passed, aggregate samples "<<readings<<std::endl;
    }
    Handle pipe{createEndpoint(name.c_str())};assert(pipe.value!=INVALID_HANDLE_VALUE);
    auto result=std::async(std::launch::async,invokeAt,name.c_str(),r,GetCurrentProcessId());
    for(int i=0;i<100;++i){
        if(ConnectNamedPipe(pipe.value,nullptr)||GetLastError()==ERROR_PIPE_CONNECTED)break;
        Sleep(15);
    }
    if(!readable(pipe.value)){
        auto error=GetLastError();DisconnectNamedPipe(pipe.value);
        std::cerr<<"Transport error "<<error<<", client "<<result.get()<<std::endl;return 1;
    }
    serveOne(pipe.value);DisconnectNamedPipe(pipe.value);
    DWORD localSession{};assert(ProcessIdToSessionId(GetCurrentProcessId(),&localSession));
    assert(result.get()==ERROR_ACCESS_DENIED&&sessionId==localSession);
    put(preference,0);assert(!authorized(r));
    assert(!RegOverridePredefKey(HKEY_USERS,nullptr));RegCloseKey(key);RegCloseKey(root);
    assert(!RegDeleteTreeW(HKEY_CURRENT_USER,branch.c_str()));
    std::cout<<"Service ACL, client digest, scopes and denied operation passed\n";
}
