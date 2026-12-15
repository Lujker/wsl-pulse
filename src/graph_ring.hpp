#pragma once
// Shared format contains only aggregate readings. No paths, process IDs or names.
namespace graphs {
constexpr long long spacing=5000,day=86400000;
constexpr size_t capacity=day/spacing;
constexpr wchar_t cacheSetting[]=L"GraphCache.v1";
constexpr const char* fields[]={"cpu","memory","disk","down","up","gpu","user","kernel","total","commit","read","write","gpuEngine","gpuDriver"};
long long now(){
    FILETIME t{};GetSystemTimeAsFileTime(&t);
    return static_cast<long long>(pulse::value(t)/10000)-11644473600000LL;
}
struct Point {
    long long time;
    float values[14];
    bool valid(long long at)const{
        if(time<=at-day||time>at||time<=0)return false;
        for(auto v:values)if(!std::isfinite(v)||v< -1||v>1e8)return false;
        return values[0]<=100&&values[5]<=100&&values[8]>0&&values[1]>=0&&values[1]<=values[8];
    }
};
static_assert(sizeof(Point)==64);
template<class Json> Point capture(const Json& data,long long time){
    Point p{};p.time=time;
    for(size_t i=0;i<std::size(fields);++i){
        auto it=data.find(fields[i]);
        p.values[i]=it!=data.end()&&it->is_number()?it->template get<float>():-1.f;
    }
    return p;
}
size_t slot(long long t){return size_t(t/spacing)%capacity;}
struct Ring {
    Point rows[capacity];
    void write(const Point& p){
        auto& dst=rows[slot(p.time)];
        InterlockedExchange64(&dst.time,0);
        memcpy(dst.values,p.values,sizeof(p.values));
        InterlockedExchange64(&dst.time,p.time);
    }
    Point read(long long bucket,long long at)const{
        const auto& src=rows[size_t(bucket)%capacity];
        auto stamp=reinterpret_cast<const volatile long long*>(&src.time);
        auto before=*stamp;MemoryBarrier();
        if(before/spacing!=bucket)return {};
        Point p=src;MemoryBarrier();
        return *stamp==before&&p.time==before&&p.valid(at)?p:Point{};
    }
};
std::wstring channel(DWORD pid){
#ifdef PULSE_TEST
    return L"Local\\PulseGraph-Test-"+std::to_wstring(pid);
#else
    return L"Global\\WSLPulse-Graph-v1-"+std::to_wstring(pid);
#endif
}
}
