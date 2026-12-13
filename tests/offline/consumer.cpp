// Cross-platform fixture. Resolve only a local function through an in-memory handle stub.
#include "wind_api.hpp"
#include <atomic>
#include <cstddef>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>
using namespace kilroy;
static_assert(sizeof(KilroyWindV1)==48 && offsetof(KilroyWindV1,published_ms)==16 &&
              offsetof(KilroyWindV1,weather_mask)==24 && offsetof(KilroyWindV1,applied)==44);
static int checks=0, refs=0, calls=0;
static void check(bool ok,const char* message){
    if(!ok)throw std::runtime_error(message);
    ++checks;
}
static WindFeed feed;
static uint64_t clockMs=100;
static bool loaded=false, exported=false;
static int fault=0;
static HMODULE mock_handle(){return reinterpret_cast<HMODULE>(&feed);}
static bool mock_acquire(unsigned flags,const wchar_t* name,HMODULE* out){
    check(!flags && std::wstring(name)==L"KilroyDynamicWind.asi","module identity");
    if(!loaded)return false;
    ++refs;*out=mock_handle();return true;
}
static int mock_read(KilroyWindV1* out,uint32_t bytes){
    check(refs==1 && bytes==48,"reference during poll");
    ++calls;
    if(!feed.read(out,bytes,clockMs))return 0;
    switch(fault){
    case 1:out->api++;break;
    case 2:out->size--;break;
    case 3:out->applied=std::numeric_limits<float>::quiet_NaN();break;
    case 4:out->target=std::numeric_limits<float>::infinity();break;
    case 5:out->mode=4;break;
    case 6:out->weather=1;break;
    case 7:out->published_ms=clockMs+1;break;
    case 8:out->published_ms=clockMs-501;break;
    case 9:out->flags &= ~KDW_FIELD_LIVE;break;
    case 10:out->flags &= ~KDW_CONTROLLER;break;
    case 11:out->flags &= ~KDW_BYPASS;break;
    case 12:return 0; // partially filled output on failure
    case 13:out->applied=-0.01f;break;
    case 14:out->target=1.01f;break;
    }
    return 1;
}
static KilroyReadWindV1Fn mock_resolve(HMODULE h,const char* name){
    check(h==mock_handle() && std::string(name)=="KilroyReadWindV1","export identity");
    return exported?mock_read:nullptr;
}
static void mock_release(HMODULE h){check(h==mock_handle() && refs==1,"balanced release");--refs;}
#define GetModuleHandleExW mock_acquire
#define GetProcAddress mock_resolve
#define FreeLibrary mock_release
#define GetTickCount64() clockMs
#include "../../examples/read_wind.cpp"
#undef GetModuleHandleExW
#undef GetProcAddress
#undef FreeLibrary
#undef GetTickCount64

static WindSettings settings;
static Front front;
static void publish(WeatherSample sample,bool ready=true){
    auto cmd=front.resolve(settings,ready,sample,clockMs);
    auto view=wind_display(settings,field_state(sample,clockMs),cmd,cmd.target,ready,false);
    view.yielding=ready && yielding(settings,sample,clockMs);
    view.transition=front.pending!=front.current;
    feed.update(clockMs,view,sample,cmd,cmd.target);
}
int main(){
    KilroyWindV1 raw{};
    auto unavailable=[&]{
        raw.flags=KDW_FIELD_LIVE;raw.weather_mask=65;raw.override_count=4;
        check(!query_wind(raw) && !raw.flags && !raw.weather_mask && !raw.override_count &&
              !raw.published_ms && !refs,"discard stale or rejected response");
        check(!poll_field() && !refs,"empty observation");
    };
    unavailable();
    loaded=true;unavailable();
    check(!calls,"absent module or missing export");
    exported=true;unavailable();
    settings.curve.cooperate=1;
    clockMs=1600;
    publish({100,65,true,true,1});
    check(query_wind(raw) && raw.weather_mask==65,"inclusive field lifetime");
    clockMs=1601;
    check(!feed.read(&raw,sizeof raw,clockMs) && raw.weather_mask==65,"expired field, untouched output");
    unavailable();
    publish({100,65,true,true,1});
    auto stale=poll_field();
    check(stale && !stale->fieldLive && !stale->mask && !stale->overrides && stale->native && !stale->yielding,"new stale publication");
    publish({1601,65,true,true,1});
    clockMs=1600;unavailable();
    clockMs=2101;
    auto storm=poll_field();
    check(storm && storm->mask==65 && storm->yielding && storm->overrides==1u,"inclusive publication lifetime");
    for(fault=1;fault<=14;++fault)unavailable();
    fault=0;
    clockMs=2102;unavailable();
    publish({2102,65,true,true,1});
    loaded=false;unavailable();loaded=true;
    check(query_wind(raw) && raw.weather==7,"reacquire");
    for(unsigned mode=0;mode<4;++mode)for(unsigned mask=0;mask<256;++mask)
    for(int ctrl=0;ctrl<3;++ctrl)for(bool ready:{false,true}){
        settings.mode=Mode(mode);
        const unsigned overrides=ctrl==1?0:2;
        publish({clockMs,mask,true,ctrl!=0,overrides},ready);
        auto v=poll_field();
        check(v && v->fieldLive && v->ready==ready && v->mask==(mask<128?mask:0u),"mask projection");
        check(v->overrides.has_value()==(ctrl!=0) && (!ctrl || *v->overrides==overrides),"count availability");
        check(v->yielding==(ctrl==2 && ready && mode!=3),"yield");
        check(v->native==(!ready || mode==3 || ctrl==2 || (!mode && !v->mask)),"bypass");
    }
    settings.mode=Mode::Adaptive;
    for(auto w:{WeatherSample{},WeatherSample{clockMs,65,false,true,5},WeatherSample{clockMs+1,65,true,true,1}}){
        publish(w);
        auto v=poll_field();
        check(v && !v->fieldLive && !v->mask && !v->overrides && v->native,"paused, absent or future field");
    }
    settings.curve.pace=2;
    publish({clockMs,32});
    clockMs+=250;
    publish({clockMs,2|1|8|16});
    auto mixed=poll_field();
    check(mixed && mixed->mask==27 && mixed->pending && mixed->applied==settings.calm,"observation vs held target");
    clockMs+=250;
    publish({clockMs,64|2|1});
    check(query_wind(raw) && raw.weather==7 && !(raw.flags&KDW_SETTLING),"storm priority");
    check(!refs,"no leaked handle");

    // Same published_ms, different field times. At 3001 only the snow record is usable.
    WindFeed concurrent;
    auto write=[&](bool snow){
        WeatherSample s{snow?2900u:1500u,snow?2u:1u};
        auto cmd=response(settings,true,s,3000);
        concurrent.update(3000,wind_display(settings,field_state(s,3000),cmd,cmd.target,true,false),s,cmd,cmd.target);
    };
    write(true);
    std::atomic<bool> torn=false;
    std::thread writer([&]{for(int i=0;i<40000;++i)write(i%2);});
    for(int i=0;i<40000;++i)
        if(concurrent.read(&raw,sizeof raw,3001) && (raw.weather_mask!=2 || raw.weather!=6))torn=true;
    writer.join();
    check(!torn && concurrent.read(&raw,sizeof raw,3001),"coherent field timestamp");
    std::cout<<"PASS "<<checks<<" API fixture checks, 6144 combinations, 40000 concurrent read attempts\n";
}
