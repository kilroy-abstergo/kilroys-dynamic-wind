#pragma once
#include <cstdint>
#include <optional>
namespace kilroy {
struct HudOptions {
    int scale=100,x=50,y=90,opacity=100,quality=2;
    int precipitation=100,lightning=65,aura=85;
    int cinematic=0,profile=0;
    bool operator==(const HudOptions& b)const noexcept {
        return scale==b.scale && x==b.x && y==b.y && opacity==b.opacity &&
            quality==b.quality && precipitation==b.precipitation &&
            lightning==b.lightning && aura==b.aura && cinematic==b.cinematic && profile==b.profile;
    }
    bool operator!=(const HudOptions& b)const noexcept{return !(*this==b);}
};
struct HudKey {
    const wchar_t* name;
    int HudOptions::* member;
    int low,high;
};
inline constexpr HudKey hudKeys[]={
    {L"Scale",&HudOptions::scale,50,150},{L"PositionX",&HudOptions::x,0,100},
    {L"PositionY",&HudOptions::y,0,100},{L"Opacity",&HudOptions::opacity,0,100},
    {L"Quality",&HudOptions::quality,0,2},{L"Precipitation",&HudOptions::precipitation,0,100},
    {L"Lightning",&HudOptions::lightning,0,100},{L"Aura",&HudOptions::aura,0,100},
    {L"Cinematic",&HudOptions::cinematic,0,1},{L"Profile",&HudOptions::profile,0,3}
};
inline bool valid_hud(const HudOptions& o)noexcept{
    for(const auto& key:hudKeys)if(o.*key.member<key.low || o.*key.member>key.high)return false;
    return true;
}
inline bool hud_enabled(bool modEnabled,bool hudEnabled,const HudOptions& options)noexcept{
    return modEnabled && hudEnabled && options.opacity>0 && valid_hud(options);
}
// Resolve presets on a copy. Position, opacity and effect choices always
// belong to the user. Returning to Custom restores its exact three values.
inline HudOptions resolved_hud(HudOptions o) noexcept {
    if(!valid_hud(o)){o.opacity=0;return o;}
    switch(o.profile){
        case 1:o.scale=75;o.quality=1;o.cinematic=0;break;
        case 2:o.scale=110;o.quality=2;o.cinematic=1;break;
        case 3:o.scale=90;o.quality=0;o.cinematic=1;break;
    }
    return o;
}
struct HudView {
    HudOptions options;
    bool panel,preview,dismiss;
};
// Temporary previews never toggle the worker's pinned F10 state.
class HudPreview {
    bool active_=false;
public:
    HudView view(const HudOptions& saved,bool pinned,const std::optional<HudOptions>& draft) noexcept {
        const bool preview=draft.has_value() && valid_hud(*draft);
        const bool dismiss=active_ && !preview && !pinned;
        active_=preview;
        return {resolved_hud(preview?*draft:saved),pinned || preview,preview,dismiss};
    }
};
// Gate the panorama only. Labels and opacity updates must still be presented.
struct HudCadence {
    uint64_t last=0,phase=0;
    bool started=false;
    void reset()noexcept{started=false;}
    bool due(int quality,uint64_t now)noexcept{
        constexpr uint64_t period=33334;
        if(quality!=1){reset();return quality>1;}
        // Keep the fractional part of a late poll. Restart after a pause
        // instead of repaying missed frames with a burst of presentations.
        if(!started || now<last || now-phase>=2*period){
            last=phase=now;started=true;return true;
        }
        if(now-phase<period || now-last<period/2)return false;
        phase+=period;last=now;return true;
    }
};
}
