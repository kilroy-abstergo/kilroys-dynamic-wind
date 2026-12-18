#pragma once
#include <cstdint>
namespace kilroy {
// Internal reader/core protocol. Never pass object addresses, slot IDs or actor
// identities through the weather mailbox. V1-V3 keep the original state values.
enum class Gate : uint32_t {
    Normal, NotReady, Loading, Movie, Cutscene, Dead, Service, Change,
    Unsupported, SameActor, Controls, Settling, NoField, Recovered, Fault,
    NoSignals, Closed, Changing, NoActivity, Guarded, ReadyGap, ProviderField, Bridge, Corroborated
};
inline const char* gate_name(Gate reason) {
    switch(reason) {
    case Gate::Bridge:return "short_weather_bridge";
    case Gate::Corroborated:return "confirmed_controller";
    case Gate::ProviderField:return "bsx_weather_recovered";
    case Gate::Normal:return "bsx";
    case Gate::NotReady:return "bsx_not_ready";
    case Gate::Loading:return "loading";
    case Gate::Movie:return "movie";
    case Gate::Cutscene:return "cutscene";
    case Gate::Dead:return "dead";
    case Gate::Service:return "no_service";
    case Gate::ReadyGap:return "world_ready_without_provider";
    case Gate::Change:return "switch_check";
    case Gate::Unsupported:return "switch_unsupported";
    case Gate::SameActor:return "no_actor_split";
    case Gate::Controls:return "controls_blocked";
    case Gate::Settling:return "switch_settling";
    case Gate::NoField:return "no_field_weather";
    case Gate::Recovered:return "switched_actor";
    case Gate::Fault:return "switch_read_fault";
    case Gate::NoSignals:return "no_lifecycle_events";
    case Gate::Closed:return "save_or_title";
    case Gate::Changing:return "actor_changed";
    case Gate::NoActivity:return "waiting_for_wind";
    default:return "unconfirmed_actor";
    }
}
// Only an explicit non-save load after a played world may enter the alternate
// path. Title/save barriers survive later load requests until the next READY.
struct SwitchGuard {
    uint64_t generation=0;
    bool played=false,requested=false,closed=true;
    // A BSX ready event is independent of the optional weather provider.
    // This witness is for diagnostics only. It never grants actor access.
    bool readyForService=false;
    unsigned movies=0;
    void reset(){++generation;played=requested=false;closed=true;movies=0;pendingReady=false;readyForService=false;}
    bool pendingReady=false;
    void ready(){
        // Preserve only an already armed, non-save request across an early
        // READY until the first normal playable frame. Never arm from READY.
        const bool retain=!closed && played && requested && !movies;
        const auto movieDepth=movies;
        reset();closed=false;movies=movieDepth;
        played=requested=pendingReady=retain;readyForService=!movies;
    }
    void playable(){
        played=true;readyForService=!movies;
        if(pendingReady){requested=false;pendingReady=false;}
    }
    void request(bool normal){++generation;readyForService=false;requested=normal;pendingReady=false;if(!normal)closed=true;}
    void movie(bool start){++generation;readyForService=false;if(start)++movies;else if(movies)--movies;}
    Gate qualify(bool events) const {
        if(!events)return Gate::NoSignals;
        if(closed)return Gate::Closed;
        if(movies)return Gate::Movie;
        return played && requested?Gate::Change:Gate::NotReady;
    }
};
struct SwitchStability {
    uint64_t generation=0,at=0,hits=0;
    uint32_t actor=0,local=0,count=0;
    // Distinct 4 Hz observations of the same split with live environmental
    // calls. No elapsed-time-only escape from loading or cutscenes.
    Gate confirm(uint64_t now,uint64_t token,uint32_t active,uint32_t base,uint64_t calls){
        if(!active || !base || active==base){*this={};return Gate::SameActor;}
        if(!count || token!=generation || actor!=active || local!=base || now<=at || now-at>750){
            *this={token,now,calls,active,base,1};return Gate::Settling;
        }
        if(now-at<200)return Gate::Settling;
        at=now;
        if(calls<=hits){hits=calls;count=1;return Gate::NoActivity;}
        hits=calls;
        if(count<3)++count;
        return count>=3?Gate::Change:Gate::Settling;
    }
};
struct SwitchReading {
    uint32_t mask=0,known=0,overrides=0;
    float cover=-1.f;
};
}
