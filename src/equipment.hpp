// Hardware identity is read on a worker and kept in this process only.
// Never request machine identifiers, MAC addresses, serials or volume labels.
namespace equipment {
J cache;
std::future<J> work;
ULONGLONG next{};
wstring text(IWbemClassObject* row,const wchar_t* name){
    _variant_t value;
    if(FAILED(row->Get(name,0,&value,nullptr,nullptr))||value.vt==VT_NULL||value.vt==VT_EMPTY)return {};
    try{value.ChangeType(VT_BSTR);}catch(...){return {};}
    wstring out=value.bstrVal?value.bstrVal:L"";
    while(!out.empty()&&iswspace(out.back()))out.pop_back();
    auto start=out.find_first_not_of(L" \t");
    return start==wstring::npos?L"":out.substr(start,140);
}
unsigned long long number(IWbemClassObject* row,const wchar_t* name){
    return wcstoull(text(row,name).c_str(),nullptr,10);
}
struct Provider {
    ComPtr<IWbemServices> host;
    Provider(IWbemLocator* locator,const wchar_t* path){
        if(!locator||FAILED(locator->ConnectServer(_bstr_t(path),nullptr,nullptr,nullptr,WBEM_FLAG_CONNECT_USE_MAX_WAIT,nullptr,nullptr,&host)))return;
        if(FAILED(CoSetProxyBlanket(host.Get(),RPC_C_AUTHN_WINNT,RPC_C_AUTHZ_NONE,nullptr,
            RPC_C_AUTHN_LEVEL_CALL,RPC_C_IMP_LEVEL_IMPERSONATE,nullptr,EOAC_NONE)))host.Reset();
    }
    template<class F> void query(const wchar_t* statement,F add){
        if(!host)return;
        ComPtr<IEnumWbemClassObject> list;
        if(FAILED(host->ExecQuery(_bstr_t(L"WQL"),_bstr_t(statement),WBEM_FLAG_FORWARD_ONLY|WBEM_FLAG_RETURN_IMMEDIATELY,nullptr,&list)))return;
        for(int i=0;i<64;i++){
            ComPtr<IWbemClassObject> row;ULONG n{};
            if(list->Next(2000,1,&row,&n)!=S_OK||!n)break;
            add(row.Get());
        }
    }
};
// Firmware describes memory devices, which can include unwired channels.
unsigned verifiedSlots(const wstring& maker,const wstring& model,int modules){
    // https://www.msi.com/Motherboard/B460M-A-PRO/Specification
    auto is=[](const wstring& value,const wchar_t* expected){return !_wcsicmp(value.c_str(),expected);};
    if((is(maker,L"Micro-Star International Co., Ltd.")||is(maker,L"MSI"))&&
       (is(model,L"B460M-A PRO (MS-7C88)")||is(model,L"B460M-A PRO"))&&modules>0&&modules<=2)return 2;
    return 0;
}
// Adapter LUIDs are meaningful only within this scan. Keep them out of the UI
// and never discard a second adapter merely because its model name matches.
J graphics(const std::vector<DXGI_ADAPTER_DESC1>& adapters){
    J result=J::array();
    std::set<std::pair<LONG,DWORD>> seen;
    for(const auto& desc:adapters){
        if(desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)continue;
        const auto id=desc.AdapterLuid;
        if((id.HighPart||id.LowPart)&&!seen.emplace(id.HighPart,id.LowPart).second)continue;
        result.push_back({{"name",utf(desc.Description)},{"gib",desc.DedicatedVideoMemory/1073741824.}});
    }
    return result;
}
J scan(){
    Apartment apt;
    J result={{"cpu",J::array()},{"disks",J::array()},{"network",J::array()}};
    ComPtr<IWbemLocator> locator;
    CoCreateInstance(CLSID_WbemLocator,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&locator));
    Provider cim(locator.Get(),L"ROOT\\CIMV2");
    cim.query(L"SELECT Name,NumberOfCores,NumberOfLogicalProcessors,MaxClockSpeed FROM Win32_Processor",[&](auto row){
        result["cpu"].push_back({{"name",utf(text(row,L"Name"))},{"cores",number(row,L"NumberOfCores")},
            {"threads",number(row,L"NumberOfLogicalProcessors")},{"mhz",number(row,L"MaxClockSpeed")}});
    });
    wstring maker,model;unsigned boards{};
    cim.query(L"SELECT Manufacturer,Product FROM Win32_BaseBoard",[&](auto row){
        ++boards;maker=text(row,L"Manufacturer");model=text(row,L"Product");
        result["board"]={{"maker",utf(maker)},{"model",utf(model)}};
    });
    cim.query(L"SELECT SMBIOSBIOSVersion FROM Win32_BIOS",[&](auto row){result["bios"]=utf(text(row,L"SMBIOSBIOSVersion"));});
    unsigned long long bytes{},slots{},speed{},fastest{};int modules{};
    bool completeType=true,completeForm=true,configured=true,allRates=true;
    std::set<string> types,forms;
    cim.query(L"SELECT Capacity,ConfiguredClockSpeed,Speed,SMBIOSMemoryType,FormFactor FROM Win32_PhysicalMemory",[&](auto row){
        auto capacity=number(row,L"Capacity");if(!capacity)return;
        bytes+=capacity;++modules;
        result["dimms"].push_back(capacity/1073741824.);
        auto rate=number(row,L"ConfiguredClockSpeed");
        if(!rate||rate==65535){rate=number(row,L"Speed");configured=false;}
        if(!rate||rate==65535){rate=0;allRates=false;}
        fastest=std::max(fastest,rate);
        if(rate&&(!speed||speed>rate))speed=rate;
        switch(number(row,L"SMBIOSMemoryType")){
            case 21:types.insert("DDR2");break;case 29:types.insert("LPDDR3");break;
            case 24:types.insert("DDR3");break;case 26:types.insert("DDR4");break;case 30:types.insert("LPDDR4");break;
            case 34:types.insert("DDR5");break;case 35:types.insert("LPDDR5");break;
            default:completeType=false;
        }
        switch(number(row,L"FormFactor")){case 8:forms.insert("DIMM");break;case 12:forms.insert("SO-DIMM");break;default:completeForm=false;}
    });
    cim.query(L"SELECT MemoryDevices FROM Win32_PhysicalMemoryArray WHERE Use=3",[&](auto row){auto count=number(row,L"MemoryDevices");if(count<65535)slots+=count;});
    result["ram"]={{"gib",bytes/1073741824.},{"speed",allRates?speed:0},{"fastest",fastest},{"configured",configured},{"modules",modules},{"slots",boards==1?verifiedSlots(maker,model,modules):0},{"reported",slots},
        {"type",completeType&&types.size()==1?*types.begin():""},{"form",completeForm&&forms.size()==1?*forms.begin():""}};
    Provider storage(locator.Get(),L"ROOT\\Microsoft\\Windows\\Storage");
    std::map<unsigned long long,string> letters;
    storage.query(L"SELECT DiskNumber,DriveLetter FROM MSFT_Partition",[&](auto row){
        auto letter=text(row,L"DriveLetter");auto ch=letter.size()==1?int(letter[0]):_wtoi(letter.c_str());
        if(ch>='A'&&ch<='Z')letters[number(row,L"DiskNumber")]+=string(1,char(ch))+": ";
    });
    // A physical storage device ID need not be the disk number used by partitions.
    // Only attach letters where Windows confirms the number, name and capacity.
    std::map<unsigned long long,std::pair<wstring,unsigned long long>> numbered;
    storage.query(L"SELECT Number,FriendlyName,Size FROM MSFT_Disk",[&](auto row){
        if(!text(row,L"Number").empty())numbered[number(row,L"Number")]={text(row,L"FriendlyName"),number(row,L"Size")};
    });
    std::map<unsigned long long,J> disks;
    storage.query(L"SELECT DeviceId,FriendlyName,Size,MediaType,BusType FROM MSFT_PhysicalDisk",[&](auto row){
        auto id=text(row,L"DeviceId");
        auto name=text(row,L"FriendlyName");auto capacity=number(row,L"Size");
        if(name.empty()&&!capacity)return;
        auto index=number(row,L"DeviceId"),kind=number(row,L"MediaType"),bus=number(row,L"BusType");
        bool match=!name.empty()&&capacity&&!id.empty()&&id.find_first_not_of(L"0123456789")==wstring::npos&&
            numbered.contains(index)&&numbered[index]==std::make_pair(name,capacity);
        auto diskKey=index;
        while(disks.contains(diskKey))++diskKey;
        disks[diskKey]={{"name",utf(name)},{"gib",capacity/1073741824.},
            {"letters",match?letters[index]:""},{"media",kind==4?"SSD":kind==3?"HDD":""},
            {"bus",bus==17?"NVMe":bus==11?"SATA":bus==7?"USB":bus==10?"SAS":""}};
    });
    if(disks.empty())cim.query(L"SELECT Index,Model,Size FROM Win32_DiskDrive",[&](auto row){
        auto index=number(row,L"Index");
        disks[index]={{"name",utf(text(row,L"Model"))},{"gib",number(row,L"Size")/1073741824.},{"letters",letters[index]}};
    });
    for(auto& d:disks)result["disks"].push_back(d.second);
    MIB_IF_TABLE2* raw{};
    if(!GetIfTable2(&raw)){
        std::unique_ptr<MIB_IF_TABLE2,decltype(&FreeMibTable)> table(raw,FreeMibTable);
        for(ULONG i=0;i<table->NumEntries;++i){
            auto& nic=table->Table[i];
            if(!nic.InterfaceAndOperStatusFlags.HardwareInterface||nic.OperStatus!=IfOperStatusUp)continue;
            result["network"].push_back({{"name",utf(nic.Description)},{"type",nic.Type==71?"Wi-Fi":nic.Type==6?"Ethernet":"Network"},{"mbps",nic.ReceiveLinkSpeed==~0ull?0:nic.ReceiveLinkSpeed/1000000}});
        }
    }
    std::vector<DXGI_ADAPTER_DESC1> adapters;
    ComPtr<IDXGIFactory1> factory;
    if(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))))for(UINT i=0;i<16;++i){
        ComPtr<IDXGIAdapter1> graphicsAdapter;DXGI_ADAPTER_DESC1 desc{};
        if(FAILED(factory->EnumAdapters1(i,&graphicsAdapter)))break;
        if(SUCCEEDED(graphicsAdapter->GetDesc1(&desc)))adapters.push_back(desc);
    }
    result["gpu"]=graphics(adapters);
    return result;
}
void publish(){if(cache.is_object())primary.send({{"equipment",cache}});}
void poll(ULONGLONG now){
    if(done(work)){cache=work.get();publish();}
    if(primary.visible()&&view==0&&!work.valid()&&now>=next){
        next=now+300000;work=std::async(std::launch::async,scan);
    }
}
}
