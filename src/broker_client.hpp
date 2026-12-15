DWORD invokeAt(const wchar_t* name,Request request,DWORD pid){
    Handle pipe(CreateFileW(name,GENERIC_READ|FILE_WRITE_DATA|SYNCHRONIZE,0,nullptr,OPEN_EXISTING,
        SECURITY_SQOS_PRESENT|SECURITY_IDENTIFICATION,nullptr));
    if(pipe.value==INVALID_HANDLE_VALUE)return GetLastError();
    ULONG serverId{};
    if(!GetNamedPipeServerProcessId(pipe.value,&serverId))return GetLastError();
    if(!pid||serverId!=pid)return ERROR_INVALID_OWNER;
    DWORD size{},result{};
    if(!WriteFile(pipe.value,&request,sizeof(request),&size,nullptr)||size!=sizeof(request))return ERROR_WRITE_FAULT;
    if(!ReadFile(pipe.value,&result,sizeof(result),&size,nullptr)||size!=sizeof(result))return ERROR_READ_FAULT;
    return result;
}
