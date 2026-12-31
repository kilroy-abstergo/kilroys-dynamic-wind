#pragma once
#include "atmosphere.hpp"
#include <mutex>
namespace kilroy {
// The game frame bridge writes at most four snapshots per second. The existing
// result filter never takes this lock or calls a weather API.
// Keep an unavailable service distinct from a valid player sample with zero flags.
// The service bit travels under the same lock as the sample, never across the public ABI.
struct WeatherMessage : WeatherSample {
    bool unavailable=false, captured=false, conflict=false;
    Evidence evidence{};
    // V5 Agreement already requires the reader to match the player key and generation.
    bool confirmedPair() const noexcept {
        return overrides==1 && evidence.state==Proof::Agreement &&
            dry_evidence(mask) && mask==evidence.player && mask==evidence.controller &&
            hasController && captured && gate==Gate::Normal && safe && !conflict && !unavailable;
    }
    uint64_t directLimit() const noexcept {return confirmedPair()?sceneDryMs:directDryMs;}
};
// A reader can only offer the current controller field. The worker owns the
// policy and re-evaluates freshness on every tick, including a stopped FRAME.
inline WeatherMessage select_weather(WeatherMessage w,const WindSettings& settings,uint64_t now,bool operational,
                                     bool smartApproved=false){
    const auto& e=w.evidence;
    w.smartScaling=smartApproved && operational && settings.mode==Mode::Adaptive && settings.curve.cooperate==2;
    w.witnessedDry=w.smartScaling && w.confirmedPair();
    if(operational && settings.mode==Mode::Adaptive && (settings.curve.cooperate==0 || w.smartScaling) &&
       (e.state==Proof::Brief || e.state==Proof::Confirmed) && w.gate==Gate::Normal &&
       !w.mask && !e.player && dry_evidence(e.controller) && w.hasController && w.overrides==1 &&
       w.captured && !w.conflict && !w.unavailable && !world_paused(w,now) && fresh(w,now) && now-w.at<=300){
        w.gate=e.state==Proof::Brief?Gate::Bridge:Gate::Corroborated;
        w.mask=e.controller;
        w.cover=-1.f;
    }
    return w;
}
inline WeatherMessage weather_message(uint64_t now,unsigned mask,unsigned state,unsigned controller=0,unsigned overrides=0){
    const bool known=state==1 && controller==1;
    return {{now,state==1?mask:0,state!=0,known,known?overrides:0},state>1};
}
inline WeatherMessage sky_message(uint64_t now,unsigned mask,unsigned state,unsigned controller,unsigned overrides,
                                  float cover,uint64_t captured){
    // Pause and unload take effect on receipt. A slow successful getter must
    // not renew the field's lease. V1 and V2 keep their original contract.
    if(state!=1)return weather_message(now,mask,state);
    if(!captured || captured>now || now-captured>1500)return weather_message(now,0,2);
    auto result=weather_message(captured,mask,state,controller,overrides);
    result.captured=true;
    if(result.hasController && valid_factor(cover))result.cover=cover;
    return result;
}
class WeatherMailbox {
    std::mutex lock_; WeatherMessage latest_{};
public:
    void put(WeatherMessage sample){
        std::lock_guard<std::mutex> guard(lock_);
        // GetTickCount64 can stamp a delayed frame and a pause/unload alike.
        // On a tie, a pause outranks service loss and both outrank live data.
        if(sample.at<latest_.at)return;
        if(sample.at==latest_.at && sample.safe &&
           (!latest_.safe || (latest_.unavailable && !sample.unavailable)))return;
        // A later arrival at the same timestamp is not necessarily newer.
        // Keep the pause/unload ordering above. Reject contradictory live
        // data as a unit until a strictly newer reading arrives. Preserve
        // only a witnessed positive count for the opt-in override policy.
        if(sample.at && sample.at==latest_.at && sample.safe && !sample.unavailable){
            const auto& old=latest_;
            if(!old.conflict && old.mask==sample.mask && old.captured==sample.captured &&
               old.hasController==sample.hasController && old.overrides==sample.overrides &&
               old.precip==sample.precip && old.cover==sample.cover && old.evidence==sample.evidence && old.gate==sample.gate)return;
            const auto count=std::max(old.overrides,sample.overrides);
            if(old.conflict && old.overrides==count)return;
            sample=weather_message(sample.at,0,1,count?1:0,count);
            sample.conflict=true;
        }
        // Update only after ordering and tie checks. An old rejected pause
        // must not interrupt a new front. Counters survive a busy worker.
        auto& h=sample.history;
        h=latest_.history;
        ++h.sequence;
        // Missing frames advance the ordering barrier, never the pause clock.
        // A newer playable player snapshot resumes even with no weather bits.
        if(!sample.safe){h.pauseAt=sample.at;h.lastPause=h.sequence;}
        else if(!sample.unavailable)h.pauseAt=0;
        // Keep evidence even when the worker sees only the recovered
        // sample. A larger observed count at the same tie is not a new tie.
        if(sample.conflict && (!latest_.conflict || sample.at!=latest_.at)){
            ++h.conflicts;
            h.lastConflict=h.sequence;
        }
        const auto kind=classify(sample.mask);
        if(kind!=classify(latest_.mask))h.classChange=h.sequence;
        if(kind==Weather::Storm)h.lastStorm=h.sequence;
        if(kind!=Weather::Rain || !sample.hasController || sample.overrides || !valid_factor(sample.cover))
            h.lastNonRain=h.sequence;
        if(!sample.safe || sample.unavailable || kind==Weather::Unknown)
            h.fieldBreak=h.sequence;
        if(sample.hasController && sample.overrides)h.overrideBreak=h.sequence;
        if(!usable_sky(sample))h.skyBreak=h.sequence;
        latest_=sample;
    }
    WeatherMessage get(){std::lock_guard<std::mutex> guard(lock_);return latest_;}
};
}
