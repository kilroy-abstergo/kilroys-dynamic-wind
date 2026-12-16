#pragma once
#include <bsx/world.h>
#include <cstring>
#include "switch_state.hpp"
namespace kilroy {
struct FieldReading {unsigned mask;unsigned state;Gate gate=Gate::Normal;}; // 0 unsafe world, 1 playable, 2 no service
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
    return {s.has_weather_mask?s.weather_mask:0,1};
}
}
