#pragma once
#include <cstdint>
#include "switch_state.hpp"

namespace kilroy {
// Diagnostic codes travel separately. A note is never evidence for wind control.
enum class TravelNote : unsigned {
    Waiting, Playing, Title, Save, Request, AwaitReady, PlayerOff, PlayerWait,
    Provider, ControllerOff, Movie, Cutscene, Dead, Changed, Checking, Rejoined
};
inline const char* travel_name(TravelNote n) noexcept {
    switch(n){
    case TravelNote::Playing:return "playing";
    case TravelNote::Title:return "title_screen";
    case TravelNote::Save:return "save_load";
    case TravelNote::Request:return "request_fence";
    case TravelNote::AwaitReady:return "waiting_world_ready";
    case TravelNote::PlayerOff:return "player_world_flag_off";
    case TravelNote::PlayerWait:return "player_not_ready";
    case TravelNote::Provider:return "player_service_unavailable";
    case TravelNote::ControllerOff:return "controller_not_ready";
    case TravelNote::Movie:return "movie";
    case TravelNote::Cutscene:return "cutscene";
    case TravelNote::Dead:return "player_dead";
    case TravelNote::Changed:return "scene_changed";
    case TravelNote::Checking:return "confirming_play";
    case TravelNote::Rejoined:return "play_reconfirmed";
    default:return "waiting";
    }
}
inline const wchar_t* travel_tip(TravelNote n) noexcept {
    switch(n){
    case TravelNote::Title:return L"Waiting for the world after the title screen.";
    case TravelNote::Save:return L"Waiting for the save to finish loading.";
    case TravelNote::Request:return L"Travel in progress. Rechecking the world.";
    case TravelNote::AwaitReady:return L"Waiting for the next world-ready signal.";
    case TravelNote::PlayerOff:return L"BSX reports the world is still loading.";
    case TravelNote::PlayerWait:return L"Waiting for BSX to confirm player control.";
    case TravelNote::Provider:return L"Waiting for the BSX player service.";
    case TravelNote::ControllerOff:return L"Waiting for the weather controller.";
    case TravelNote::Movie:case TravelNote::Cutscene:return L"Waiting for the scene to finish.";
    case TravelNote::Dead:return L"Waiting for your character to return.";
    case TravelNote::Checking:return L"Checking fresh player and weather readings.";
    default:return L"Waiting for gameplay. Wind will resume safely.";
    }
}
// Retain the last long wait even if a later short load overwrites the report.
// The worker owns this summary. It can request a log, never change the gate.
struct TravelWait {
    uint64_t since=0,lastDuration=0;
    TravelNote recent=TravelNote::Waiting,lastReason=TravelNote::Waiting;
    bool active=false,noted=false;
    enum class Change {None, Long, Ended};
    Change update(bool paused,uint64_t now,TravelNote reason) noexcept {
        if(paused){
            if(!active || now<since){active=true;noted=false;since=now;recent=TravelNote::Waiting;}
            if(reason!=TravelNote::Playing && reason!=TravelNote::Rejoined)recent=reason;
            if(!noted && now-since>=15000){noted=true;return Change::Long;}
        }else if(active){
            active=false;
            if(noted && now>=since){
                lastDuration=now-since;lastReason=recent;
                return Change::Ended;
            }
        }
        return Change::None;
    }
    uint64_t elapsed(uint64_t now) const noexcept {return active && now>=since?now-since:0;}
};
struct TravelProof {
    uint64_t gen=0,last=0,first=0;
    unsigned count=0,key=0,mask=0,overrides=0;
    void clear() noexcept {*this={};}
    // Never convert a clock timeout into play. Use distinct, complete,
    // consecutive player + controller observations on the FRAME thread.
    bool confirm(uint64_t generation,uint64_t stamp,uint64_t now,unsigned player,
                 unsigned field,unsigned controller,unsigned n,bool valid) noexcept {
        if(!valid || !player || player==UINT32_MAX || !field || (field&~127u) ||
           field!=controller || n>1 || !stamp || now<stamp || now-stamp>250){
            clear();return false;
        }
        if(!count || gen!=generation || player!=key || field!=mask || n!=overrides ||
           stamp<=last || stamp-last<200 || stamp-last>475){
            clear();first=stamp;gen=generation;key=player;mask=field;overrides=n;
        }
        last=stamp;
        if(count<4)++count;
        return count>=4 && stamp-first>=750;
    }
};
// All transient proof and scalar player keys are protected by signalsLock.
// An unavailable event is distinct from a registered event that never fired.
// FRAME only. Space failed provider reads during a travel fence.
// The first healthy sample restores normal cadence for the four checks.
struct TravelRetry {
    uint64_t generation=0,due=0;
    unsigned failures=0;
    bool waiting(uint64_t gen,uint64_t now,bool eligible) noexcept {
        if(!eligible || gen!=generation){*this={};generation=gen;}
        return eligible && now<due;
    }
    void observed(uint64_t now,bool failed) noexcept {
        if(!failed){failures=0;due=0;return;}
        if(failures<8)++failures;
        if(failures>=4)due=now+(failures>=8?1000:500);
    }
};
struct TravelGuard {
    TravelProof proof;
    TravelNote barrier=TravelNote::Waiting;
    bool pending=false,recheck=false,afterUnavailable=false,fallback=false;
    uint64_t anchorAt=0,anchorGeneration=0;
    unsigned anchorKey=0,expectedKey=0;
    void remember(const SwitchGuard& signals,uint64_t stamp,unsigned key,bool valid) noexcept {
        if(signals.closed)return;
        anchorAt=valid?stamp:0;anchorKey=valid?key:0;anchorGeneration=signals.generation;
    }
    bool matches(unsigned key)const noexcept {return !fallback || (expectedKey && key==expectedKey);}
    unsigned stage=0,previous=0;
    uint64_t generation=0,movieSince=0;
    unsigned readyEvents=0,rejoins=0;
    void reset(TravelNote n) noexcept {
        proof.clear();pending=recheck=fallback=false;barrier=n;movieSince=anchorAt=0;expectedKey=anchorKey=0;
    }
    void ready(uint64_t now,bool movie) noexcept {
        reset(TravelNote::Playing);++readyEvents;if(movie)movieSince=now;
    }
    void request(const SwitchGuard& signals,bool valid,unsigned to,unsigned from,uint64_t at=0) noexcept {
        proof.clear();pending=recheck=fallback=false;expectedKey=0;
        if(signals.closed)return; // A real save or title must still get READY.
        barrier=TravelNote::Request;
        pending=valid && signals.played && !signals.movies && !signals.requested &&
                (to==2 || to==255) && from!=to && from!=255 && from!=2;
        generation=signals.generation+1;stage=to;previous=from;
        // 4090 can explicitly refuse event 20. Never infer cancellation
        // from the selector alone. Keep title (2), save and cold loads shut.
        if(afterUnavailable){
            fallback=recheck=pending && to==255 && at && anchorAt && at>=anchorAt &&
                at-anchorAt<=500 && anchorGeneration==signals.generation &&
                anchorKey && anchorKey!=UINT32_MAX && readyEvents;
            expectedKey=fallback?anchorKey:0;
            pending=false;
        }
        anchorAt=0;anchorKey=0;
    }
    void after(const SwitchGuard& signals,bool valid,unsigned to,unsigned from,unsigned current) noexcept {
        if(!pending)return;
        pending=false;
        recheck=valid && generation==signals.generation && signals.closed && !signals.movies &&
                stage==to && previous==from && current==from;
    }
    void movie(uint64_t now,bool active) noexcept {
        pending=recheck=fallback=false;proof.clear();anchorAt=0;expectedKey=0;movieSince=active?now:0;
    }
    bool mayInspect(const SwitchGuard& signals) const noexcept {
        return recheck && generation==signals.generation && !signals.movies &&
               signals.closed && signals.played && readyEvents && barrier==TravelNote::Request;
    }
    bool staleMovie(const SwitchGuard& signals,uint64_t now) const noexcept {
        // MOVIE / MOVIE_AFTER bracket the open call, not playback.
        // A matching after-event can be lost when a load replaces a scene.
        return !signals.closed && signals.movies && movieSince && now>=movieSince &&
               now-movieSince>=3000 && readyEvents;
    }
    void joined(SwitchGuard& signals) noexcept {
        signals.ready();signals.movies=0;signals.playable();
        reset(TravelNote::Playing);++rejoins;
    }
};
inline TravelNote observed_travel(Gate gate,unsigned state) noexcept {
    switch(gate){
    case Gate::Movie:return TravelNote::Movie;
    case Gate::Cutscene:return TravelNote::Cutscene;
    case Gate::Dead:return TravelNote::Dead;
    case Gate::NotReady:return TravelNote::PlayerWait;
    case Gate::Loading:return TravelNote::PlayerOff;
    case Gate::Changing:return TravelNote::Changed;
    default:return state==1?TravelNote::Playing:TravelNote::Provider;
    }
}
}
