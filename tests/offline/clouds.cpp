#include <windows.h>
#include "weather_mailbox.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace kilroy;
static unsigned checks;
static void check(bool ok,const char* what){
    if(!ok)throw std::runtime_error(what);
    ++checks;
}
static bool close_to(float a,float b){return std::abs(a-b)<1.e-5f;}
static float trace(Front& f,WindSettings& w,uint64_t t,unsigned mask,float cover,unsigned overrides=0){
    return f.resolve(w,true,{t,mask,true,true,overrides,cover},t).target;
}
// Rain may be transient. Until confirmation, a dry mean must not jump
// to the binary cloud ceiling or to Calm. No wet sample enters the dry filter.
static void rain_boundary(){
    for(int pace:{0,1,2})for(unsigned mask:{16u,32u,48u})for(unsigned rain:{1u,17u,33u,49u}){
        WindSettings s;s.calm=.2f;s.curve.cloud=50;s.curve.followClouds=1;s.curve.pace=pace;
        Front dry;
        for(unsigned i=1;i<=4;++i)trace(dry,s,250*i,mask,.5f);
        auto pendingRain=dry;
        const unsigned wait=pace==2?1250:pace==1?500:250;
        for(unsigned delay=0;delay<wait;delay+=250){
            const uint64_t t=1250+delay;
            check(close_to(trace(pendingRain,s,t,rain,1.f),.4f),"rain pending lost dry mean");
            check(!pendingRain.sky.samples && pendingRain.rain.dryAt==1000 && pendingRain.rain.dryCover==.5f,"rain entered dry filter");
            for(uint64_t offset=0;offset<250;offset+=16)
                check(close_to(pendingRain.resolve(s,true,{t,rain,true,true,0,0.f},t+offset).target,.4f),"repeat changed dry mean");
        }
        check(close_to(trace(pendingRain,s,1250+wait,rain,.99f),.6f) && !pendingRain.sky.samples,"confirmed rain did not take over");
        auto flicker=dry;
        for(unsigned n=0;n<128;++n){
            check(close_to(trace(flicker,s,1250+1000*n,rain,1.f),.4f),"rain flicker");
            check(close_to(trace(flicker,s,1500+1000*n,mask,.5f),.4f) && flicker.sky.samples==1,"clean dry restart");
            check(close_to(trace(flicker,s,1750+1000*n,mask,.5f),.4f) && flicker.sky.samples==2,"dry hold");
            check(close_to(trace(flicker,s,2000+1000*n,mask,.5f),.4f) && flicker.sky.active(),"dry reacquisition");
        }
        for(int interruption=0;interruption<9;++interruption){
            auto cut=dry;trace(cut,s,1250,rain,1.f);
            auto cfg=s;
            WeatherSample input{1300,rain,true,true,0,.5f};
            uint64_t now=1300;
            switch(interruption){
              case 0:input.safe=false;break;
              case 1:input.overrides=1;break;
              case 2:input.hasController=false;break;
              case 3:input.cover=-1;break;
              case 4:now=2801;break;
              case 5:input.mask=65;break;
              case 6:cfg.curve.followClouds=0;break;
              case 7:cfg.mode=Mode::Manual;break;
              case 8:input.mask=0;break;
            }
            const auto result=cut.resolve(cfg,true,input,now);
            check(!cut.sky.samples,"dry filter survived unsafe input");
            if(interruption==0 || interruption==4 || interruption==8)check(result.bypass,"missing bypass");
            if(interruption==5)check(!result.bypass && result.target==1.f,"storm delayed");
        }
        auto expired=dry;
        trace(expired,s,2300,rain,.9f);
        check(expired.rain.holding && !expired.sky.active(),"dry hold not marked");
        trace(expired,s,2501,mask,1.f);
        check(!expired.rain.holding && expired.sky.samples==1,"old dry history revived");
        auto equivalent=dry;
        s.curve.rain=25;
        check(close_to(trace(equivalent,s,1250,rain,.8f),.4f) && equivalent.pending==Weather::Rain && equivalent.current!=Weather::Rain &&
              !equivalent.sky.samples,"equal effective wind stays level during confirmation");
        check(close_to(trace(equivalent,s,1250+wait,rain,.8f),.4f) && equivalent.current==Weather::Rain,"equal command still confirms");
        s.curve.rain=50;
        auto edit=dry;trace(edit,s,1250,rain,.99f);
        s.calm=.1f;
        check(close_to(trace(edit,s,1300,rain,.25f),.325f),"pending rain ignored Calm edit");
    }
}

static void run(){
    rain_boundary();
    WindSettings w; w.calm=.2f;w.curve.cloud=50;
    Front f;
    for(unsigned i=1;i<=50;i++)check(close_to(trace(f,w,i*250,16,.01f),.6f) && !f.sky.samples,"opt-in");
    w.curve.followClouds=1;
    check(close_to(trace(f,w,13000,32,.5f),.6f),"normal transition while collecting");
    for(unsigned i=0;i<1000;++i)trace(f,w,13000,32,.5f);
    check(f.sky.samples==1,"repeated worker ticks never confirm a sample");
    trace(f,w,13250,32,.5f);
    check(close_to(trace(f,w,13500,32,.5f),.4f) && f.sky.active(),"half sky");
    check(close_to(trace(f,w,13750,32,1),.4f) && close_to(trace(f,w,14000,16,.5f),.4f),"spike suppressed");
    check(close_to(trace(f,w,14250,64,.9f),1.f) && !f.sky.samples,"instant storm");
    check(close_to(trace(f,w,14500,32,0),1.f) && !f.sky.samples,"storm hold");
    check(close_to(trace(f,w,14750,32,0),.6f) && f.sky.samples==1 && f.clearing.active(),"fresh history, bounded storm release");
    trace(f,w,15000,32,0);
    check(close_to(trace(f,w,15250,32,0),.2f) && !f.clearing.active(),"three clear readings restore Calm");
    check(close_to(trace(f,w,15500,32,1,1),.2f) && !f.sky.samples,"external controller exclusion");
    w.curve.cooperate=1;
    check(f.resolve(w,true,{15750,16,true,true,1,.5f},15750).bypass,"external handoff");
    w.curve.cooperate=0;
    const float nan=std::numeric_limits<float>::quiet_NaN();
    for(float bad:{-1.f,-.0001f,1.0001f,nan,std::numeric_limits<float>::infinity()}){
        for(int i=1;i<5;++i)check(close_to(trace(f,w,i*250,16,bad),.6f) && !f.sky.samples,"reject bad cover");
    }
    check(!fresh(sky_message(3000,16,1,1,0,.5f,1500),3001),"never refresh delayed reading");
    check(sky_message(3000,16,1,1,0,.5f,1499).unavailable,"drop expired");
    check(sky_message(3000,16,1,1,0,.5f,3001).unavailable,"reject future");
    check(!sky_message(3000,16,0,1,0,1,0).safe,"pause without timestamp");
    check(sky_message(3000,16,1,0,0,.5f,2999).cover<0,"require controller");
    check(sky_message(3000,16,1,1,0,0,2999).cover==0,"allow real zero");
    WeatherMailbox box;box.put(weather_message(2250,0,0));box.put(sky_message(3000,16,1,1,0,.5f,2000));
    check(!box.get().safe,"late weather cannot undo pause");
    for(unsigned m=0;m<256;++m){
        Front a,b;auto off=w;off.curve.followClouds=0;
        for(unsigned i=1;i<8;++i){
            auto x=trace(a,w,i*250,m,.36f);auto y=trace(b,off,i*250,m,.36f);
            if(m!=16 && m!=32 && m!=48)check(x==y && !a.sky.samples,"unrelated mask changed");
        }
    }
    for(Mode mode:{Mode::Serenity,Mode::Vanilla,Mode::Manual}){
        w.mode=mode;trace(f,w,250,32,.25f);check(!f.sky.samples,"other modes");
    }
    w.mode=Mode::Adaptive;
    for(int i=1;i<=3;++i)trace(f,w,i*250,16,.1f);
    check(f.sky.active(),"re-arm");
    trace(f,w,2400,16,.9f);check(f.sky.samples==1,"gap");
    trace(f,w,2100,16,.9f);check(f.sky.samples==1,"regressed clock");
    check(f.resolve(w,true,{2100,16,true,true,0,.5f},3601).bypass && !f.sky.samples,"expired");
    for(int pace=0;pace<3;pace++){
        w.curve.pace=pace;
        for(unsigned lift=0;lift<=100;lift+=5){
            w.curve.cloud=lift;
            for(unsigned calm=0;calm<=100;calm+=5){
                w.calm=calm*.01f;Front slow,fast;
                const float cap=adaptive_target(Weather::Cloudy,w.calm,w.curve);
                for(unsigned n=1;n<=160;++n){
                    uint64_t t=n*250;unsigned mask=n%3?16:32;float cover=(n%101)/100.f;
                    const auto lo=trace(slow,w,t,mask,cover);
                    const auto hi=trace(fast,w,t,mask,cover);
                    for(unsigned j=1;j<=8;++j)
                        check(fast.resolve(w,true,{t,mask,true,true,0,cover},t+j*28).target==hi,"frame dependence");
                    check(lo==hi && valid_factor(lo) && lo>=w.calm && lo<=cap,"response bounds");
                }
            }
        }
    }
}
int main(){
    try{run();std::cout<<"PASS "<<checks<<" cloud checks including mask isolation, dropped readings, time and bounds\n";}
    catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}
}
