// StartupApproved is a Windows implementation detail. Unknown encodings stay read-only.
struct Approval {
    enum class State { Default, Enabled, Disabled, Unknown };
    State state=State::Unknown;
    std::array<BYTE,12> bytes{};
    bool on()const{return state==State::Enabled||state==State::Default;}
    bool known()const{return state!=State::Unknown;}
    bool writable()const{return state==State::Default||(known()&&(bytes[0]==2||bytes[0]==3));}
};
wstring approvalPath(bool link,bool x86=false){
    return wstring(L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\")+
        (link?L"StartupFolder":x86?L"Run32":L"Run");
}
Approval readApproval(HKEY root,const wstring& name,bool link,bool x86=false){
    Approval value;DWORD n=DWORD(value.bytes.size());
    auto rc=RegGetValueW(root,approvalPath(link,x86).c_str(),name.c_str(),RRF_RT_REG_BINARY,nullptr,value.bytes.data(),&n);
    if(rc==ERROR_FILE_NOT_FOUND||rc==ERROR_PATH_NOT_FOUND)value.state=Approval::State::Default;
    else if(!rc&&n==value.bytes.size()&&!value.bytes[1]&&!value.bytes[2]&&!value.bytes[3]){
        switch(value.bytes[0]){
        case 2:case 6:value.state=Approval::State::Enabled;break;
        case 3:case 7:value.state=Approval::State::Disabled;break;
        }
    }
    return value;
}
