#pragma once
#include "wind_labels.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace kilroy {
// The illustration has its own clock. A still day can have drifting clouds
// without suggesting that the wind itself is moving.
using SkyWeights=std::array<float,8>;
inline SkyWeights single_sky(unsigned w) noexcept {
    SkyWeights a{};a[w<8?w:0]=1;return a;
}
struct SkyFrame {
    SkyWeights layers{};
    float phase=0;
    bool active=false;
    bool valid() const noexcept {
        if(!active)return true;
        float total=0;
        for(float w:layers){if(!(w>=0 && w<=1.00001f))return false;total+=w;}
        return phase>=0 && phase<1 && std::abs(total-1)<.0001f;
    }
};
class SkyClock {
    SkyFrame frame_{};
    SkyWeights start_{};
    uint64_t last_=0;
    uint32_t cycle_=0,elapsed_=0;
    unsigned goal_=0;
    static constexpr uint32_t duration=1850000,period=16000000;
public:
    SkyFrame frame()const noexcept{return frame_;}
    void reset()noexcept{frame_={};goal_=cycle_=elapsed_=0;last_=0;}
    bool advance(const WindDisplay& v,uint64_t now,bool animated=true)noexcept{
        auto weather=unsigned(panel_weather(v));
        // Keep a visual cover override until the reading moves five points
        // back inside the band. Never alter the raw label, weather or wind.
        if(frame_.active && v.observedCover>=0 && v.observedCover<=100){
            if(v.field.kind==Weather::Sunny && goal_==unsigned(Weather::Cloudy) && v.observedCover>60)
                weather=goal_;
            if(v.field.kind==Weather::Cloudy && goal_==unsigned(Weather::Sunny) && v.observedCover<20)
                weather=goal_;
        }
        if(!v.operational || v.mode!=Mode::Adaptive || v.yielding ||
           v.field.status!=FieldStatus::Live || !weather || weather>=8){
            const bool dirty=frame_.active;reset();return dirty;
        }
        // A still panel follows accepted changes without a running clock.
        // Pending samples retain the last confirmed sky, including cover hysteresis.
        if(!animated){
            if(v.transition || (frame_.active && goal_==weather))return false;
            frame_={single_sky(weather),0,true};goal_=weather;elapsed_=duration;
            return true;
        }
        if(!frame_.active){
            if(v.transition)return false;
            frame_={single_sky(weather),0,true};goal_=weather;last_=now;elapsed_=duration;
            return true;
        }
        // Keep the last accepted destination while a provider confirms a change.
        // When interrupted, start exactly at the visible mixture, never a stale endpoint.
        if(!v.transition && goal_!=weather){
            goal_=weather;start_=frame_.layers;elapsed_=0;last_=now;return true;
        }
        if(now<last_){last_=now;return false;}
        if(now-last_<15000)return false;
        const auto delta=uint32_t(std::min<uint64_t>(now-last_,75000));last_=now;
        cycle_=(cycle_+delta)%period;frame_.phase=float(cycle_)/period;
        if(elapsed_<duration){
            elapsed_=std::min(duration,elapsed_+delta);
            const float t=float(elapsed_)/duration;
            const float s=t*t*t*(10.f+t*(-15.f+6.f*t));
            const float a=std::clamp(s,0.f,1.f);
            for(unsigned i=0;i<8;++i)frame_.layers[i]=start_[i]*(1-a)+(i==goal_?a:0.f);
            if(elapsed_==duration)frame_.layers=single_sky(goal_);
        }
        return true;
    }
};

// The two phases wrap independently. Weather cycles in eight seconds.
// Flow integrates the applied multiplier, never the configured target.
struct ValleyEffects {
    // Percentages are rendering controls only. Invalid input fails dark.
    int precipitation=100,lightning=65,aura=85;
    static float amount(int value) noexcept {return value>=0 && value<=100?value*.01f:0.f;}
};
struct PanoramaRect {
    float x,y,zoom;
    constexpr float width()const {return 412.f*zoom;}
    constexpr float height()const {return 158.f*zoom;}
};
inline constexpr PanoramaRect panorama_rect(bool wide)noexcept{
    return wide?PanoramaRect{61.5f,45.f,1.75f}:PanoramaRect{170.f,102.f,1.f};
}
inline bool wide_panel(bool requested,const WindDisplay& wind)noexcept{
    // Keep all diagnostics and recovery actions in the detailed panel.
    return requested && wind.operational && wind.notice==ProfileNotice::None;
}
struct PanelFrame {
    float flow=0, time=0, power=-1; // -1 selects current power for standalone renders
    SkyFrame sky{};
    // No live source is connected. Only explicit offline previews supply this.
    // Out of range, infinity and NaN all select the original art.
    float previewHour=-1;
    ValleyEffects effects{};
    bool cinematic=false;
    bool timed() const noexcept{return previewHour>=0 && previewHour<24;}
    bool valid() const noexcept {
        return sky.valid() && flow>=0 && flow<1 && time>=0 && time<1 &&
               (power==-1 || (power>=0 && power<=1));
    }
};
inline bool panel_signal(const WindDisplay& v) noexcept {
    if(!v.operational || v.yielding || v.field.status==FieldStatus::Paused)return false;
    return v.mode!=Mode::Adaptive || (!v.transition && v.field.status==FieldStatus::Live &&
                                      v.field.kind!=Weather::Unknown);
}
inline float panel_power(const WindDisplay& v) noexcept {
    return std::clamp(v.actual,0,100)*.01f;
}
class PanelClock {
    // Round to drawing coordinates only at presentation. Accumulating the
    // rounded phase each tick made long sessions depend on the tick rate.
    double flow_=0,power_=-1;
    uint32_t weatherUs_=0;
    static constexpr uint32_t period=8000000;
    uint64_t last_=0;
    bool playing_=false;
public:
    PanelFrame frame()const noexcept {
        const auto flow=static_cast<float>(flow_);
        return {flow<1.f?flow:0.f,float(weatherUs_)/period,static_cast<float>(power_)};
    }
    void pause() noexcept {playing_=false;}
    // Called only by the existing presenter. Never start a timer or queue frames.
    bool advance(const WindDisplay& v,uint64_t micros) noexcept {
        const double power=std::clamp(v.actual,0,100)*.01;
        if(!panel_signal(v) || !power){
            pause();power_=0;return false;
        }
        if(!playing_ || micros<last_){
            playing_=true;last_=micros;power_=power;return false;
        }
        const auto delta=micros-last_;
        if(delta<8000)return false;
        last_=micros;
        const auto step=static_cast<uint32_t>(std::min<uint64_t>(delta,50000));
        const double dt=step*.000001;
        // Integrate the exponential exactly so an uneven cadence doesn't change
        // distance. Bound long stalls instead of skipping ahead by several cycles.
        const double diff=power_-power;
        const double decay=diff==0?0:std::exp(-dt*7.5);
        const double area=dt*power+diff*((1-decay)/7.5);
        power_=power+diff*decay;
        flow_+=.038*dt+.346*area;
        if(flow_>=1)flow_-=1;
        weatherUs_=(weatherUs_+step)%period;
        return true;
    }
};
}
