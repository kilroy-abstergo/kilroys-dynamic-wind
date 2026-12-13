#pragma once
#include <bsx/world.h>
#include <cstring>
namespace kilroy {
struct FieldReading {unsigned mask;unsigned state;}; // 0 unsafe world, 1 playable, 2 no service
inline FieldReading observe_world(const bsx_world_service_v1* world) {
    if(!world||world->struct_size<sizeof(*world)||world->api_version<1||!world->snapshot_player_state)return {0,2};
    bsx_world_player_state_v1 s{};s.struct_size=sizeof(s);
    char reason[128]{};
    if(world->snapshot_player_state(world->context,&s,reason,sizeof(reason))!=BSX_OK)
        return {0,std::strcmp(reason,"world is not ready")==0?0u:2u};
    if(!s.world_ready||s.in_movie||(s.has_cutscene&&s.in_cutscene)||(s.has_controlled_dead&&s.controlled_dead))return {0,0};
    return {s.has_weather_mask?s.weather_mask:0,1};
}
}
