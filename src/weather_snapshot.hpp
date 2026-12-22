#pragma once
#include <bsx/world.h>
#include <cstring>
#include "switch_state.hpp"
#include "weather_evidence.hpp"
namespace kilroy {
struct FieldReading {unsigned mask;unsigned state;Gate gate=Gate::Normal;uint32_t corroborationKey=0;unsigned present=0;}; // 0 unsafe world, 1 playable, 2 no service
template<size_t N> inline bool world_not_ready(const char (&reason)[N]) noexcept {
    // Only an explicit complete reason confirms a pause. Generic failures
    // or truncated messages are not evidence the world has closed.
    constexpr char closed[]="world is not ready";
    return N>=sizeof(closed) && std::memcmp(reason,closed,sizeof(closed))==0;
}
inline FieldReading observe_world(const bsx_world_service_v1* world) {
    if(!world||world->struct_size<sizeof(*world)||world->api_version<1||!world->snapshot_player_state)return {0,2};
    bsx_world_player_state_v1 s{};s.struct_size=sizeof(s);
    char reason[128]{};
    if(world->snapshot_player_state(world->context,&s,reason,sizeof(reason))!=BSX_OK)
        return world_not_ready(reason)?FieldReading{0,0,Gate::NotReady}:FieldReading{0,2,Gate::Service};
    // Providers may clear the caller's size. A shorter result can still
    // explicitly pause all modes even when it cannot supply weather.
    const size_t bytes=s.struct_size?s.struct_size:sizeof(s);
    using Player=bsx_world_player_state_v1;
    if(bytes>=offsetof(Player,world_ready)+sizeof(s.world_ready) && !s.world_ready)return {0,0,Gate::Loading};
    if(bytes>=offsetof(Player,in_movie)+sizeof(s.in_movie) && s.in_movie)return {0,0,Gate::Movie};
    if(bytes>=offsetof(Player,in_cutscene)+sizeof(s.in_cutscene) && s.has_cutscene && s.in_cutscene)return {0,0,Gate::Cutscene};
    if(bytes>=offsetof(Player,controlled_dead)+sizeof(s.controlled_dead) && s.has_controlled_dead && s.controlled_dead)return {0,0,Gate::Dead};
    if(bytes<offsetof(Player,weather_mask)+sizeof(s.weather_mask))return {0,2};
    // A matching live player field can corroborate the controller before a
    // dropout. An explicit blank, malformed flag or unknown mask breaks proof.
    const bool eligible=s.world_ready==1 && s.has_controlled_dead==1 && s.has_cutscene==1 &&
        (!s.has_weather_mask || (s.has_weather_mask==1 && s.weather_mask && !(s.weather_mask&~127u))) &&
        s.controlled_key && s.controlled_key!=UINT32_MAX;
    return {s.has_weather_mask?s.weather_mask:0,1,Gate::Normal,eligible?s.controlled_key:0,s.has_weather_mask};
}
// Independent of the original zero-override recovery. A single override
// is usable only with the player's proof of agreement and a live controller.
struct OverrideEvidence {
    uint64_t generation=0,last=0,first=0;
    uint32_t key=0,mask=0,direct=0;
    bool priorPlayer=false;
    Proof reset(Proof result) noexcept {*this={};return result;}
    Proof read(bool allowed,uint64_t token,uint64_t at,const FieldReading& player,
               bool known,unsigned count,unsigned ctl,bool hasMask) noexcept {
        if(!allowed || !at)return reset(Proof::Barrier);
        if(player.present>1 || (player.mask&~127u))return reset(Proof::Malformed);
        if(player.present && !player.mask)return reset(Proof::Blank);
        if(!player.corroborationKey || player.corroborationKey==UINT32_MAX)return reset(Proof::Unsafe);
        if(!known)return reset(Proof::NoController);
        if(!hasMask)return reset(Proof::NoMask);
        if(!ctl || (ctl&~127u))return reset(Proof::InvalidMask);
        if(player.mask && player.mask!=ctl)return reset(Proof::Conflict);
        if(!count)return reset(player.mask?Proof::Primary:Proof::Missing);
        if(count!=1)return reset(Proof::Multi);
        if(!dry_evidence(ctl))return reset(Proof::NotDry);
        // A direct pair can confirm the same dry field with the wind bit
        // toggled. A controller-only reading may never change a single bit.
        const bool sameField=mask==ctl || (player.mask && (mask^ctl)==4u);
        // Only a direct, consecutive pair can witness a dry weather change.
        // A character swap, new world or lost poll still starts from zero.
        const bool change=!sameField && player.mask && priorPlayer && direct>=3 &&
            last && generation==token && key==player.corroborationKey && at>last &&
            at-last>=200 && at-last<=directDryMs && at>=first && at-first>=500;
        if(change){last=at;mask=ctl;return Proof::DryChange;}
        const bool adjacent=last && generation==token && key==player.corroborationKey &&
            sameField && at>last && at-last>=200 &&
            at-last<=(player.mask && priorPlayer ? (direct>=3?releaseDryMs:directDryMs) : 300);
        if(!adjacent){
            *this={};
            if(!player.mask)return Proof::Unproven;
            generation=token;key=player.corroborationKey;mask=ctl;first=at;
        }
        last=at;
        if(player.mask){
            mask=ctl;
            priorPlayer=true;
            if(direct<3)++direct;
            if(direct==1)return Proof::Start;
            return direct>=3 && at-first>=500?Proof::Agreement:Proof::Training;
        }
        const bool single=priorPlayer;
        priorPlayer=false;
        // A second consecutive omission needs stronger evidence. It cannot
        // renew a one-off grace period on the strength of its own value.
        if(single)return Proof::Brief;
        if(direct>=3 && at-first>=500)return Proof::Confirmed;
        return reset(Proof::Unproven);
    }
};
struct ProviderRecovery {
    uint64_t generation=0,first=0,last=0;
    uint32_t key=0,flags=0,count=0;
    // No borrowed references, guessed offsets, stale masks or timer-only resume.
    bool confirm(uint64_t token,uint64_t at,uint32_t player,uint32_t mask) noexcept {
        if(!player || player==UINT32_MAX || !at || !mask || (mask&~127u)){
            *this={};return false;
        }
        if(!count || token!=generation || key!=player || flags!=mask || at<=last || at-last>750){
            *this={token,at,at,player,mask,1};return false;
        }
        if(at-last<200)return false;
        last=at;
        if(count<3)++count;
        return count>=3 && at-first>=500;
    }
};
}
