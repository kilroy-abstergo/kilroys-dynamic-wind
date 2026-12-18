#pragma once
#include "weather_mailbox.hpp"

namespace kilroy {
// Both BSX masks come from snapshot_world. Matching them checks consistency,
// not ownership of a controller entry. This decision changes only wind scale.
struct SmartAdaptive {
    uint64_t last=0,sequence=0,start=0,sinceOne=0,oneMs=0,maxOneMs=0;
    uint64_t singlePolls=0,scaledPolls=0,resumes=0,withdrawals=0;
    unsigned mask=0,direct=0,polls=0;
    bool active=false,probing=false;
    const char* reason="idle";
    const char* lastStop="none";
    void clear(const char* why) noexcept {
        if(active){++withdrawals;lastStop=why;}
        start=0;direct=polls=mask=0;active=probing=false;reason=why;
    }
    bool inspect(const WeatherMessage& w,const WindSettings& cfg,uint64_t now,bool ready) noexcept {
        const auto& e=w.evidence;
        const bool eligible=w.at && w.captured && w.safe && !w.unavailable && !w.conflict &&
            w.gate==Gate::Normal && !world_paused(w,now) && w.hasController && fresh(w,now) && now-w.at<=300;
        const bool next=w.at!=last || w.history.sequence!=sequence;
        const bool adjacent=last && w.at>last && w.at-last>=200 && w.at-last<=300 &&
            sequence && w.history.sequence==sequence+1;
        if(!eligible || w.overrides!=1){sinceOne=oneMs=0;}
        else if(next){
            if(!adjacent || !sinceOne)sinceOne=w.at;
            oneMs=w.at-sinceOne;
            if(oneMs>maxOneMs)maxOneMs=oneMs;
            ++singlePolls;
        }
        last=w.at;sequence=w.history.sequence;
        if(!ready || cfg.mode!=Mode::Adaptive || cfg.curve.cooperate!=2){clear("not_smart_or_inactive");return false;}
        if(!eligible){clear("paused_stale_or_unverified");return false;}
        if(w.overrides!=1){clear(w.overrides?"multiple_overrides":"no_override");return false;}
        const bool matched=w.mask && w.mask==e.player && e.player==e.controller &&
            (e.state==Proof::Start || e.state==Proof::Training || e.state==Proof::Agreement);
        const bool covered=!w.mask && !e.player && (e.state==Proof::Brief || e.state==Proof::Confirmed);
        if(!dry_evidence(e.controller) || (!matched && !covered)){
            clear(evidence_name(e.state));return false;
        }
        // A rendering or worker tick is not a new weather observation.
        if(!next)return active;
        const bool sameField=mask==e.controller || (matched && (mask^e.controller)==4u);
        if(!adjacent || e.state==Proof::Start || !sameField ||
           (e.state==Proof::Training && active))clear("sequence_changed");
        if(!start){
            if(!matched){clear("waiting_for_direct_field");return false;}
            start=w.at;
        }
        mask=e.controller;
        if(polls<12)++polls;
        if(matched && direct<6)++direct;
        // A missing player field may maintain continuity but never authorise
        // takeover. Only a current direct Agreement can finish the check.
        if(!active && w.at-start>=3000 && polls>=11 && direct>=6 && e.state==Proof::Agreement){
            active=true;++resumes;
        }
        probing=!active;
        if(active)++scaledPolls;
        reason=active?(covered?"scaling_covered_dry":"scaling_confirmed_dry"):"checking_dry_field";
        return active;
    }
};
}
