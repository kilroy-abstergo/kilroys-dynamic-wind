#pragma once
#include "wind_health.hpp"

namespace kilroy {
// Worker only. Use native input from an existing paired reading, never the
// scaled result, so attenuation cannot train itself into a feedback loop.
struct GustGuard {
    std::array<float,9> history{};
    unsigned count=0,cursor=0;
    uint64_t serial=0,last=0,highSince=0;
    float baseline=0,cut=0,calm=0;
    int strength=0;
    bool active() const noexcept {return cut>0;}
    void discard(uint64_t through) noexcept {
        count=cursor=0;last=highSince=0;baseline=cut=0;serial=through;
    }
    void learn(float input) noexcept {
        history[cursor]=input;
        cursor=(cursor+1)%unsigned(history.size());
        if(count<history.size())++count;
        if(count==history.size()){
            auto values=history;
            std::sort(values.begin(),values.end());
            baseline=values[values.size()/2];
        }
    }
    Response follow(const WindSettings& s,const Front& f,const WeatherSample& w,const WeatherSample& prior,
                    const FilterMeter& m,Response r,uint64_t now,bool live) noexcept {
        const int setting=s.curve.gustGuard;
        if(!setting && !strength)return r;
        const auto& h=w.history;
        const auto& old=prior.history;
        const bool reset=strength!=setting || calm!=s.calm || w.at<prior.at || w.at-prior.at>750 ||
            !same_weather_stream(prior,w) || h.lastPause!=old.lastPause || h.fieldBreak!=old.fieldBreak ||
            h.overrideBreak!=old.overrideBreak || h.classChange!=old.classChange ||
            (h.sequence>old.sequence && h.sequence-old.sequence>1);
        strength=setting;calm=s.calm;
        if(reset || setting<=0 || setting>100 || !live || r.bypass || s.mode!=Mode::Adaptive ||
           !w.safe || !w.hasController || w.overrides || !fresh(w,now) || now-w.at>750 ||
           (w.mask!=16 && w.mask!=32 && w.mask!=48) || f.pending!=f.current ||
           f.current!=classify(w.mask) || f.rain.holding || f.clearing.active() ||
           f.sky.gustLift>0 || f.arrival.lift>0 || f.crossing!=Front::Crossing::None ||
           !m.sampled || now<m.sampled || now-m.sampled>850 || m.mismatch ||
           (highSince && (now<highSince || now-highSince>=6500))){
            discard(m.serial);return r;
        }
        if(m.serial!=serial){
            if((last && (m.sampled<=last || m.sampled-last>850 || m.serial-serial!=1)) ||
               (m.state!=Signal::Match && m.state!=Signal::Settling) ||
               !std::isfinite(m.input) || m.input<=.00001f || !std::isfinite(m.ratio) ||
               std::abs(m.ratio-m.expected)>.01f){
                discard(m.serial);return r;
            }
            last=m.sampled;serial=m.serial;
            // Two distinct high readings are needed. Freeze the median for a
            // short gust. A new sustained regime gets its own nine readings.
            const double relative=baseline>0 ? double(m.input)/baseline : 0.;
            if(relative>1.5){
                if(!highSince)highSince=last;
                else if(last-highSince>=400){
                    const float t=float(std::min(1.,relative-1.5));
                    cut=.40f*(strength/100.f)*t*t*(3.f-2.f*t);
                }
            }else{
                highSince=0;cut=0;learn(m.input);
            }
        }
        if(active())r.target*=1.f-cut;
        return r;
    }
};

// Only a deliberate change of Adaptive Calm gets the short response. Weather
// transitions keep their own pace, including a new target during the edit.
struct AdaptiveEdit {
    bool requested=false,active=false;
    float destination=0;
    uint64_t started=0;
    void observe(const WindSettings& before,const WindSettings& after) noexcept {
        if(before.mode==Mode::Adaptive && after.mode==Mode::Adaptive &&
           valid_factor(before.calm) && valid_factor(after.calm) && before.calm!=after.calm)
            requested=true;
    }
    float follow(float current,float normal,const Front& f,Response cmd,double dt,bool interrupt) noexcept {
        const bool edited=requested;
        requested=false;
        if(interrupt || cmd.bypass || f.mode!=Mode::Adaptive || f.current==Weather::Storm ||
           f.current==Weather::Unknown || !valid_factor(current) || !valid_factor(cmd.target) ||
           !std::isfinite(dt) || dt<0 || dt>.25){
            active=false;
            return normal;
        }
        if(edited){
            active=true;started=f.last;destination=cmd.target;
        }
        if(!active)return normal;
        if(f.last<started || f.last-started>1500 || std::abs(destination-cmd.target)>.005f){
            active=false;
            return normal;
        }
        if(dt==0)return current;
        // Follow held 5-point steps without accumulating seconds of lag. Limit
        // the travel on a late frame and ease the final few points into place.
        const double elapsed=std::min(dt,.05);
        const double distance=double(cmd.target)-current;
        const double step=std::min(2.5*elapsed,std::abs(distance)*-std::expm1(-elapsed/.055));
        const float next=float(current+std::copysign(step,distance));
        if(std::abs(next-cmd.target)<.001f){active=false;return cmd.target;}
        return next;
    }
};

// Elapsed time belongs to the command that actually ran. A new observation
// cannot safely be extrapolated across a worker hitch. Never defer a bypass
// or hide the existing >2 s fail-open behaviour from Front::apply.
struct WindDrive {
    GustGuard guard{};
    AdaptiveEdit edit{};
    uint64_t limited=0,episodes=0;
    double skipped=0;
    float previousTarget=1;
    bool hadControl=false,paused=false,storm=false;
    uint64_t returned=0,softReturns=0;
    double ramp=.5;
    Mode returnMode=Mode::Vanilla;
    float apply(const Front& front,float current,Response cmd,double seconds,
             bool worldStop=false,bool missedStop=false,bool recovering=false,bool verifiedReturn=false) noexcept {
        // Keep the target and wind model intact. Shape only the initial rate
        // after a genuine pause or a confirmed storm exit. The ramp width is
        // fixed at entry so later changes in cover cannot restart the clock.
        const double tick=seconds;
        const bool nextStorm=front.current==Weather::Storm;
        const bool leavingStorm=storm && !nextStorm && front.mode==Mode::Adaptive;
        storm=nextStorm && !cmd.bypass;
        const bool resumed=paused || missedStop;
        // A reader may need several more polls after a load before a valid
        // target arrives. Preserve the pending return through that bypass.
        paused=worldStop || (cmd.bypass && resumed);
        if(cmd.bypass || nextStorm || seconds>2. || !std::isfinite(seconds) ||
           !valid_factor(current) || !valid_factor(cmd.target)){
            returned=0;ramp=.5;
        }else if(resumed || leavingStorm ||
                 (!hadControl && front.mode==Mode::Adaptive && current>=.99f && cmd.target<.75f)){
            const double drop=double(current)-cmd.target;
            returned=front.last;returnMode=front.mode;
            ramp=.5+std::clamp(drop-.25,0.,.5);
            if(ramp>.5)++softReturns;
        }else if(returned && (front.last<returned || front.last-returned>=3000 ||
                 returnMode!=front.mode || (front.mode!=Mode::Adaptive && previousTarget!=cmd.target))){
            returned=0;ramp=.5;
        }
        if(!cmd.bypass && seconds<=2.0 && current!=cmd.target){
            const double cap=hadControl && cmd.target==previousTarget ? .25 : .10;
            if(seconds>cap){++limited;skipped+=seconds-cap;seconds=cap;}
        }
        const bool interrupted=!hadControl || worldStop || missedStop || resumed || leavingStorm;
        previousTarget=cmd.target;
        hadControl=!cmd.bypass && seconds<=2.0;
        const float normal=front.apply(current,cmd,seconds,ramp,returned,recovering,verifiedReturn);
        return edit.follow(current,normal,front,cmd,tick,interrupted);
    }
};
}
