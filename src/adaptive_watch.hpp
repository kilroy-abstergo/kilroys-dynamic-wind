#pragma once
#include "weather_diagnostics.hpp"
#include "wind_health.hpp"
namespace kilroy {
// Worker-side counters never touch player settings. They count distinct
// observations, not display frames, and survive the next healthy reading.
struct AdaptiveWatch {
    Evidence evidence{};
    uint64_t stamp=0,shortPolls=0,confirmedPolls=0,clearPolls=0,declined=0,returns=0;
    uint64_t lostAt=0,returnedAt=0,lastGapMs=0,settledMs=0,measuredMs=0,settledAt=0,serial=0;
    unsigned matches=0;
    bool following=false,hadField=false;
    const char* lastBlock="none";
    unsigned lastController=0,lastPlayer=0;
    unsigned journeys=0;
    uint64_t loading=0,travelMs=0;
    void sample(const WeatherMessage& w,const WindSettings& settings,uint64_t now){
        if(w.gate==Gate::Loading && !loading){loading=now;++journeys;}
        if(loading && now>=loading && w.safe && !w.unavailable && !w.conflict &&
           fresh(w,now) && classify(w.mask)!=Weather::Unknown){
            travelMs=now-loading;loading=0;
        }
        if(!w.at || stamp==w.at)return;
        stamp=w.at;evidence=w.evidence;
        if(settings.mode!=Mode::Adaptive)return;
        if(w.gate==Gate::Bridge)++shortPolls;
        else if(w.gate==Gate::Corroborated)++confirmedPolls;
        else if(w.gate==Gate::ProviderField)++clearPolls;
        else if(w.captured && !w.mask && w.safe && w.gate==Gate::Normal){
            ++declined;
            lastBlock=(w.overrides && settings.curve.cooperate)?"override_policy":
                (evidence.state==Proof::Brief || evidence.state==Proof::Confirmed)?"guard_or_expired":
                evidence_name(evidence.state);
            lastPlayer=evidence.player;lastController=evidence.controller;
        }
    }
    void cancel(){lostAt=returnedAt=0;following=hadField=false;matches=0;}
    bool recover(uint64_t now,const WeatherMessage& w,const WindSettings& cfg,bool operational,
                 bool reset,Response command,float previous){
        if(!operational || reset || cfg.mode!=Mode::Adaptive || world_paused(w,now) ||
           w.history.pauseAt || w.gate==Gate::Loading || w.gate==Gate::Closed ||
           yielding(cfg,w,now) || (stamp && now<stamp)){cancel();return false;}
        if(command.bypass){
            if(hadField && !lostAt)lostAt=now;
            following=false;returnedAt=settledAt=0;matches=0;return false;
        }
        if(lostAt && now>=lostAt){
            lastGapMs=now-lostAt;lostAt=0;++returns;
            returnedAt=now;settledAt=settledMs=measuredMs=0;matches=0;
            following=dry_evidence(w.mask) && previous>command.target && !cfg.curve.pace;
        }
        hadField=true;
        if(!dry_evidence(w.mask) || cfg.curve.pace || previous<=command.target ||
           !returnedAt || now<returnedAt || now-returnedAt>7500)following=false;
        return following;
    }
    void measure(uint64_t now,const WindDisplay& view,Response command,float applied,const FilterMeter& m){
        if(!returnedAt || measuredMs || now<returnedAt || now-returnedAt>45000)return;
        if(command.bypass || view.transition || view.actual!=view.target ||
           view.field.status!=FieldStatus::Live || std::abs(applied-command.target)>.005f){
            matches=0;settledAt=settledMs=0;return;
        }
        if(!settledAt){settledAt=now;settledMs=now-returnedAt;serial=m.serial;following=false;}
        if(m.serial==serial)return;
        if(m.serial!=serial+1)matches=0;
        serial=m.serial;
        if(m.sampled<settledAt || m.sampled>now || now-m.sampled>750 || m.state!=Signal::Match ||
           m.mismatch || std::abs(m.ratio-command.target)>.01f)matches=0;
        else if(++matches>=3 && m.good>=3)measuredMs=now-returnedAt;
    }
};
}
