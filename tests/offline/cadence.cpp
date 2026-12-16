#include <windows.h>
#include "atmosphere.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace kilroy;
static unsigned checks;
static void require(bool ok,const char* label){
    if(!ok)throw std::runtime_error(label);
    ++checks;
}
static void check_equivalent_targets(WindSettings s,uint64_t hold){
    s.curve.cloud=0;
    // Two minutes of alternating field flags, but just one requested strength.
    // Neither the rise nor the fall may be stuck waiting for identical names.
    for(unsigned first:{32u,4u}){
        Front f;
        const float old=f.resolve(s,true,{100,first},100).target;
        const float target=first==32?1.f:s.calm;
        for(unsigned n=0;n<480;++n){
            const auto at=350u+n*250u;
            const unsigned mask=first==32?(n%2?2u:4u):(n%2?32u:16u);
            const auto cmd=f.resolve(s,true,{at,mask},at);
            const bool settling=n*250u<hold;
            require(!cmd.bypass && cmd.target==(settling?old:target),"equivalent strength confirmed on time");
            require(f.pending==classify(mask) && (f.pending!=f.current)==settling,"no spurious settling");
        }
    }
    // An edit between two reader messages must not retroactively change the
    // strength observed at the start of the confirmation window.
    for(bool editCalm:{false,true}){
        WindSettings changed=s;
        Front f;
        f.resolve(s,true,{100,32},100);
        f.resolve(s,true,{350,1},350);
        if(editCalm)changed.calm=.25f;else changed.curve.rain=70;
        const auto start=350+hold;
        require(f.resolve(changed,true,{350,1},start-1).target==changed.calm,"edit during repeated poll");
        require(f.resolve(changed,true,{start,1},start).target==changed.calm,"edited target starts new hold");
        require(f.resolve(changed,true,{start+hold-1,1},start+hold-1).target==changed.calm,"edit not confirmed early");
        require(f.resolve(changed,true,{start+hold,1},start+hold).target==
                adaptive_target(Weather::Rain,changed.calm,changed.curve),"edited target confirmed");
    }
}
static void check_sustained_range(WindSettings s,uint64_t hold){
    s.calm=.05f;
    const uint64_t bound=s.curve.pace==2?3000:s.curve.pace==1?1500:1000;
    const float rain=adaptive_target(Weather::Rain,s.calm,s.curve);
    const float fog=adaptive_target(Weather::Fog,s.calm,s.curve);
    for(unsigned first:{32u,2u,1u}){
        Front f;
        const float initial=f.resolve(s,true,{100,first},100).target;
        // From sun move up to the lower edge of alternating fog/rain. From
        // snow move down to the upper edge of cycling sun/rain/fog. A target
        // straddled by the observations must remain unchanged.
        const float expected=first==32?fog:rain;
        const unsigned cycle[]={32,1,8};
        float applied=initial;
        for(unsigned n=0;n<480;++n){
            const auto at=350u+n*250u;
            const unsigned mask=first==32?(n%2?8u:1u):first==2?cycle[n%3]:(n%2?32u:2u);
            const auto cmd=f.resolve(s,true,{at,mask},at);
            require(!cmd.bypass && cmd.target==(at<350+bound?initial:expected),"bounded mixed weather");
            const float next=f.apply(applied,cmd,.25);
            require(next>=std::min(applied,expected) && next<=std::max(applied,expected),"no range overshoot");
            applied=next;
        }
        require(applied==expected,"sustained mixed weather settles");
    }
    // Replaying a reader message every millisecond must never finish a hold.
    // A return to the old target on the last reading cancels the entire run.
    auto prime=[&](Front& f){
        f.resolve(s,true,{100,32},100);
        for(uint64_t t=0;t<bound;t+=250){
            const unsigned mask=t%500?8u:1u;
            for(uint64_t poll=0;poll<250;++poll)
                require(f.resolve(s,true,{350+t,mask},350+t+poll).target==s.calm,"duplicate polls cannot confirm");
        }
    };
    const auto end=350+bound;
    Front mixed;
    prime(mixed);
    const unsigned nextMask=bound%500?8u:1u;
    const unsigned previousMask=nextMask==1?8u:1u;
    Front repeated=mixed;
    require(repeated.resolve(s,true,{end-250,previousMask},end+1000).target==s.calm,"no new sample at deadline");
    require(repeated.resolve(s,true,{end-250,previousMask},end+1251).bypass,"reader expires during mixed hold");
    require(repeated.resolve(s,true,{end+1300,nextMask},end+1300).target==rain,"fresh start after expiry");
    Front gap=mixed;
    require(gap.resolve(s,true,{end+1251,nextMask},end+1251).target==rain,"reader gap clears range");
    Front cancelled=mixed;
    require(cancelled.resolve(s,true,{end,32},end).target==s.calm,"old target cancels run");
    require(cancelled.resolve(s,true,{end+250,1},end+250).target==s.calm,"fresh hold after cancellation");
    for(auto stop:{WeatherSample{end,32,false},WeatherSample{end,1,true,true,1},WeatherSample{end,0}}){
        Front paused=mixed;
        require(paused.resolve(s,true,stop,end).bypass,"pause, yield or empty field cancels range");
        require(paused.resolve(s,true,{end+250,32},end+250).target==s.calm,"restart after range interruption");
        require(paused.resolve(s,true,{end+500,8},end+500).target==s.calm,"interrupted history cannot carry over");
    }
    Front storm=mixed;
    require(storm.resolve(s,true,{end,65},end).target==1 && storm.current==Weather::Storm,"storm wins at range deadline");
    require(storm.resolve(s,true,{end+250,1},end+250).target==1,"no mixed hold during storm exit");
    require(storm.resolve(s,true,{end+250+hold,8},end+250+hold).target==fog,"storm exit follows normal timing");
    Front edited=mixed;
    WindSettings other=s;
    other.curve.fog=75;
    require(edited.resolve(other,true,{end-250,previousMask},end).target==s.calm,"edit during last repeat");
    require(edited.resolve(s,true,{end,nextMask},end).target==s.calm,"restoring settings cannot reuse mixed history");
    require(edited.resolve(s,true,{end+hold-1,nextMask},end+hold-1).target==s.calm,"ordinary hold not shortened");
    require(edited.resolve(s,true,{end+hold,nextMask},end+hold).target==rain,"ordinary hold not delayed");
    // At a slow cadence the deadline can pass on just the second sample.
    if(bound<=1500){
        Front slow;
        slow.resolve(s,true,{100,32},100);
        slow.resolve(s,true,{350,1},350);
        require(slow.resolve(s,true,{end,8},end).target==s.calm,"two different readings are insufficient");
        require(slow.resolve(s,true,{end+250,1},end+250).target==fog,"third reading confirms the lower edge");
    }
}
static void check_short_ticks(int pace){
    const Response cmd{.8749f,false};
    for(double dt:{.016,.001,.0005})for(float start:{.5f,1.f}){
        float value=start;
        for(int i=0;i<200000 && value!=cmd.target;++i){
            const auto next=advance(value,cmd,dt,pace);
            if(value<cmd.target ? !(value<next && next<=cmd.target) : !(value>next && next>=cmd.target))
                throw std::runtime_error("short tick stalled or overshot");
            value=next;
        }
        require(value==cmd.target && advance(value,cmd,dt,pace)==value,"short ticks settle exactly");
    }
    require(advance(.875f,cmd,0,pace)==.875f,"zero time never nudges the factor");
}
static void check_invalid_preferences(){
    for(float bad:{-.01f,1.01f,std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity()})
    for(Mode mode:{Mode::Adaptive,Mode::Manual}){
        WindSettings s;s.mode=mode;
        Front f;
        f.resolve(s,true,{100,32},100);
        f.resolve(s,true,{350,1},350);
        auto& pref=mode==Mode::Adaptive?s.calm:s.manual;
        pref=bad;
        const auto invalid=f.resolve(s,true,{600,32},600);
        require(invalid.bypass && invalid.target==1 && f.apply(.25f,invalid,.25)==1,"invalid input is native");
        pref=.3f;
        const auto recovered=f.resolve(s,true,{850,32},850);
        require(!recovered.bypass && recovered.target==pref && f.apply(1,recovered,.25)==1,
                "clean restart after invalid input");
    }
}
static void check_handoff(WindSettings s,uint64_t hold){
    const int pace=s.curve.pace;
    Front f;
    f.resolve(s,true,{100,32},100);
    for(uint64_t at=350;at<4350;at+=250){
        const auto cmd=f.resolve(s,true,{at,at%500==350?1u:32u},at);
        require(!cmd.bypass && cmd.target==s.calm,"alternating rain and sun");
    }
    auto storm=f.resolve(s,true,{4350,65},4350);
    require(!storm.bypass && storm.target==1 && f.apply(.25f,storm,.05)==advance(.25f,storm,.05,pace),
            "storm rise is unimpeded");
    f.resolve(s,true,{4600,32},4600);
    f.resolve(s,true,{4600+hold,64},4600+hold);
    const uint64_t start=4850+hold;
    require(f.resolve(s,true,{start,32},start).target==1,"renewed storm cancels previous exit");
    require(f.resolve(s,true,{start+hold-1,32},start+hold-1).target==1,"no early release");
    const auto exit=start+hold;
    const auto calm=f.resolve(s,true,{exit,32},exit);
    require(calm.target==s.calm && f.apply(1,calm,.1)==1,"storm exit begins at applied value");
    f.resolve(s,true,{exit,32},exit+100);
    require(f.apply(1,calm,.1)>advance(1,calm,.1,pace) && f.apply(1,calm,.1)<1,
            "soft start on confirmed storm exit");
    const auto again=f.resolve(s,true,{exit+250,66},exit+250);
    require(again.target==1 && f.apply(.3f,again,.15)==advance(.3f,again,.15,pace),
            "storm interrupts release");
    const auto clearing=exit+500;
    for(uint64_t t=0;t<hold;t+=250){
        const auto at=clearing+t;
        const auto cmd=f.resolve(s,true,{at,t%500?16u:1u},at);
        require(cmd.target==1 && !cmd.bypass && f.current==Weather::Storm,"mixed exit confirms storm absence");
    }
    const auto end=clearing+hold;
    const auto fog=f.resolve(s,true,{end,8},end);
    require(f.current==Weather::Fog && f.pending==Weather::Fog &&
            fog.target==adaptive_target(Weather::Fog,s.calm,s.curve),"mixed exit uses latest class");
    require(f.resolve(s,true,{end+250,65},end+250).target==1 && f.current==Weather::Storm,
            "returning storm wins after mixed exit");

    // Entering safe gameplay starts at native, even with an old worker interval.
    // One second of this ramp integrates to 750 ms of normal smoothing.
    for(int frames:{1,7,30,60,144,240}){
        Front resumed;
        resumed.resolve(s,true,{100,64},100);
        const auto unsafe=resumed.resolve(s,true,{350,32,false},350);
        require(unsafe.bypass && resumed.apply(.1f,unsafe,.25)==1,"unsafe is immediately native");
        auto cmd=resumed.resolve(s,true,{1800,32},1800);
        float value=resumed.apply(1,cmd,1.45);
        require(cmd.target==s.calm && value==1,"no catch-up from pause");
        int previous=0;
        for(int i=1;i<=frames;i++){
            const int ms=i*1000/frames;
            cmd=resumed.resolve(s,true,{1800,32},1800+ms);
            const float next=resumed.apply(value,cmd,(ms-previous)/1000.);
            require(next<=value && next>=cmd.target,"monotone re-entry");
            value=next;previous=ms;
        }
        require(std::abs(value-advance(1,cmd,.75,pace))<.00001f,"cadence-independent ramp");
        require(resumed.apply(value,cmd,2.001)==1,"long worker gap still fails open");
    }
}
int main(){
    WindSettings s;
    s.curve.cooperate=1;
    for(int pace:{0,1,2}){
        s.curve.pace=pace;
        const uint64_t hold=pace==2?1250:pace==1?500:250;
        check_equivalent_targets(s,hold);
        check_sustained_range(s,hold);
        check_short_ticks(pace);
        check_handoff(s,hold);
        for(unsigned delay=0;delay<100;++delay)for(unsigned endDelay=0;endDelay<100;++endDelay){
            Front f;
            f.resolve(s,true,{100,32},100);
            for(uint64_t elapsed=0;elapsed<hold;elapsed+=250){
                const auto at=350+elapsed;
                auto r=f.resolve(s,true,{at,1},at+delay);
                require(!r.bypass && r.target==s.calm,"held until confirmed");
                require(f.resolve(s,true,{at,1},at+210).target==s.calm,"repeated poll");
            }
            const auto end=350+hold;
            auto r=f.resolve(s,true,{end,1},end+endDelay);
            require(!r.bypass && r.target==adaptive_target(Weather::Rain,s.calm),"no extra tick");
            require(f.resolve(s,true,{end+250,65},end+269).target==1,"storm immediate");
            require(f.resolve(s,true,{end+500,32,true,true,1},end+510).bypass,"yield now");
            require(f.resolve(s,true,{end+750,32},end+751).target==s.calm,"no old storm");
        }
        Front f;
        f.resolve(s,true,{100,32},100);
        f.resolve(s,true,{350,1},356);
        require(f.resolve(s,true,{349+hold,1},350+hold).target==s.calm,"one ms early");
        require(f.resolve(s,true,{349+hold,1},351+hold).target==s.calm,"silent reader");
        require(f.resolve(s,true,{350+hold,1},352+hold).target>s.calm,"exact boundary");
        f.resolve(s,true,{2000,32},2010);
        f.resolve(s,true,{2250,8},2260);
        require(f.resolve(s,true,{2250+hold-1,8},2260+hold).target==adaptive_target(Weather::Rain,s.calm),"new candidate restarts hold");
        require(f.resolve(s,true,{2250+hold,8},2261+hold).target==adaptive_target(Weather::Fog,s.calm),"fog after rain");
        for(auto cmd:{Response{1,false},Response{.15f,false}}){
            float value=.62f;
            for(int i=0;i<1000;++i){
                const float next=advance(value,cmd,(i%4+1)*.011,pace);
                require(valid_factor(next) && std::abs(next-cmd.target)<=std::abs(value-cmd.target)
                        && (next-cmd.target)*(value-cmd.target)>=0,"no overshoot");
                value=next;
            }
        }
    }
    check_invalid_preferences();
    std::cout<<"PASS "<<checks<<" cadence and smoothing checks, 30000 delay pairs\n";
}
