#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "hud_options.hpp"
namespace kilroy {
// The extra transparent rows extend upward from the existing top edge.
// Width, bottom anchor, slide distance and the original card stay unchanged.
constexpr int crestPad=28;
constexpr int noticeWidth=592,noticeBodyHeight=126,panelWidth=844,panelBodyHeight=524;
constexpr int noticeHeight=noticeBodyHeight+crestPad,panelHeight=panelBodyHeight+crestPad;
constexpr float welcomeHold=1800.0f,sliderHold=1500.0f;
// Keep an unavailable compositor from forcing retries at every worker tick.
struct HudRetry {
    uint64_t next=0;
    unsigned delay=0;
    bool ready(uint64_t now) const {return now>=next;}
    void failed(uint64_t now){delay=delay?std::min(1000u,delay*2):125u;next=now+delay;}
    void recovered(){next=0;delay=0;}
};
struct HudMotion {float alpha=0,offset=1;bool finished=false;};
inline float smooth(float value) noexcept {
    const float t=std::clamp(value,0.0f,1.0f);return t*t*(3.0f-2.0f*t);
}
// Integrate a raised cosine velocity. Both ends start at rest, including
// a slider reopened while it is leaving. Use double to avoid endpoint noise.
inline float notice_ease(float input) noexcept {
    const double t=std::clamp(double(input),0.,1.);
    constexpr double turn=6.283185307179586;
    return static_cast<float>(std::clamp(t-std::sin(turn*t)/turn,0.,1.));
}
struct GaugeGeometry {
    float value,target,left,right;
    bool separated;
};
inline GaugeGeometry gauge_geometry(float x,float width,int actual,int target) noexcept {
    const auto at=[&](int p){return x+width*std::clamp(p,0,100)/100.f;};
    const float a=at(actual),b=at(target);
    return {a,b,std::min(a,b),std::max(a,b),std::abs(a-b)>=12.f};
}
inline HudMotion hud_motion(float age_ms,float idle_ms,bool startup,float initial_alpha=0) noexcept {
    const float entrance=startup?420.0f:200.0f;
    const float hold=startup?welcomeHold:sliderHold;
    const float exit=startup?600.0f:450.0f;
    const float in=initial_alpha+(1.0f-initial_alpha)*notice_ease(age_ms/entrance);
    const float out=notice_ease((idle_ms-hold)/exit);
    return {in*(1.0f-out),1.0f-in*(1.0f-out),idle_ms>=hold+exit};
}

// The UI thread works in physical client pixels. Extra horizontal space on
// an ultrawide monitor should never make the overlay larger.
struct HudLayout {
    int x=0,y=0,width=0,height=0,alpha=0;
    bool operator==(const HudLayout& b) const noexcept {
        return x==b.x && y==b.y && width==b.width && height==b.height && alpha==b.alpha;
    }
};
inline HudLayout hud_layout(int w,int h,unsigned dpi,bool panel,HudMotion motion,const HudOptions& options={}) noexcept {
    if(w<100 || h<100 || !valid_hud(options) || !options.opacity)return {};
    const int width=panel?panelWidth:noticeWidth,height=panel?panelHeight:noticeHeight;
    const float preferred=std::clamp(std::max(h/1080.0f,dpi/96.0f),1.0f,2.0f);
    const float scale=std::min({2.f,preferred*(options.scale/100.f),(w-16.0f)/width,h/600.0f,(h-16.f)/height});
    const int px=std::lround(width*scale),py=std::lround(height*scale);
    const int bottom=std::lround((90.0f-24.0f*motion.offset)*scale);
    // Position moves within the free space, not across the monitor.
    // The centre and 90% vertical stop exactly reproduce the old anchor.
    const int x=options.x==50?(w-px)/2:8+int((int64_t(w-px-16)*options.x+50)/100);
    const int room=h-py;
    const int anchor=std::clamp(room-bottom,8,room-8);
    const int y=options.y<=90?8+int((int64_t(anchor-8)*options.y+45)/90):
        anchor+int((int64_t(room-8-anchor)*(options.y-90)+5)/10);
    const int alpha=int(std::lround(255.f*motion.alpha*(options.opacity/100.f)));
    return {x,y,px,py,alpha};
}
}
