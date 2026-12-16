// Windows GDI+ offscreen replay. No window or live game.
#include "hud.hpp"
#include "wind_alerts.hpp"
#include "version.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <cstdio>
#include <stdexcept>
#include <vector>
using namespace kilroy;
using Clock=std::chrono::steady_clock;
static void ensure(bool value,const char* msg){if(!value)throw std::runtime_error(msg);}
static void step(HudState& s,WindTimeline& t,int i){
    s.wind.mode=Mode::Adaptive;s.wind.field={FieldStatus::Live,32,Weather::Sunny};
    s.wind.actual=s.wind.target=25;
    auto sample=s.wind;
    if(i<241)sample.actual=sample.target=(i*7/13)%75+20;
    t.observe(1000+250ull*i,sample,i%91==21,i%111<8,i%107==42,0,
              i%67==19?unsigned(StormStart|OverrideStart|Failure|ActorSwap|Restored):0u);
    s.control=i%21?OverrideState::Clear:OverrideState::Yield;
    s.overrides=i%21?0:2;
    const float input=.3f+.004f*(i%22);
    s.health={Health::Verified,L"Filter verified",input,.25f*input,.25f,.25f};
}
static void run(int w,int h,bool wide,bool timings,bool animate=false){
    HudState s;s.panel=true;s.motion.cinematic=wide;
    WindTimeline t;s.timeline=&t;
    HudSurface surface,ref;
    ensure(surface.resize(w,h) && ref.resize(w,h),"resize");
    for(int i=0;i<=240;++i)step(s,t,i);
    ensure(surface.paint(s) && ref.paint(s),"init");
    const auto startGdi=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
    const size_t bytes=size_t(w)*h*4;
    std::vector<double> full,patch;
    constexpr int count=96;
    for(int i=0;i<(timings?count:16);++i){
        const bool onlyHealth=!timings && (i%4==3);
        const bool onlyChart=i%2==0;
        const auto previous=s.health;
        if(!onlyHealth)step(s,t,241+i);
        else s.health={Health::Waiting,L"Quiet / no ratio"};
        if(!timings){
            s.alert=i>=4 && i<10?core_alert(i<8?WindIssue::Database:WindIssue::Stalled):HudAlert{};
            if(i==13)s.health={Health::Problem,L"Weather reader unstable"};
            if(i==1 || i==9)s.health={Health::Fault,L"Character switch on hold"};
        }
        if(onlyChart)s.health=previous;
        const bool moving=animate || (!timings && (i==2 || i==6 || i==13));
        if(moving){s.motion.flow=float((i+1)%31)/31;s.motion.time=float((i+1)%78)/78;}
        auto paint=[&](bool incremental){
            auto& dst=incremental?surface:ref;
            const auto start=Clock::now();
            bool ok=false;
#if KILROY_BUILD >= 39
            if(incremental && dst.can_refresh()){
                ok=(!moving || dst.animate(s.wind,s.motion)) && dst.refresh(s,!onlyHealth,!onlyChart);
            }else
#endif
            ok=dst.paint(s);
            ensure(ok,"paint");
            const double ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
            if(i>=6)(incremental?patch:full).push_back(ms);
        };
        paint((i/2)%2==0);paint((i/2)%2!=0);
        if(std::memcmp(surface.pixels(),ref.pixels(),bytes)){
            size_t at=0;while(at<bytes && surface.pixels()[at]==ref.pixels()[at])++at;
            std::printf("Mismatch %dx%d wide=%d step=%d at %zu,%zu\n",w,h,int(wide),i,at/4%w,at/4/w);
            throw std::runtime_error("refresh differs from full repaint");
        }
    }
    ensure(GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS)==startGdi,"GDI handles");
#if KILROY_BUILD >= 39
    ensure(surface.can_refresh()==(w>=633 && h>=414),"safe scale");
    ensure(surface.resize(520,322) && !surface.can_refresh(),"resize invalidation");
    ensure(!surface.refresh(s,true,true),"no stale panel reuse");
#endif
    if(timings){
        std::sort(full.begin(),full.end());std::sort(patch.begin(),patch.end());
        auto p=[](const auto& sorted,size_t q){return sorted[(sorted.size()-1)*q/100];};
        std::printf("B%d %dx%d wide=%d animated=%d n=%zu full_ms p50=%.4f p95=%.4f update_ms p50=%.4f p95=%.4f\n",
            KILROY_BUILD,w,h,int(wide),int(animate),full.size(),p(full,50),p(full,95),p(patch,50),p(patch,95));
    }
}
static void replay(){
    HudCadence cadence;
    unsigned frames=0;
    for(uint64_t us=0;us<60000000;us+=16000)if(cadence.due(1,us))++frames;
    std::printf("Balanced updates over 60s at 16ms worker interval %u\n",frames);
    // Probe a worker sleep between valid readings. A quiet interval cannot
    // count toward the minimum post-fault evidence window.
    FilterMeter meter;RecoveryCheck r;r.arm(1,0);
    meter.command(.25f,2);
    auto matched=[&](uint64_t now){meter.read(1,.25f,.25f,now);return r.verify(now,meter,true);};
    ensure(!matched(1000) && !matched(1500),"premature");
    bool early=matched(10000);
    std::printf("Recovered on first reading after 8.5s gap %s\n",early?"yes":"no");
#if KILROY_BUILD >= 39
    ensure(!early && !matched(10500) && matched(11000),"fresh readings required after a gap");
    ensure(frames>=1798 && frames<=1801,"cadence drift");
    ensure(cadence.due(1,91000000) && !cadence.due(1,91000001),"no catch-up burst");
    ensure(cadence.due(1,5) && !cadence.due(1,6),"clock regression");
    CallWatch calls;calls.stalled=true;
    calls.observe(1,1,false,true,500,true);
    calls.observe(1,2,false,true,1000,true);
    calls.observe(1,3,false,true,5000,true);
    ensure(calls.stalled && calls.good==1,"stall cannot heal across a gap");
    calls.observe(1,4,false,true,5500,false);
    ensure(calls.stalled && !calls.good,"unfocused");
    for(int i=0;i<3;++i)calls.observe(1,5+i,false,true,6000+500*i,true);
    ensure(!calls.stalled,"manual resume without a reader");
#endif
}
int main(int argc,char** argv){
    Gdiplus::GdiplusStartupInput init;ULONG_PTR token=0;
    if(Gdiplus::GdiplusStartup(&token,&init,nullptr)!=Gdiplus::Ok)return 2;
    int result=0;
    try{
        replay();
        if(argc==2 && std::strcmp(argv[1],"--ultrawide")==0){
            for(unsigned dpi:{96u,144u}){
                const auto panel=hud_layout(5120,1440,dpi,true,{1,0,false});
                std::printf("Client 5120x1440 at %u DPI, default scale\n",dpi);
                for(bool wide:{false,true})for(bool moving:{false,true})
                    run(panel.width,panel.height,wide,true,moving);
            }
            std::puts("PASS 768 ultrawide comparisons with and without panorama motion.");
        }else{
        for(bool wide:{false,true}){
            for(int w:{481,632,633,689,845,1001,1055,1266,1451,1687})run(w,(w*552+422)/844,wide,false);
            for(int n:{1,2})run(n*844,n*552,wide,true);
        }
        std::puts("PASS 704 pixel comparisons, 24 scale/layout cases, stable GDI count. Offscreen only.");
        }
    }catch(const std::exception& e){std::printf("FAIL %s\n",e.what());result=1;}
    Gdiplus::GdiplusShutdown(token);
    return result;
}
