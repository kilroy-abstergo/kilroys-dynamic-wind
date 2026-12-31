#pragma once
#include "weather_mailbox.hpp"

namespace kilroy {
// Both BSX masks come from snapshot_world. Matching them checks consistency,
// not ownership of a controller entry. This decision changes only wind scale.
struct SmartAdaptive {
    uint64_t last=0,sequence=0,start=0,sinceOne=0,oneMs=0,maxOneMs=0;
    uint64_t singlePolls=0,scaledPolls=0,resumes=0,withdrawals=0;
    unsigned mask=0,direct=0,polls=0;
    bool active=false,probing=false,priorDirect=false,priorPair=false;
    uint64_t ageMs=0,gapMs=0,delayed=0;
    uint64_t extended=0,dryChanges=0;
    unsigned steady=0;
    bool releasing=false;
    uint64_t releaseCount=0,quickReturns=0;
    uint64_t loadSince=0,loadReturns=0;
    bool postLoad=false,postGap=false;
    uint64_t gapOrigin=0,gapSequence=0,gapReturns=0,blendAt=0;
    unsigned gapMask=0;
    bool fasterReturn(uint64_t now,bool cancel,float current,Response cmd) noexcept {
        if(cancel || !active || cmd.bypass || now<blendAt || now-blendAt>5000 ||
           current<=cmd.target+.001f)blendAt=0;
        return blendAt!=0;
    }
    float startFactor=-1.f;
    // A latched origin avoids compounding the release every worker tick.
    // Deliberately leave the reader and Smart approval off while fading.
    bool releaseFactor(float previous,Response& cmd,float& applied,bool permitted){
        if(!permitted || !releasing || ageMs<=sceneDryMs || ageMs>=releaseDryMs ||
            !valid_factor(previous))return false;
        if(startFactor<0.f)startFactor=previous;
        const float x=float(ageMs-sceneDryMs)/float(releaseDryMs-sceneDryMs);
        const float f=x*x*x*x;
        applied=startFactor+(1.f-startFactor)*f;
        cmd={applied,false};
        return true;
    }
    const char* reason="idle";
    const char* lastStop="none";
    void clear(const char* why) noexcept {
        if(active){++withdrawals;lastStop=why;}
        releasing=false;steady=0;startFactor=-1.f;
        start=0;direct=polls=mask=0;active=probing=false;reason=why;
    }
    bool inspect(const WeatherMessage& w,const WindSettings& cfg,uint64_t now,bool ready) noexcept {
        const auto& e=w.evidence;
        const bool changed=e.state==Proof::DryChange;
        const bool directNow=w.mask && e.player==w.mask && e.controller==w.mask &&
            dry_evidence(w.mask) && (changed || e.state==Proof::Agreement || e.state==Proof::Training || e.state==Proof::Start);
        ageMs=w.at && now>=w.at?now-w.at:0;
        const auto budget=directNow?w.directLimit():300u;
        const bool eligible=w.at && w.captured && w.safe && !w.unavailable && !w.conflict &&
            w.gate==Gate::Normal && !world_paused(w,now) && w.hasController && fresh(w,now) && now>=w.at && ageMs<=budget;
        // A witnessed loading pause can shorten a NEW check. No weather,
        // multiplier or approval is carried across the boundary.
        const bool smartReady=ready && cfg.mode==Mode::Adaptive && cfg.curve.cooperate==2;
        const bool loading=smartReady && w.gate==Gate::Loading && !w.safe &&
            !w.unavailable && !w.conflict && w.at && now>=w.at;
        const bool next=w.at!=last || w.history.sequence!=sequence;
        // Keep only a hint for a new check, never extend stale authority.
        // The worker can see either an expired duplicate or a new frame first.
        if(smartReady && (active || releasing) && priorPair && steady>=8 &&
           last && now>last && now-last>=releaseDryMs){
            gapOrigin=last;gapSequence=sequence;gapMask=mask;
        }
        if(!smartReady || !w.confirmedPair() || !active)blendAt=0;
        if(gapOrigin && (now<gapOrigin || now-gapOrigin>1750 || !smartReady ||
           !w.safe || w.conflict || w.unavailable || w.gate!=Gate::Normal ||
           w.overrides!=1 || !directNow || world_paused(w,now)))gapOrigin=0;
        if(!smartReady || !eligible || !directNow || w.overrides!=1 || (next && ageMs>250))
            postGap=false;
        if(next){
            if(gapOrigin){
                postGap=smartReady && eligible && ageMs<=250 && w.at>gapOrigin &&
                    w.at-gapOrigin>releaseDryMs && w.at-gapOrigin<=1500 &&
                    w.history.sequence==gapSequence+1 && e.state==Proof::Start &&
                    (gapMask==w.mask || (gapMask^w.mask)==4u);
                gapOrigin=0;
            }else if(postGap){
                postGap=w.at>last && w.at-last>=200 && w.at-last<=directDryMs &&
                    w.history.sequence==sequence+1 && (mask==w.mask || (mask^w.mask)==4u) &&
                    (e.state==Proof::Training || e.state==Proof::Agreement);
            }
        }
        if(loading){
            if(active && priorPair && steady>=8 && last && w.at>=last && w.at-last<=sceneDryMs)
                loadSince=w.at;
            postLoad=false;
        }else if(!smartReady || !eligible || !directNow || w.overrides!=1 || (next && ageMs>250)){
            loadSince=0;postLoad=false;
        }else if(next){
            if(loadSince){
                postLoad=w.at>loadSince && w.at-loadSince>=1000 && w.at-loadSince<=120000 &&
                    w.at>last && sequence && w.history.sequence==sequence+1 && e.state==Proof::Start;
                loadSince=0;
            }else if(postLoad){
                postLoad=w.at>last && w.at-last>=200 && w.at-last<=directDryMs &&
                    sequence && w.history.sequence==sequence+1 && (mask==e.controller || (mask^e.controller)==4u) &&
                    (e.state==Proof::Training || e.state==Proof::Agreement);
            }
        }
        // The longer interval must be witnessed at BOTH ends. A fresh
        // direct sample cannot extend an expired predecessor.
        const bool priorConfirmed=priorPair;
        const bool samePair=priorPair && w.confirmedPair();
        const bool unchanged=samePair && mask && (mask==e.controller || (mask^e.controller)==4u);
        const bool established=(active || releasing) && steady>=8 && unchanged &&
            ready && cfg.mode==Mode::Adaptive && cfg.curve.cooperate==2 && !world_paused(w,now);
        // Never replay a vector, arm a trial or train Smart with a duplicate.
        if(established && !next && now>=w.at && ageMs>sceneDryMs && ageMs<releaseDryMs){
            if(!releasing){++releaseCount;++withdrawals;startFactor=-1.f;}
            active=false;releasing=true;probing=false;
            reason=lastStop="late_pair_release";return false;
        }
        const bool rejoin=established && next && eligible && ageMs<=250 && last &&
            w.at>last && w.at-last>sceneDryMs && w.at-last<releaseDryMs &&
            sequence && w.history.sequence==sequence+1;
        const auto interval=priorDirect?(samePair?sceneDryMs:std::min<uint64_t>(budget,directDryMs)):300u;
        const bool adjacent=last && w.at>last && w.at-last>=200 && w.at-last<=interval &&
            sequence && w.history.sequence==sequence+1;
        if(next){
            gapMs=last && w.at>last?w.at-last:0;
            priorDirect=directNow;
            priorPair=w.confirmedPair();
            if(eligible && active && adjacent && w.confirmedPair() && gapMs>directDryMs)++extended;
            if(eligible && active && adjacent && gapMs>300 && w.overrides==1 && e.state==Proof::Agreement)++delayed;
        }
        if(rejoin){
            ++quickReturns;
            if(!active)++resumes;
            releasing=false;active=true;startFactor=-1.f;steady=0;
            last=w.at;sequence=w.history.sequence;mask=e.controller;
            ++singlePolls;++scaledPolls;
            if(sinceOne && w.at>=sinceOne){oneMs=w.at-sinceOne;if(oneMs>maxOneMs)maxOneMs=oneMs;}
            reason="fresh_pair_return";return true;
        }
        if(releasing)clear("late_pair_not_confirmed");
        if(!eligible || w.overrides!=1){sinceOne=oneMs=0;}
        else if(next){
            if(!adjacent || !sinceOne)sinceOne=w.at;
            oneMs=w.at-sinceOne;
            if(oneMs>maxOneMs)maxOneMs=oneMs;
            ++singlePolls;
        }
        last=w.at;sequence=w.history.sequence;
        if(!ready || cfg.mode!=Mode::Adaptive || cfg.curve.cooperate!=2){clear("not_smart_or_inactive");return false;}
        if(!eligible){
            clear(w.gate!=Gate::Normal || !w.safe?"world_paused_or_changing":
                  w.conflict?"conflicting_readings":w.unavailable || !w.hasController || !w.captured?"reader_unverified":
                  now<w.at?"clock_regressed":ageMs>budget?"reading_expired":"paused_stale_or_unverified");
            return false;
        }
        if(w.overrides!=1){clear(w.overrides?"multiple_overrides":"no_override");return false;}
        const bool matched=w.mask && w.mask==e.player && e.player==e.controller &&
            (changed || e.state==Proof::Start || e.state==Proof::Training || e.state==Proof::Agreement);
        const bool covered=!w.mask && !e.player && (e.state==Proof::Brief || e.state==Proof::Confirmed);
        if(!dry_evidence(e.controller) || (!matched && !covered)){
            clear(evidence_name(e.state));return false;
        }
        // A rendering or worker tick is not a new weather observation.
        if(!next)return active;
        const bool sameField=mask==e.controller || (matched && (mask^e.controller)==4u);
        // Continue an existing approval only. Never promote a new sequence
        // or combine this shortcut with late or controller-only evidence.
        if(changed && active && matched && priorConfirmed && adjacent && !sameField &&
           gapMs<=directDryMs && ageMs<=250){
            mask=e.controller;steady=0;++dryChanges;++scaledPolls;
            reason="smooth_dry_change";return true;
        }
        if(changed || !adjacent || e.state==Proof::Start || !sameField ||
           (e.state==Proof::Training && active))clear(gapMs>interval?"poll_gap":
               !sameField?"field_changed":!adjacent?"sequence_changed":"new_evidence");
        if(!start){
            if(!matched){clear("waiting_for_direct_field");return false;}
            start=w.at;
        }
        mask=e.controller;
        if(polls<12)++polls;
        if(matched && direct<6)++direct;
        // A missing player field may maintain continuity but never authorise
        // takeover. Only a current direct Agreement can finish the check.
        const bool fast=(postLoad || postGap) && w.at-start>=1000 && polls>=5 && direct>=5 && w.confirmedPair();
        if(!active && (fast || (w.at-start>=3000 && polls>=11 && direct>=6 && e.state==Proof::Agreement))){
            if(fast){
                if(postGap)++gapReturns;else ++loadReturns;
                blendAt=now;
            }
            postLoad=false;
            active=true;++resumes;
        }
        probing=!active;
        if(!w.confirmedPair() || !adjacent)steady=0;
        else if(steady<8)++steady;
        if(active)++scaledPolls;
        reason=fast?(postGap?"verified_gap_return":"verified_load_return"):active?(covered?"scaling_covered_dry":"scaling_confirmed_dry"):"checking_dry_field";
        if(fast)postGap=false;
        return active;
    }
};
}
