#pragma once
#include "hotkeys.hpp"
#include "weather_mailbox.hpp"

namespace kilroy {
struct InputContinuity {
    uint64_t seenPause=0;
    bool ready(const WeatherSample& w,uint64_t now){
        // On the first poll after a missed pause, drain queued pad events
        // and prime held keys without firing. Never replay across travel.
        const bool continuous=seenPause==w.history.lastPause;
        seenPause=w.history.lastPause;
        return continuous && !world_paused(w,now);
    }
};
using HeldKeys=std::array<bool,256>;
template<class Down> HeldKeys sample_primaries(const Bindings& bindings,Down down){
    HeldKeys result{},sampled{};
    for(const auto& b:bindings)if(b.key && !sampled[b.key]){
        result[b.key]=down(b.key);
        sampled[b.key]=true;
    }
    return result;
}
// Query modifiers only for a down primary. Polling Shift every idle tick
// can consume the legacy pressed-since-last-query bit used by other tools.
template<class Read> unsigned shortcut_modifiers(const Bindings& bindings,
        const HeldKeys& physical,bool allowed,Read read) {
    if(allowed)for(const auto& binding:bindings)
        if(binding.key && physical[binding.key])return read();
    return 0;
}
// A deliberate panel press can inspect a paused world. Never pass that
// press to the settings/slider code or replay a held key after travel.
inline bool paused_panel_press(const Bindings& bindings,const HeldKeys& physical,
                               const HeldKeys& held,unsigned mods,bool permit) noexcept {
    const auto& b=bindings[Panel];
    if(!permit || !b.key || held[b.key] || !chord_active(b,physical[b.key],mods,true,true))return false;
    for(const auto& other:bindings)
        if(other.key && other.key!=b.key && physical[other.key])return false;
    return true;
}
using KeyLatches=std::array<KeyRepeat,ActionCount>;
using Actions=std::array<bool,ActionCount>;
// Consume the same accepted actions as the worker. A held keyboard chord
// stays down between repeat ticks. Gamepad actions arrive as single pulses.
inline bool manual_adjustment(const Actions& fire,const KeyLatches& keys,bool enabled) noexcept {
    return enabled && ((fire[Less] || keys[Less].was) != (fire[More] || keys[More].was));
}
inline Actions sample_actions(const Bindings& bindings,KeyLatches& keys,HeldKeys& held,
                       const HeldKeys& physical,unsigned mods,unsigned pads,bool allowed,uint64_t now){
    Actions pressed{};
    for(size_t i=0;i<keys.size();++i){
        const auto& key=bindings[i];
        const bool on=chord_active(key,physical[key.key],mods,allowed,true);
        pressed[i]=keys[i].press(on && (!held[key.key] || keys[i].was),now,i==Less || i==More)
                   || (allowed && (pads & (1u<<i)));
    }
    held=physical;
    // Never resolve a simultaneous reset, reload or mode change by enum
    // priority. A held repeat counts even between deadlines. Latch every
    // involved physical key until release, including on keyboard/pad overlap.
    unsigned active=0;
    for(size_t i=0;i<ActionCount;++i)if(pressed[i] || keys[i].was)++active;
    if(active>1){keys={};pressed={};}
    return pressed;
}
}
