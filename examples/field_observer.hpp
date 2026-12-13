#pragma once
#include "../src/kilroy_wind_api.h"
#include <cmath>
#include <optional>

// Standalone read-only example for a weather panel or seasonal comparison.
// No SDK, weather writers, callbacks, retained handles or last-good cache.
namespace wind_example {
struct Observation {
    uint32_t mask; // zero if not classifiable. Keep ALL known mixed conditions.
    std::optional<uint32_t> overrides; // zero is observed, nullopt is unknown
    bool fieldLive, ready, native, yielding, pending;
    float applied;
};

inline uint32_t primary(uint32_t mask) noexcept {
    if(!mask || (mask & ~KDW_KNOWN_WEATHER))return 0;
    if(mask & KDW_STORM)return 7;
    if(mask & KDW_SNOW)return 6;
    if(mask & KDW_RAIN)return 5;
    if(mask & KDW_FOG)return 3;
    if(mask & KDW_CLOUD)return 2;
    if(mask & KDW_SUN)return 1;
    return 4;
}

inline bool valid(const KilroyWindV1& s,uint64_t now) noexcept {
    if(s.size!=sizeof s || s.api!=KDW_API_V1 || !s.published_ms ||
       now<s.published_ms || now-s.published_ms>KDW_MAX_AGE_MS || s.mode>3)return false;
    auto factor=[](float x){return std::isfinite(x) && x>=0 && x<=1;};
    if(!factor(s.applied) || !factor(s.target))return false;
    const bool live=(s.flags & KDW_FIELD_LIVE)!=0;
    const bool ctrl=(s.flags & KDW_CONTROLLER)!=0;
    if(!live && (s.weather_mask || ctrl))return false;
    if(!ctrl && s.override_count)return false;
    if((s.flags & KDW_YIELDING) && (!s.override_count || !(s.flags & KDW_BYPASS) ||
                                   !(s.flags & KDW_READY) || s.mode==3))return false;
    return s.weather==primary(s.weather_mask);
}

// Consume immediately after a successful poll. V1 does not expose field age.
inline std::optional<Observation> observe(const KilroyWindV1& s,uint64_t now) noexcept {
    if(!valid(s,now))return std::nullopt;
    Observation view{s.weather ? s.weather_mask : 0u,std::nullopt,
        bool(s.flags & KDW_FIELD_LIVE),bool(s.flags & KDW_READY),bool(s.flags & KDW_BYPASS),
        bool(s.flags & KDW_YIELDING),bool(s.flags & KDW_SETTLING),s.applied};
    if(s.flags & KDW_CONTROLLER)view.overrides=s.override_count;
    return view;
}
}

// Link examples/read_wind.cpp once. Poll from a normal worker thread.
bool query_wind(KilroyWindV1& data);
std::optional<wind_example::Observation> poll_field();
