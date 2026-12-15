wstring hashFile(const fs::path& path){
    std::ifstream in(path,std::ios::binary);
    BCRYPT_ALG_HANDLE alg{};BCRYPT_HASH_HANDLE hash{};BYTE bytes[32]{};
    if(!in||BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return {};
    bool ok=BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0)>=0;
    std::vector<BYTE> buf(1<<18);
    while(ok&&in){
        in.read(reinterpret_cast<char*>(buf.data()),buf.size());
        if(in.gcount())ok=BCryptHashData(hash,buf.data(),ULONG(in.gcount()),0)>=0;
    }
    ok=ok&&in.eof()&&BCryptFinishHash(hash,bytes,sizeof(bytes),0)>=0;
    if(hash)BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(alg,0);
    wstring hex;
    if(ok)for(auto b:bytes)hex+=std::format(L"{:02x}",b);
    return hex;
}
