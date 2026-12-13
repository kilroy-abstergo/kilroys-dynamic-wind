#pragma once
#include "wind_core.hpp"
#include <string_view>

namespace kilroy {
enum class Mode {Adaptive, Manual, Serenity, Vanilla};
inline const char* mode_name(Mode m) {
    constexpr const char* names[]={"Adaptive","Manual","Serenity","Vanilla"};
    return names[static_cast<unsigned>(m)];
}
inline bool parse_mode(std::wstring_view value, Mode& result) {
    const wchar_t* names[]={L"Adaptive",L"Manual",L"Serenity",L"Vanilla"};
    for(unsigned i=0;i<4;++i) if(_wcsicmp(std::wstring(value).c_str(),names[i])==0) {
        result=static_cast<Mode>(i);return true;
    }
    return false;
}
enum class Weather {Unknown, Sunny, Cloudy, Fog, Windy, Rain, Snow, Storm};
inline const char* weather_name(Weather w) {
    constexpr const char* names[]={"unavailable","sunny","cloudy","fog","windy","rain","snow","storm"};
    return names[static_cast<unsigned>(w)];
}
// BSX.World/1 returns the field gameplay weather mask. See SDK GAME_RULES.md.
// Unknown future bits invalidate classification. Storm takes precedence over rain/cloud.
inline Weather classify(unsigned mask) {
    if(mask==0 || (mask & ~127u))return Weather::Unknown;
    if(mask & 64u)return Weather::Storm;
    if(mask & 2u)return Weather::Snow;
    if(mask & 1u)return Weather::Rain;
    if(mask & 8u)return Weather::Fog;
    if(mask & 16u)return Weather::Cloudy;
    if(mask & 32u)return Weather::Sunny;
    return Weather::Windy;
}
struct Curve {
    int cloud=12, fog=16, rain=50, snow=100;
    int pace=0; // Classic / Steady / Cinematic
    int cooperate=0; // yield to an observed active weather override
};
inline float adaptive_target(Weather w,float calm,const Curve& curve={}) {
    auto mix=[&](int gain){return calm+(1-calm)*(std::clamp(gain,0,100)/100.f);};
    switch(w){
    case Weather::Sunny:return calm;
    case Weather::Cloudy:return mix(curve.cloud);
    case Weather::Fog:return mix(curve.fog);
    case Weather::Rain:return mix(curve.rain);
    // The public mask cannot distinguish snow from blizzard, or wind from dust storm.
    case Weather::Snow:return mix(curve.snow);
    case Weather::Windy:case Weather::Storm:case Weather::Unknown:return 1.0f;
    }
    return 1.0f;
}
struct WindSettings {
    Mode mode=Mode::Adaptive, resume=Mode::Manual;
    float manual=0.10f, calm=0.15f;
    Curve curve{};
    bool resumeAuto=false; // Vanilla comparison remembers the policy as well as the effective mode.
};
inline Mode next_mode(Mode m){return static_cast<Mode>((static_cast<unsigned>(m)+1)%4);}
inline void switch_mode(WindSettings& s,Mode next){
    if(next==Mode::Vanilla && s.mode!=Mode::Vanilla)s.resume=s.mode;
    if(next!=Mode::Vanilla)s.resumeAuto=false;
    s.mode=next;
}
inline void toggle_native(WindSettings& s){switch_mode(s,s.mode==Mode::Vanilla?s.resume:Mode::Vanilla);}
inline void adjust(WindSettings& s,int step){
    if(s.mode==Mode::Vanilla || s.mode==Mode::Serenity)switch_mode(s,Mode::Manual);
    float& value=s.mode==Mode::Adaptive?s.calm:s.manual;
    value=step_factor(value,step);
}
struct WeatherSample {uint64_t at=0; unsigned mask=0;bool safe=true;bool hasController=false;unsigned overrides=0;};
inline bool fresh(const WeatherSample& w,uint64_t now){return w.at && now>=w.at && now-w.at<=1500;}
struct Response {float target;bool bypass;};
inline bool yielding(const WindSettings& s, WeatherSample w,uint64_t now){
    return s.curve.cooperate && fresh(w,now) && w.safe && w.hasController && w.overrides>0 && s.mode!=Mode::Vanilla;
}
inline Response response(const WindSettings& s,bool operational,WeatherSample w,uint64_t now){
    if(!operational || yielding(s,w,now) || s.mode==Mode::Vanilla || (fresh(w,now)&&!w.safe))return {1,true};
    switch(s.mode){
    case Mode::Manual:return {s.manual,false};
    case Mode::Serenity:return {0.08f,false};
    case Mode::Adaptive:{
        const Weather kind=fresh(w,now)?classify(w.mask):Weather::Unknown;
        return {adaptive_target(kind,s.calm,s.curve),kind==Weather::Unknown};
    }
    default:return {1,true};
    }
}
// Suppress short classifications at boundaries. Hold only live, trusted readings.
// A gap or any bypass invalidates both the active and the candidate state.
struct Front {
    Weather current=Weather::Unknown, pending=Weather::Unknown;
    uint64_t since=0,last=0,lastSample=0;
    Response resolve(const WindSettings& s,bool operational,WeatherSample sample,uint64_t now) {
        auto raw=response(s,operational,sample,now);
        if(raw.bypass || s.mode!=Mode::Adaptive || s.curve.pace==0){*this={};return raw;}
        const auto next=classify(sample.mask);
        // Worker ticks can keep arriving while the reader is silent.
        const bool discontinuity=sample.at<lastSample || sample.at-lastSample>1500;
        if(!last || now<last || now-last>1500 || discontinuity || next==Weather::Storm || next==current){
            current=pending=next;since=sample.at;
        }else{
            // Measure persistence entirely on the reader timeline. A late worker
            // tick must not add another whole reader interval to the hold.
            if(next!=pending){pending=next;since=sample.at;}
            const uint64_t wait=s.curve.pace==1?500:1250;
            if(sample.at>=since && sample.at-since>=wait)current=next;
        }
        last=now;lastSample=sample.at;
        return {adaptive_target(current,s.calm,s.curve),false};
    }
};
inline float advance(float current,Response r,double seconds,int pace=0){
    if(r.bypass || !valid_factor(current)||!valid_factor(r.target)||!std::isfinite(seconds)||seconds>2.0)return 1;
    if(seconds<=0 || current==r.target)return current;
    const double tau=r.target>current?(pace==2?2.8:pace==1?1.2:0.80):(pace==2?5.0:pace==1?2.0:1.25);
    const float value=static_cast<float>(r.target+(current-r.target)*std::exp(-seconds/tau));
    return std::abs(value-r.target)<0.0001f?r.target:value;
}
}
