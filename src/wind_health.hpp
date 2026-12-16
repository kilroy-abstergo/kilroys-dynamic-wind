#pragma once
#include "wind_display.hpp"
#include <limits>
#include <array>
namespace kilroy {
// These use the existing worker clock and paired native call result. No
// extra calls into the game, second hook, or guesses about physical speed.
enum class Signal { Waiting, Quiet, Settling, Match, Mismatch, Invalid };
inline const char* signal_name(Signal s) noexcept {
    switch(s){
    case Signal::Quiet:return "quiet";
    case Signal::Settling:return "settling";
    case Signal::Match:return "matched";
    case Signal::Mismatch:return "mismatch";
    case Signal::Invalid:return "invalid";
    default:return "waiting";
    }
}
struct FilterMeter {
    float input=0,output=0,expected=1,ratio=-1,anchor=1;
    uint64_t sampled=0,stableSince=0,serial=0;
    unsigned bad=0,good=0;
    bool mismatch=false;
    Signal state=Signal::Waiting;
    void restart() noexcept {
        // A native bypass and a live 100% setting have the same numeric
        // ratio. Only observations from the new context may confirm it.
        sampled=stableSince=0;good=bad=0;ratio=-1;state=Signal::Waiting;
    }
    void command(float factor,uint64_t now) noexcept {
        if(!stableSince || now<stableSince || !valid_factor(factor) || std::abs(factor-anchor)>.0025f){
            anchor=factor;stableSince=now;bad=good=0;
            state=Signal::Settling;ratio=-1;
        }
        if(sampled && (now<sampled || now-sampled>1500)){
            sampled=0;state=Signal::Waiting;ratio=-1;bad=good=0;
        }
    }
    void read(float in,float out,float factor,uint64_t now,float ceiling=std::numeric_limits<float>::max()) noexcept {
        command(factor,now);
        if(sampled==now && sampled)return;
        sampled=now;++serial;input=in;output=out;expected=factor;ratio=-1;
        const bool valid=valid_factor(factor) && std::isfinite(in) && std::isfinite(out) &&
            in>=0 && out>=0 && out<=in+.0001f;
        if(!valid)state=Signal::Invalid;
        else if(in<=.00001f)state=Signal::Quiet;
        else{
            ratio=out/in;
            if(in>ceiling && ceiling>=0)expected=factor*(ceiling/in);
            if(now-stableSince<500)state=Signal::Settling;
            else state=std::abs(ratio-expected)<=.01f?Signal::Match:Signal::Mismatch;
        }
        good=state==Signal::Match?std::min(good+1,3u):0;
        bad=state==Signal::Mismatch?std::min(bad+1,3u):0;
        if(good==3)mismatch=false;
        if(bad==3)mismatch=true;
    }
};
// Count unavailable time, recovering the budget at the same rate. One
// isolated good poll cannot erase several seconds of intermittent failure.
struct ReaderWatch {
    uint64_t last=0,debt=0,first=0,stamp=0;
    unsigned clean=0,breaks=0;
    bool lost=false,unstable=false;
    void observe(uint64_t now,bool enabled,bool missing,uint64_t observed) noexcept {
        if(!enabled){*this={};return;}
        if(last && now<last)*this={};
        if(last){
            const auto dt=now-last;
            if(lost)debt=std::min<uint64_t>(5000,debt+std::min<uint64_t>(dt,5000));
            else debt=dt>=debt?0:debt-dt;
        }
        if(!debt && !unstable)breaks=0;
        if(missing && !lost)breaks=std::min(100u,breaks+1);
        last=now;lost=missing;
        if(debt>=3500)unstable=true;
        if(missing || !observed || observed>now || now-observed>1500){
            clean=0;first=stamp=0;return;
        }
        if(stamp && (observed<stamp || observed-stamp>750)){clean=0;first=stamp=0;}
        if(observed!=stamp){
            if(!clean)first=observed;
            stamp=observed;clean=std::min(3u,clean+1);
        }
        if(unstable && clean==3 && stamp-first>=500){debt=breaks=0;unstable=false;}
    }
};
enum class Health { Waiting, Verified, Paused, Checking, Problem, Fault };
struct HealthView {
    Health status=Health::Waiting;
    const wchar_t* reason=L"Waiting for wind";
    float input=0,output=0,ratio=-1,expected=1;
    bool operator==(const HealthView& b)const noexcept {
        return status==b.status && reason==b.reason && input==b.input && output==b.output &&
            ratio==b.ratio && expected==b.expected;
    }
};
enum EventBits : unsigned { StormStart=1, ActorSwap=2, OverrideStart=4, Failure=8, Restored=16 };
struct EventEdges {
    bool storm=false,overridden=false,alternate=false,failed=false;
    unsigned observe(const WindDisplay& view,bool control,Gate gate,bool error,bool recovered) noexcept {
        const bool live=view.field.status==FieldStatus::Live;
        const bool stormNow=live && view.field.kind==Weather::Storm;
        const bool switched=gate==Gate::Recovered || gate==Gate::NoField;
        const unsigned bits=(stormNow && !storm?unsigned(StormStart):0u) |
            (switched && !alternate?unsigned(ActorSwap):0u) |
            (control && !overridden?unsigned(OverrideStart):0u) |
            (error && !failed?unsigned(Failure):0u) | (recovered?unsigned(Restored):0u);
        if(live)storm=stormNow;
        overridden=control;alternate=switched;failed=error;
        return bits;
    }
};
// Only count evidence from after the last failure. A repeated render,
// expired pair, or sample from native bypass cannot verify the active scale.
struct RecoveryCheck {
    bool pending=false;
    uint64_t since=0,lastSerial=0,firstMatch=0,lastMatch=0;
    unsigned matches=0;
    void arm(uint64_t now,uint64_t serial) noexcept {
        pending=true;since=now;lastSerial=serial;firstMatch=lastMatch=matches=0;
    }
    bool verify(uint64_t now,const FilterMeter& meter,bool eligible) noexcept {
        if(!pending)return false;
        if(!eligible || meter.state!=Signal::Match || !meter.sampled ||
           meter.sampled>now || now-meter.sampled>1500){
            matches=0;firstMatch=lastMatch=0;lastSerial=meter.serial;return false;
        }
        if(meter.serial==lastSerial || meter.sampled<=since)return false;
        // A sleeping worker may miss the entire stale interval. A new
        // matching pair cannot bridge that gap or a command reset.
        if(matches && (meter.sampled<=lastMatch || meter.sampled-lastMatch>1500 ||
                       meter.serial!=lastSerial+1 || meter.good==1))matches=0;
        lastSerial=meter.serial;
        if(!matches)firstMatch=meter.sampled;
        lastMatch=meter.sampled;
        matches=std::min(3u,matches+1);
        if(matches<3 || meter.good<3 || meter.sampled-firstMatch<1000)return false;
        pending=false;return true;
    }
};
}
