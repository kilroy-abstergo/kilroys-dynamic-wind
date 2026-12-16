// High-frequency replay of the actual drive and monitor. No game or hooks.
#include <windows.h>
#include "wind_drive.hpp"
#include <cstdio>
#include <random>
#include <stdexcept>
using namespace kilroy;
static void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
int main()try{
    for(unsigned seed:{0u,4014u,0xffffffffu}){
        std::mt19937 rng(seed);
        WindSettings cfg;cfg.curve.cooperate=2;
        WindDrive d;
        FilterMeter meter;
        Front f;
        uint64_t now=1ull<<34,measure=0,weather=0;
        unsigned samples=0,active=0,attacks=0;
        float scale=1;
        WeatherSample w{},prior{};
        bool wasActive=false;
        for(unsigned step=0;step<5400000;++step,now+=16){
            const unsigned phase=step%2400;
            if(!phase){
                cfg.curve.gustGuard=int(1+rng()%100);cfg.calm=.05f+.005f*(rng()%120);
                cfg.curve.pace=int(rng()%3);cfg.curve.followClouds=int(rng()%2);
                cfg.curve.cloudGust=int(rng()%101);cfg.curve.windOnly=int(rng()%101);
            }
            if(now>=weather){
                weather=now+250;
                w={now,32,true,true,0,.10f};
                if(phase>=1550 && phase<1820){
                    switch(rng()%10){
                        case 0:w.safe=false;break;
                        case 1:w.overrides=1;break;
                        case 2:w.hasController=false;break;
                        case 3:w.mask=65;break;
                        case 4:w.mask=0;break;
                        case 5:w.mask=4;break;
                        case 6:w.mask=128;break;
                        case 7:w.mask=1;break;
                        case 8:w.mask=8;break;
                        default:w.mask=2;
                    }
                }
            }
            if(now>=measure && !(phase>=2000 && phase<2100)){
                measure=now+500;
                const float raw=phase<1550?((phase>600 && phase<1250)?3.f:1.f):
                    (rng()%9)?float(rng()%1000)/100.f:0.f;
                float out=raw*scale;
                if(phase>1850 && phase<2000 && rng()%3==0)out=std::numeric_limits<float>::quiet_NaN();
                meter.read(raw,out,scale,now);++samples;
            }
            const auto base=f.resolve(cfg,true,w,now);
            const bool live=phase<2300;
            auto cmd=d.guard.follow(cfg,f,w,prior,meter,base,now,live);
            const float cut=d.guard.cut;
            check(cmd.bypass==base.bypass && valid_factor(cmd.target) && cmd.target<=base.target &&
                cut>=0 && cut<=.004f*cfg.curve.gustGuard+.00001f,"attenuation bounds");
            if(d.guard.active()){
                check(live && !cmd.bypass && w.safe && !w.overrides && w.hasController &&
                    w.mask==32 && !meter.mismatch && meter.sampled && now-meter.sampled<=850 &&
                    now-d.guard.highSince<6500 && d.guard.count==9,"protection bypassed");
                ++active;if(!wasActive)++attacks;
            }else check(cmd.target==base.target,"residual cut");
            if(phase>=100 && phase<=600)check(!d.guard.active(),"false activation");
            if(phase>1320 && phase<1550)check(!d.guard.active(),"stuck on higher baseline");
            wasActive=d.guard.active();
            scale=d.apply(f,scale,cmd,.016);
            check(valid_factor(scale) && (!cmd.bypass || scale==1.f),"scale or bypass");
            meter.command(scale,now);prior=w;
        }
        check(attacks>=2250 && !d.limited,"coverage");
        std::printf("PASS Gust Guard day seed %u, 5400000 ticks, %u meter readings, %u activations, %u guarded ticks\n",
                    seed,samples,attacks,active);
    }
}catch(const std::exception& e){std::printf("FAIL %s\n",e.what());return 1;}
