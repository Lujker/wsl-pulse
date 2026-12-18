struct DriverGpu {
    struct Device;
    struct Utilization { unsigned gpu,memory; };
    HMODULE library{};
    using Shutdown=int(__cdecl*)();
    using SampleGpu=int(__cdecl*)(Device*,Utilization*);
    Shutdown shutdown{};
    SampleGpu sample{};
    std::vector<Device*> devices;
    template<class T>T function(const char* name){
        auto address=GetProcAddress(library,name);
        static_assert(sizeof(T)==sizeof(address));
        T result{};memcpy(&result,&address,sizeof(result));return result;
    }
    explicit DriverGpu(bool enabled=true){
        if(!enabled)return;
        library=LoadLibraryExW(L"nvml.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!library)return;
        auto init=function<int(__cdecl*)()>("nvmlInit_v2");
        auto finish=function<Shutdown>("nvmlShutdown");
        auto count=function<int(__cdecl*)(unsigned*)>("nvmlDeviceGetCount_v2");
        auto device=function<int(__cdecl*)(unsigned,Device**)>("nvmlDeviceGetHandleByIndex_v2");
        sample=function<SampleGpu>("nvmlDeviceGetUtilizationRates");
        if(!init||!finish||!sample||!count||!device||init()!=0)return;
        shutdown=finish;
        unsigned n{};
        if(count(&n)!=0)return;
        for(unsigned i=0;i<std::min(n,32u);++i){
            Device* handle{};
            if(device(i,&handle)==0&&handle)devices.push_back(handle);
        }
    }
    DriverGpu(const DriverGpu&)=delete;
    ~DriverGpu(){if(shutdown)shutdown();if(library)FreeLibrary(library);}
    double read()const{
        double result=-1;
        for(auto device:devices){
            Utilization rates{};
            if(sample(device,&rates)==0&&rates.gpu<=100)result=std::max(result,double(rates.gpu));
        }
        return result;
    }
};
inline void gpuReading(J& out,double driver,double engine){
    double peak=-1;
    if(driver>=0&&driver<=100){out["gpuDriver"]=driver;peak=driver;}
    if(engine>=0&&std::isfinite(engine)){
        engine=std::min(engine,100.);
        out["gpuEngine"]=engine;peak=std::max(peak,engine);
    }
    if(peak>=0)out["gpu"]=peak;
}
struct Counters {
    DriverGpu driver;
    std::map<int,DISK_PERFORMANCE> drives;
    std::optional<Ticks> lastCpu=readCpu();
    ULONGLONG sampled{},rediscover{};
    void physical(J& out){
        auto now=GetTickCount64();bool scan=now>=rediscover;
        if(scan)rediscover=now+60000;
        std::map<int,DISK_PERFORMANCE> next;ULONGLONG reads{},writes{},ops{},depth{},elapsed{};bool measured=false;
        for(int i=0;i<32;++i){
            if(!scan&&!drives.contains(i))continue;
            Handle drive(CreateFileW((L"\\\\.\\PhysicalDrive"+to_wstring(i)).c_str(),0,
                FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr));
            DISK_PERFORMANCE perf{};DWORD bytes{};
            if(drive.value==INVALID_HANDLE_VALUE||!DeviceIoControl(drive.value,IOCTL_DISK_PERFORMANCE,
                nullptr,0,&perf,sizeof(perf),&bytes,nullptr)||bytes<sizeof(perf))continue;
            next[i]=perf;
            if(!drives.contains(i))continue;
            const auto& prev=drives.at(i);
            if(perf.BytesRead.QuadPart<prev.BytesRead.QuadPart||perf.BytesWritten.QuadPart<prev.BytesWritten.QuadPart||
               perf.ReadTime.QuadPart<prev.ReadTime.QuadPart||perf.WriteTime.QuadPart<prev.WriteTime.QuadPart)continue;
            reads+=perf.BytesRead.QuadPart-prev.BytesRead.QuadPart;
            writes+=perf.BytesWritten.QuadPart-prev.BytesWritten.QuadPart;
            depth+=perf.QueueDepth;
            ops+=DWORD(perf.ReadCount-prev.ReadCount)+DWORD(perf.WriteCount-prev.WriteCount);
            elapsed+=(perf.ReadTime.QuadPart-prev.ReadTime.QuadPart)+(perf.WriteTime.QuadPart-prev.WriteTime.QuadPart);
            measured=true;
        }
        if(measured&&now>sampled){
            double factor=1000./double(now-sampled);
            out["disk"]=double(reads+writes)*factor/1048576.;
            out["read"]=double(reads)*factor/1048576.;
            out["write"]=double(writes)*factor/1048576.;
            out["iops"]=double(ops)*factor;
            out["queueDepth"]=depth;
            if(ops)out["latency"]=double(elapsed)/double(ops)/10000.;
        }
        drives.swap(next);sampled=now;
    }
    DWORD peakProcess{};
    double peakEngine{};
    PDH_HQUERY queryHandle{};PDH_HCOUNTER disk{},gpu{};
    struct Extra {const char* name;const wchar_t* path;double scale;PDH_HCOUNTER handle{};};
    Extra extra[12]={
        {"read",L"\\PhysicalDisk(_Total)\\Disk Read Bytes/sec",1048576},
        {"write",L"\\PhysicalDisk(_Total)\\Disk Write Bytes/sec",1048576},
        {"iops",L"\\PhysicalDisk(_Total)\\Disk Transfers/sec",1},
        {"queueDepth",L"\\PhysicalDisk(_Total)\\Current Disk Queue Length",1},
        {"latency",L"\\PhysicalDisk(_Total)\\Avg. Disk sec/Transfer",0.001},
        {"kernel",L"\\Processor(_Total)\\% Privileged Time",1},
        {"user",L"\\Processor(_Total)\\% User Time",1},
        {"frequency",L"\\Processor Information(_Total)\\Processor Frequency",1},
        {"threadCount",L"\\System\\Threads",1},
        {"processCount",L"\\System\\Processes",1},
        {"cache",L"\\Memory\\Cache Bytes",1073741824},
        {"faults",L"\\Memory\\Page Faults/sec",1}
    };
    explicit Counters(bool useDriver=true):driver(useDriver){
        if(PdhOpenQueryW(nullptr,0,&queryHandle))return;
        PdhAddEnglishCounterW(queryHandle,L"\\PhysicalDisk(_Total)\\Disk Bytes/sec",0,&disk);
        PdhAddEnglishCounterW(queryHandle,L"\\GPU Engine(*)\\Utilization Percentage",0,&gpu);
        for(auto& counter:extra)PdhAddEnglishCounterW(queryHandle,counter.path,0,&counter.handle);
        PdhCollectQueryData(queryHandle);
    }
    ~Counters(){if(queryHandle)PdhCloseQuery(queryHandle);}
    void read(J& out,bool identify=false){
        peakProcess=0;peakEngine=0;
        auto cpu=readCpu();
        if(cpu&&lastCpu&&cpu->kernel>=lastCpu->kernel&&cpu->user>=lastCpu->user&&cpu->idle>=lastCpu->idle){
            auto kernel=cpu->kernel-lastCpu->kernel,user=cpu->user-lastCpu->user,idle=cpu->idle-lastCpu->idle;
            if(kernel+user>0&&kernel>=idle){
                out["user"]=100.*user/(kernel+user);
                out["kernel"]=100.*(kernel-idle)/(kernel+user);
            }
        }
        lastCpu=cpu;
        PERFORMANCE_INFORMATION pi{sizeof(pi)};
        if(GetPerformanceInfo(&pi,sizeof(pi))){
            double gb=pi.PageSize/1073741824.;
            out["cache"]=pi.SystemCache*gb;
            out["commit"]=pi.CommitTotal*gb;
            out["commitLimit"]=pi.CommitLimit*gb;
            out["processCount"]=pi.ProcessCount;
            out["threadCount"]=pi.ThreadCount;
            out["handles"]=pi.HandleCount;
            out["kernelGB"]=pi.KernelTotal*gb;
        }
        double vendor=driver.read();
        gpuReading(out,vendor,-1);
        if(!queryHandle||PdhCollectQueryData(queryHandle)){physical(out);return;}
        PDH_FMT_COUNTERVALUE v{};
        for(auto& counter:extra){
            if(!out.contains(counter.name)&&counter.handle&&!PdhGetFormattedCounterValue(counter.handle,PDH_FMT_DOUBLE,nullptr,&v)&&v.CStatus<=1&&v.doubleValue>=0)
                out[counter.name]=v.doubleValue/counter.scale;
        }
        if(disk&&!PdhGetFormattedCounterValue(disk,PDH_FMT_DOUBLE,nullptr,&v)&&v.CStatus<=1)
            out["disk"]=v.doubleValue/1048576.;
        else physical(out);
        DWORD size{},count{};
        if(!gpu||!PdhGetFormattedCounterArrayW(gpu,PDH_FMT_DOUBLE,&size,&count,nullptr)||!size||size>16000000)return;
        std::vector<BYTE> buf(size);
        auto items=reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buf.data());
        if(PdhGetFormattedCounterArrayW(gpu,PDH_FMT_DOUBLE,&size,&count,items))return;
        std::map<wstring,double> engines;
        std::map<wstring,wstring> types;
        for(DWORD i=0;i<count;++i){
            if(items[i].FmtValue.CStatus>1)continue;
            wstring id=items[i].szName;auto pos=id.find(L"_luid");
            double value=items[i].FmtValue.doubleValue;
            if(pos!=wstring::npos&&value>=0&&value<=100){
                // Group processes by adapter LUID, physical device and engine node.
                auto end=id.find(L"_engtype_",pos);
                auto node=id.substr(pos,end-pos);
                engines[node]+=value;
                if(identify&&value>peakEngine&&id.starts_with(L"pid_")){
                    wchar_t* stop=nullptr;
                    auto candidate=wcstoul(id.c_str()+4,&stop,10);
                    if(candidate&&stop==id.c_str()+pos){peakProcess=candidate;peakEngine=value;}
                }
                if(end!=wstring::npos)types[node]=id.substr(end+9);
            }
        }
        double peak=-1;for(auto& it:engines)peak=std::max(peak,it.second);
        std::map<string,double> peaks;
        for(auto& [node,type]:types)if(!type.empty()){
            auto label=utf(type);
            peaks[label]=std::max(peaks[label],std::min(100.,engines.at(node)));
        }
        out["engines"]=peaks;
        gpuReading(out,vendor,peak);
    }
};
