#pragma once
#include "atmosphere.hpp"
#include <limits>
namespace kilroy {
// Observe the last paired return on the worker. The getter uses the previous
// envelope, so even the first call of a sharp upward step can be softened.
// No minimum wind, weather writes, or per-call smoothing clock.
struct DryRise {
    static constexpr float open=std::numeric_limits<float>::max();
    float limit=open;
    double level=0;
    unsigned samples=0;
    uint64_t last=0,limited=0;
    bool easing=false;

    void reset() noexcept {limit=open;level=0;samples=0;last=0;easing=false;}
    void observe(uint64_t now,bool eligible,bool advanced,float input) noexcept {
        if(!eligible || (last && (now<last || now-last>200)))reset();
        if(!eligible || !advanced || (last && now==last))return;
        if(!std::isfinite(input) || input<0 || input>=open/2){reset();return;}
        if(!samples){level=input;samples=1;last=now;return;}
        easing=input>limit;
        if(easing)++limited;
        const double dt=double(now-last)*.001;
        last=now;
        // Dips always pass through. Keep a little memory of their preceding
        // level so one unusually low reading cannot throttle the next frame.
        const double tau=input>level?.24:.55;
        level+=(double(input)-level)*-std::expm1(-dt/tau);
        if(samples<3)++samples;
        if(samples==3)limit=float(level*1.15+.10);
    }
};

// After a deliberate edit, retain a short local trace of sampled ranges.
// One observation per worker tick at most. Never count a cached call twice.
struct EditWindow {
    uint64_t start=0,edited=0;
    unsigned samples=0,clipped=0;
    float low=0,high=0,outLow=0,outHigh=0;
    void start_edit(uint64_t now) noexcept {
        if(!start || now<edited || now-edited>60000){*this={};start=now;}
        edited=now;
    }
    bool observe(uint64_t now,bool advanced,float in,float out,bool limited) noexcept {
        if(!start)return false;
        if(now<start || now<edited || now-edited>60000){*this={};return false;}
        if(advanced && std::isfinite(in) && std::isfinite(out) && in>=0 && out>=0 && out<=in){
            if(!samples){low=high=in;outLow=outHigh=out;}
            else {low=std::min(low,in);high=std::max(high,in);
                outLow=std::min(outLow,out);outHigh=std::max(outHigh,out);}
            ++samples;
            if(limited)++clipped;
        }
        return now-start>=(now-edited<5000?1000u:4000u);
    }
    void next(uint64_t now) noexcept {
        start=now;samples=clipped=0;low=high=outLow=outHigh=0;
    }
};
}
