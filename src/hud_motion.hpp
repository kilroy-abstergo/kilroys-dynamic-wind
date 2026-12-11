#pragma once
#include <algorithm>
namespace kilroy {
struct HudMotion {float alpha=0,offset=1;bool finished=false;};
inline float smooth(float value) noexcept {
    const float t=std::clamp(value,0.0f,1.0f);return t*t*(3.0f-2.0f*t);
}
inline HudMotion hud_motion(float age_ms,float idle_ms,bool startup) noexcept {
    const float entrance=startup?520.0f:240.0f;
    const float hold=startup?4200.0f:1500.0f;
    const float exit=startup?600.0f:450.0f;
    const float in=smooth(age_ms/entrance),out=smooth((idle_ms-hold)/exit);
    return {in*(1.0f-out),1.0f-in*(1.0f-out),idle_ms>=hold+exit};
}
}
