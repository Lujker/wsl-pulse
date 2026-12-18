// Included inside desk. Terminal bytes stay in memory and never enter rule history.
namespace console {
constexpr UINT_PTR timer=73;
struct Session {
    wstring machine,folder;
    string shell;
    std::mutex guard;
    std::condition_variable pending;
    string output,input;
    std::atomic<bool> stop{},online{},finished{};
    std::atomic<DWORD> dimensions{};
    std::future<void> worker;
    bool announced=false,waiting=false;
    void append(const char* bytes,DWORD n){
        for(;;){
            std::unique_lock lock(guard);
            if(output.size()<262144){output.append(bytes,n);return;}
            if(stop)return;
            lock.unlock();Sleep(12);
        }
    }
    void run(){
        if(!bootName(machine)||!runningNow(machine)||stop)return;
        Handle fromHost,toHost,readEnd,writeEnd;
        if(!CreatePipe(&fromHost.value,&writeEnd.value,nullptr,65536)||
           !CreatePipe(&readEnd.value,&toHost.value,nullptr,65536))return;
        auto dims=dimensions.load();
        auto size=[](DWORD d){return COORD{short(LOWORD(d)),short(HIWORD(d))};};
        HPCON pc{};
        if(FAILED(CreatePseudoConsole(size(dims),fromHost.value,toHost.value,0,&pc)))return;
        fromHost.reset();toHost.reset();
        Handle proc;
        SIZE_T n=0;InitializeProcThreadAttributeList(nullptr,1,0,&n);
        std::vector<char> attrs(n);
        STARTUPINFOEXW si{};si.StartupInfo.cb=sizeof(si);si.lpAttributeList=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attrs.data());
        if(InitializeProcThreadAttributeList(si.lpAttributeList,1,0,&n)){
            if(UpdateProcThreadAttribute(si.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE,pc,sizeof(pc),nullptr,nullptr)){
                // cwd is a distinct, quoted wsl.exe argument, never shell source.
                auto cmd=wstring(L"wsl.exe -d ")+machine+L" --cd "+(folder==L"~"?L"~":L"\""+folder+L"\"")+
                    L" --exec /bin/sh -c \"printf '\\033]0;wpid=%s\\007' $$; export TERM=xterm-256color; exec "+
                    (shell=="bash"?L"/bin/bash":shell=="zsh"?L"zsh":shell=="sh"?L"/bin/sh":L"${SHELL:-/bin/sh}")+L" -i\"";
                PROCESS_INFORMATION pi{};
                if(!guestBlocked(machine)&&CreateProcessW(systemFile(L"wsl.exe").c_str(),cmd.data(),nullptr,nullptr,FALSE,EXTENDED_STARTUPINFO_PRESENT,
                                  nullptr,nullptr,&si.StartupInfo,&pi)){
                    CloseHandle(pi.hThread);proc.value=pi.hProcess;
                }
            }
            DeleteProcThreadAttributeList(si.lpAttributeList);
        }
        if(!proc.value){ClosePseudoConsole(pc);return;}
        online=true;
        std::thread drain([&]{
            char buf[16384];DWORD count{};
            while(ReadFile(readEnd.value,buf,sizeof(buf),&count,nullptr)&&count)append(buf,count);
        });
        std::thread writer([&]{
            while(!stop){
                string data;
                {
                    std::unique_lock lock(guard);
                    pending.wait(lock,[&]{return stop||!input.empty();});
                    if(stop)break;
                    data.swap(input);
                }
                for(size_t bytesSent=0;bytesSent<data.size()&&!stop;){
                    DWORD sent{};
                    if(!WriteFile(writeEnd.value,data.data()+bytesSent,DWORD(data.size()-bytesSent),&sent,nullptr)||!sent)return;
                    bytesSent+=sent;
                }
            }
        });
        while(!stop&&WaitForSingleObject(proc.value,40)==WAIT_TIMEOUT){
            if(dims!=dimensions.load()){dims=dimensions.load();ResizePseudoConsole(pc,size(dims));}
        }
        // Keep draining while ConPTY sends its final frame. Never wait on the UI thread.
        {std::lock_guard lock(guard);stop=true;}
        pending.notify_one();
        CancelSynchronousIo(writer.native_handle());
        ClosePseudoConsole(pc);
        writer.join();writeEnd.reset();drain.join();
    }
    void start(){
        worker=std::async(std::launch::async,[this]{try{run();}catch(...){}finished=true;});
    }
    ~Session(){stop=true;if(worker.valid())worker.wait();}
};
std::map<int,std::unique_ptr<Session>> sessions;
bool active(){for(auto& it:sessions)if(!it.second->finished&&!it.second->stop)return true;return false;}
void closeAll(){for(auto& it:sessions)it.second->stop=true;sessions.clear();}
void pump(){
    for(auto it=sessions.begin();it!=sessions.end();){
        auto& term=*it->second;
        J packet={{"id",it->first}};
        if(term.online&&!term.announced){term.announced=true;packet["online"]=true;}
        if(!term.waiting){
            string data;
            {std::lock_guard lock(term.guard);
             data=term.output.substr(0,32768);term.output.erase(0,data.size());}
            if(!data.empty()){
                constexpr char digits[]="0123456789abcdef";
                string hex;hex.reserve(data.size()*2);
                for(unsigned char c:data){hex+=digits[c>>4];hex+=digits[c&15];}
                term.waiting=true;packet["hex"]=std::move(hex);
            }
        }
        bool ended=term.finished&&!term.waiting;
        if(ended){std::lock_guard lock(term.guard);ended=term.output.empty();}
        if(ended){
            packet["ended"]=true;it=sessions.erase(it);
        }else ++it;
        if(packet.size()>1)send({{"console",packet}});
    }
    if(sessions.empty()&&window)KillTimer(window,timer);
}
void handle(const J& j){
    auto id=j.at("id").get<int>();auto op=j.at("op").get<string>();
    auto entry=sessions.find(id);
    auto dims=[&](){return DWORD(MAKELONG(std::clamp(j.at("cols").get<int>(),10,400),std::clamp(j.at("rows").get<int>(),2,150)));};
    if(op=="open"){
        auto machine=wide(j.at("machine")),path=wide(j.at("folder"));
        auto shell=j.value("shell","default");
        bool valid=id>0&&entry==sessions.end()&&sessions.size()<6&&bootName(machine)&&available(machine)&&isUp(machine)&&
            !IsUserAnAdmin()&&!path.empty()&&path.size()<=1024&&(path==L"~"||path.front()==L'/')&&
            path.find_first_of(L"\"\\")==wstring::npos&&std::none_of(path.begin(),path.end(),[](wchar_t c){return c<32;})&&
            (shell=="default"||shell=="bash"||shell=="zsh"||shell=="sh");
        if(!valid){send({{"console",{{"id",id},{"ended",true}}}});return;}
        auto t=std::make_unique<Session>();t->machine=machine;t->folder=path;t->dimensions=dims();t->shell=shell;
        t->start();sessions[id]=std::move(t);SetTimer(window,timer,24,nullptr);return;
    }
    if(entry==sessions.end())return;
    auto& term=*entry->second;
    if(op=="ack")term.waiting=false;
    if(op=="resize")term.dimensions=dims();
    if(op=="close"){term.stop=true;term.waiting=false;}
    if(op=="input"){
        auto data=j.at("data").get<string>();
        std::lock_guard lock(term.guard);
        if(data.size()<=65536&&term.input.size()+data.size()<262144){
            term.input+=data;term.pending.notify_one();
        }
    }
}
}
