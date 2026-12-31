#pragma once
#include "wind_core.hpp"
#include <string_view>
#include "switch_state.hpp"
#include "weather_evidence.hpp"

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
    int cooperate=0; // 0 scale, 1 yield all, 2 smart Adaptive handoff
    int followClouds=0; // opt-in continuous dry-sky response
    int breeze=0; // sunny lulls, 0-100% depth control
    int cloudGust=0; // maximum % of the remaining gap to Cloud lift
    int rainGust=0; // % of the gap from confirmed rain to native wind
    int windOnly=100; // % of the gap to native on mask 4 only
    int gustGuard=0; // sustained dry gust reduction strength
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
    case Weather::Windy:return curve.windOnly==100?1.f:mix(curve.windOnly);
    case Weather::Storm:case Weather::Unknown:return 1.0f;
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
// Internal metadata only. A one-slot mailbox may collapse several accepted
// publications into one worker tick. Never replay skipped weather commands.
struct WeatherHistory {
    uint64_t sequence=0,fieldBreak=0,overrideBreak=0,skyBreak=0;
    uint64_t classChange=0,lastStorm=0;
    uint64_t conflicts=0,lastConflict=0,lastNonRain=0;
    uint64_t lastPause=0; // Sequence survives recovery between input polls.
    uint64_t pauseAt=0; // Last explicit stop not yet superseded by a playable frame.
};
struct WeatherSample {
    uint64_t at=0; unsigned mask=0;bool safe=true;bool hasController=false;unsigned overrides=0;
    float cover=-1.f; // Missing in V1/V2. A real zero is clear sky.
    WeatherHistory history{};
    Gate gate=Gate::Normal;
    bool witnessedDry=false;
    bool smartScaling=false; // worker-local decision, never published by BSX
    float precip=-1.f; // V6 optional controller reading, not a physical unit
};
// Only the source of a corroborated field changed. The current sample is
// real, and the mailbox must not have skipped a poll or seen a barrier.
inline bool same_weather_stream(const WeatherSample& a,const WeatherSample& b) noexcept {
    if(bridged(a.gate)||bridged(b.gate)){
        if(a.at==b.at && a.gate==b.gate && a.history.sequence==b.history.sequence)return true;
        return (a.gate==Gate::Normal || bridged(a.gate)) && (b.gate==Gate::Normal || bridged(b.gate)) &&
            a.safe && b.safe && a.hasController && b.hasController && a.overrides==1 && b.overrides==1 &&
            a.mask==b.mask && dry_evidence(a.mask) && b.at>a.at && b.at-a.at<=300 &&
            a.history.sequence && b.history.sequence==a.history.sequence+1 &&
            a.history.lastPause==b.history.lastPause;
    }
    if(a.gate==b.gate)return true;
    if(!((a.gate==Gate::Normal && b.gate==Gate::ProviderField) ||
         (b.gate==Gate::Normal && a.gate==Gate::ProviderField)))return false;
    return a.safe && b.safe && a.hasController && b.hasController && !a.overrides && !b.overrides &&
        a.mask==b.mask && classify(a.mask)!=Weather::Unknown && b.at>a.at && b.at-a.at<=750 &&
        a.history.sequence && b.history.sequence==a.history.sequence+1 &&
        a.history.lastPause==b.history.lastPause && a.history.fieldBreak==b.history.fieldBreak &&
        a.history.overrideBreak==b.history.overrideBreak;
}
inline bool usable_sky(const WeatherSample& w) noexcept {
    return w.safe && w.hasController && !w.overrides && valid_factor(w.cover) &&
           (w.mask==16 || w.mask==32 || w.mask==48);
}
inline bool recent_weather(uint64_t stamp,uint64_t now){
    return stamp && now>=stamp && now-stamp<=1500;
}
inline bool fresh(const WeatherSample& w,uint64_t now){return recent_weather(w.at,now);}
inline bool world_paused(const WeatherSample& w,uint64_t now){
    // A stopped FRAME clock after a confirmed load is still a load.
    if(w.gate==Gate::Loading && w.at && (!w.safe || w.history.pauseAt))return true;
    return fresh(w,now) && (!w.safe || recent_weather(w.history.pauseAt,now));
}
struct Response {float target;bool bypass;};
inline bool yielding(const WindSettings& s, WeatherSample w,uint64_t now){
    const bool trusted=w.smartScaling && w.overrides==1 && dry_evidence(w.mask) &&
        w.at && now>=w.at && ((w.gate==Gate::Normal && now-w.at<=(w.witnessedDry?sceneDryMs:directDryMs)) ||
                              (bridged(w.gate) && now-w.at<=300));
    const bool policy=s.curve.cooperate==1 || (s.curve.cooperate==2 && s.mode==Mode::Adaptive && !trusted);
    return policy && fresh(w,now) && w.safe && w.hasController && w.overrides>0 && s.mode!=Mode::Vanilla;
}
inline Response response(const WindSettings& s,bool operational,WeatherSample w,uint64_t now){
    if(!operational || yielding(s,w,now) || s.mode==Mode::Vanilla || world_paused(w,now))return {1,true};
    // The HUD and the consumer API also receive this command. Do not wait
    // until smoothing to reject an invalid active setting or retain its front.
    if((s.mode==Mode::Manual && !valid_factor(s.manual)) ||
       (s.mode==Mode::Adaptive && !valid_factor(s.calm)))return {1,true};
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
inline float advance(float current,Response r,double seconds,int pace=0){
    if(r.bypass || !valid_factor(current)||!valid_factor(r.target)||!std::isfinite(seconds)||seconds>2.0)return 1;
    if(seconds<=0 || current==r.target)return current;
    const double tau=r.target>current?(pace==2?2.8:pace==1?1.2:0.80):(pace==2?5.0:pace==1?2.0:1.25);
    const float value=static_cast<float>(r.target+(double(current)-r.target)*std::exp(-seconds/tau));
    if(std::abs(value-r.target)<0.0001f)return r.target;
    // A short tick can round back to the same float outside the snap threshold.
    // Move one representable step towards the target instead of stalling forever.
    return value==current?std::nextafter(current,r.target):value;
}
// Suppress short classifications at boundaries. Only trusted Adaptive readings
// may retain a candidate. Keep the applied factor independent of the raw mask.
// Estimate a passing front from sustained increases in dry cloud cover.
// This is a wind response, never a claim that a gust or storm was measured.
struct CloudEdge {
    double fast=0, slow=0;
    float priorMedian=0;
    uint64_t last=0;
    float amount=0,crest=0,trough=0,lift=0;
    bool receding=false;
    void observe(uint64_t stamp,float median,float room) noexcept {
        if(!last || stamp<=last || stamp-last>750){
            *this={};fast=slow=priorMedian=crest=trough=median;last=stamp;return;
        }
        const double dt=double(stamp-last)/1000.;
        last=stamp;
        // Two consecutive medians must support a rise. A high/low feed
        // alternates even through a median of three and must stay quiet.
        const double supported=std::min(priorMedian,median);
        // As the base falls the gap to the ceiling widens. Limit the
        // lift itself, not just the multiplier applied to that gap.
        crest=std::max(crest,median);
        if(!receding && crest-median>=.02f){receding=true;trough=median;}
        if(receding){
            trough=std::min(trough,median);
            if(supported-trough>=.05f){receding=false;crest=median;}
        }
        priorMedian=median;
        fast=supported+(fast-supported)*std::exp(-dt/.65);
        slow=supported+(slow-supported)*std::exp(-dt/3.8);
        // Ignore differences up to five cover points. Fade the boost when
        // the slower estimate catches up. No random real-time oscillation.
        const double x=std::clamp((fast-slow-.05)/.25,0.,1.);
        amount=static_cast<float>(x*x*(3.-2.*x));
        if(receding && room>0)
            amount=std::min(amount,static_cast<float>(lift*std::exp(-dt/.9)/room));
        lift=room*amount;
    }
};
// Compare two groups of three actual dry measurements. Confirmation
// prevents a high/low alternating feed from flashing opposite labels.
struct CoverTrend {
    std::array<float,6> window{};
    unsigned size=0;
    int direction=0,candidate=0;
    float change=0;
    bool alternating=false;
    float centre=0;
    void push(float value) noexcept {
        if(size==window.size()){
            for(unsigned i=1;i<size;++i)window[i-1]=window[i];
        }else ++size;
        window[size-1]=value;
        if(size<window.size())return;
        auto median=[&](int i){
            return std::clamp(window[i],std::min(window[i+1],window[i+2]),std::max(window[i+1],window[i+2]));
        };
        // A median of three flips on every observation of A,B,A,B,A,B.
        // Only merge tightly grouped, well-separated phases. A real trend,
        // a pair of equal readings or a missed sample breaks the pattern.
        const auto a=std::minmax({window[0],window[2],window[4]});
        const auto b=std::minmax({window[1],window[3],window[5]});
        alternating=a.second-a.first<=.04f && b.second-b.first<=.04f &&
            (b.first-a.second>=.16f || a.first-b.second>=.16f);
        if(alternating){
            centre=((a.first+a.second)+(b.first+b.second))*.25f;
            candidate=direction=0;change=0;return;
        }
        change=median(3)-median(0);
        const int next=change>=.06f?1:change<=-.06f?-1:0;
        if(next && candidate==next)direction=next;
        else if(direction*change<.03f)direction=0;
        candidate=next;
    }
};
struct CloudTrack {
    CoverTrend trend{};
    CloudEdge edge{};
    float gustLift=0,baseTarget=0;
    uint64_t previous=0;
    float older=0, recent=0, filtered=0;
    unsigned samples=0;
    bool active() const {return samples==3;}
    Response follow(const WindSettings& s,const WeatherSample& sample,Weather current,Response fallback,uint64_t now){
        // Keep storms, rain, fog, snow and wind-only masks on their existing
        // response. In particular, do not blend a still-confirmed storm away.
        if(s.curve.followClouds!=1 || !usable_sky(sample) ||
           (current!=Weather::Cloudy && current!=Weather::Sunny)){
            *this={};return fallback;
        }
        const bool gust=s.curve.cloudGust>0 && s.curve.cloudGust<=100 &&
                        now>=sample.at && now-sample.at<=750;
        if(!gust)edge={};
        const bool timely=now>=sample.at && now-sample.at<=750;
        if(!timely || sample.at<previous || sample.at-previous>750)trend={};
        gustLift=0;
        if(sample.at!=previous){
            const float value=sample.cover;
            if(timely)trend.push(value);
            if(samples>=2){
                // A single bad observation cannot move an otherwise steady
                // sky. Integrate on the reader clock, independently of FPS.
                const float median=trend.alternating?trend.centre:
                    std::clamp(value,std::min(older,recent),std::max(older,recent));
                if(!active())filtered=median;
                else{
                    const double dt=double(sample.at-previous)/1000.;
                    filtered=static_cast<float>(median+(double(filtered)-median)*std::exp(-dt/1.5));
                }
                if(trend.alternating)edge={};
                else if(gust)edge.observe(sample.at,median,std::max(0.f,1.f-filtered*filtered*(3-2*filtered)));
            }
            older=recent;recent=value;previous=sample.at;
            if(samples<3)++samples;
        }
        if(!active())return fallback;
        const float amount=filtered*filtered*(3-2*filtered);
        const float ceiling=adaptive_target(Weather::Cloudy,s.calm,s.curve);
        const float base=std::clamp(s.calm+(ceiling-s.calm)*amount,s.calm,ceiling);
        baseTarget=base;
        if(!gust || edge.amount==0)return {base,false};
        const float target=std::clamp(base+(ceiling-base)*edge.amount*(s.curve.cloudGust/100.f),base,ceiling);
        gustLift=target-base;
        return {target,false};
    }
};
// Require a continuous dry run before a single confirmed shower pulse.
// Integrate only on distinct captures. Polling never advances the envelope.
struct RainArrival {
    uint64_t last=0,sequence=0,dryStart=0,start=0;
    bool ready=false;
    int setting=0,rain=0,pace=0;
    float calm=0,lift=0;
    Response follow(const WindSettings& s,const WeatherSample& w,Weather current,Response base,uint64_t now){
        const auto& c=s.curve;
        const bool dry=usable_sky(w);
        if(base.bypass || s.mode!=Mode::Adaptive || c.followClouds!=1 ||
           c.rainGust<=0 || c.rainGust>100 || !w.safe || !w.hasController ||
           w.overrides || !valid_factor(w.cover) || !fresh(w,now) || now-w.at>750 ||
           (!dry && classify(w.mask)!=Weather::Rain)){
            *this={};return base;
        }
        const auto seq=w.history.sequence;
        if(last && (w.at<last || w.at-last>750 || seq<sequence || seq-sequence>1 ||
           (seq!=sequence && w.at==last) || c.rainGust!=setting || c.rain!=rain ||
           s.calm!=calm || c.pace!=pace))*this={};
        setting=c.rainGust;rain=c.rain;calm=s.calm;pace=c.pace;
        last=w.at;sequence=seq;lift=0;
        if(dry){
            start=0;
            if(!dryStart)dryStart=w.at;
            ready=w.at-dryStart>=10000;
            return base;
        }
        dryStart=0;
        if(current!=Weather::Rain){start=0;return base;}
        if(ready){start=w.at;ready=false;}
        if(!start || w.at-start>=8000){start=0;return base;}
        const auto ms=w.at-start;
        const float x=ms<=2000?float(ms)/2000.f:float(8000-ms)/6000.f;
        const float shape=x*x*(3.f-2.f*x);
        const float target=std::clamp(base.target+(1-base.target)*shape*(setting/100.f),base.target,1.f);
        lift=target-base.target;
        return {target,false};
    }
};
// Two slowly drifting layers. Evaluate on the reader timestamp, so that
// duplicate observations, render FPS and UI visibility cannot advance a lull.
// Reduce only the Calm component. Never amplify native wind or alter cloud lift.
inline Response sunny_breeze(const WindSettings& s,WeatherSample sample,Weather active,Response cmd,uint64_t now) {
    if(s.curve.breeze<=0 || s.curve.breeze>100 || s.mode!=Mode::Adaptive ||
       active!=Weather::Sunny || sample.mask!=32 || !fresh(sample,now) || !sample.safe ||
       !sample.hasController || sample.overrides || !valid_factor(sample.cover) ||
       sample.cover>=.4f || cmd.bypass || !valid_factor(cmd.target) ||
       !valid_factor(s.calm) || s.calm==0 || cmd.target<s.calm)return cmd;
    auto wave=[&](uint64_t period){
        const double x=double(sample.at%period)/double(period);
        return .5-.5*std::cos(x*6.283185307179586);
    };
    const double clear=1.-std::min(1.,double(sample.cover)*2.5);
    const double depth=.20*(s.curve.breeze/100.)*clear*clear*(3.-2.*clear);
    const double lull=.68*wave(29371)+.32*wave(10789);
    cmd.target=std::clamp(float(cmd.target-s.calm*depth*lull),0.f,cmd.target);
    return cmd;
}
// Shape the selected wet lift only after three independent agreeing frames.
// A zero during a wet mask can be an empty controller. Never infer clear sky.
struct WetTrend {
    Weather kind=Weather::Unknown;
    uint64_t last=0,seq=0;
    unsigned count=0;
    float level=0;
    bool tracking=false;
    Response follow(const WindSettings& s,const WeatherSample& w,Weather current,Response base,uint64_t now){
        if(base.bypass || s.mode!=Mode::Adaptive || !w.safe || !w.hasController || w.overrides ||
           w.gate!=Gate::Normal || !w.at || now<w.at || now-w.at>425 || !w.history.sequence ||
           !valid_factor(w.precip) || w.precip<=0 || (w.mask&3u)==3u ||
           (current!=Weather::Rain && current!=Weather::Snow) || current!=classify(w.mask) ||
           base.target>=1.f || base.target!=adaptive_target(current,s.calm,s.curve)){
            *this={};return base;
        }
        if(last!=w.at || seq!=w.history.sequence){
            if(kind!=current || seq+1!=w.history.sequence || w.at<=last ||
               w.at-last<200 || w.at-last>425)*this={};
            level=count?level+.25f*(w.precip-level):w.precip;
            if(count<3)++count;
            kind=current;last=w.at;seq=w.history.sequence;
            tracking=count>=3;
        }
        if(!tracking)return base;
        // Keep snow conservative because the field may include a blizzard.
        const float depth=current==Weather::Rain?.40f:.12f;
        const float strength=level*level*(3.f-2.f*level);
        return {base.target-(base.target-s.calm)*depth*(1.f-strength),false};
    }
};
struct Front {
    WetTrend wet{};
    RainArrival arrival{};
    CloudTrack sky;
    WeatherHistory seen{};
    // Hold a wind command only, never a sky reading or a transient boost.
    // Require fresh dry evidence to enter. A continuous, independently
    // fresh rain candidate then holds the command until confirmation.
    // Never extend a sample lease or count worker polls as new readings.
    struct RainHandoff {
        uint64_t stamp=0;
        float target=0,calm=0;
        int cloud=0;
        bool holding=false;
        // Last dry base, for diagnostics and edits only. Never feed this back into the dry filter or gusts.
        uint64_t dryAt=0;
        float dryCover=0;
        bool valid(const WindSettings& s,const WeatherSample& w,uint64_t now) const {
            return stamp && now>=stamp && now-stamp<=1500 && s.curve.followClouds==1 &&
                calm==s.calm && cloud==s.curve.cloud && w.hasController && !w.overrides && valid_factor(w.cover);
        }
    } rain;
    // The first two dry observations cannot establish a median. Hold only
    // a bounded command, never wet cover, while rebuilding from scratch.
    struct Clearing {
        uint64_t start=0;
        float target=0,calm=0;
        int cloud=0,rain=0;
        bool active() const {return start!=0;}
        bool valid(const WindSettings& s,uint64_t now) const {
            return active() && now>=start && now-start<=1500 &&
                s.calm==calm && s.curve.cloud==cloud && s.curve.rain==rain;
        }
    } clearing;
    bool wetTrusted=false;
    enum class Crossing { None, IntoRain, IntoDry };
    Crossing crossing=Crossing::None;
    // Distinct strengths may never satisfy the normal hold. Accumulate only
    // the change all consecutive readings agree on, e.g. from 100% down to
    // 52.5% when the requests alternate between 20.2% and 52.5%.
    struct Range {
        unsigned count=0;
        uint64_t start=0;
        Weather nearest=Weather::Unknown;
        float calm=0;
        Curve curve{};
        void clear(){count=0;}
        bool matches(const WindSettings& s) const {
            const auto& c=s.curve;
            return calm==s.calm && curve.cloud==c.cloud && curve.fog==c.fog &&
                   curve.rain==c.rain && curve.snow==c.snow && curve.windOnly==c.windOnly && curve.pace==c.pace &&
                   curve.cooperate==c.cooperate;
        }
        Weather observe(const WindSettings& s,Weather active,Weather next,float target,uint64_t at,uint64_t wait){
            const float base=adaptive_target(active,s.calm,s.curve);
            const float edge=adaptive_target(nearest,s.calm,s.curve);
            const bool rising=target>base;
            if(!count || rising!=(edge>base)){
                start=at;count=1;nearest=next;calm=s.calm;curve=s.curve;
            }else{
                if(rising?target<edge:target>edge)nearest=next;
                if(count<3)++count;
            }
            // Require three independent observations and a longer interval
            // than exact confirmation (1, 1.5 or 3 s on the reader clock).
            if(count<3 || at-start<2*wait+500)return active;
            clear();
            return nearest;
        }
    } range;
    Weather current=Weather::Unknown, pending=Weather::Unknown;
    uint64_t since=0,last=0,lastSample=0;
    uint64_t easingSince=0;
    Mode mode=Mode::Vanilla;
    int pace=0;
    float pendingTarget=1;
    Response resolve(const WindSettings& s,bool operational,WeatherSample sample,uint64_t now) {
        const auto base=resolve_base(s,operational,sample,now);
        return arrival.follow(s,sample,current,wet.follow(s,sample,current,base,now),now);
    }
    Response resolve_base(const WindSettings& s,bool operational,const WeatherSample& sample,uint64_t now) {
        const auto raw=response(s,operational,sample,now);
        if(raw.bypass){*this={};return raw;}
        const bool restart=mode!=s.mode || now<last || now-last>1500;
        mode=s.mode;last=now;
        if(restart)easingSince=now;
        if(mode!=Mode::Adaptive){
            sky={};rain={};clearing={};wetTrusted=false;crossing=Crossing::None;
            current=pending=Weather::Unknown;
            since=lastSample=0;pace=0;range.clear();
            return raw;
        }
        if(range.count && !range.matches(s))range.clear();
        const auto next=classify(sample.mask), previous=current;
        // Worker ticks can keep arriving while the reader is silent.
        const auto& h=sample.history;
        // A raw omission is recorded by the mailbox before policy is known.
        // Ignore only this exact, freshly corroborated observation. A skipped
        // publication or a changed pause sequence must still break continuity.
        const bool covered=bridged(sample.gate) && h.fieldBreak==h.sequence && seen.sequence &&
            h.sequence==seen.sequence+1 && h.lastPause==seen.lastPause &&
            sample.at>lastSample && sample.at-lastSample<=300 && (!s.curve.cooperate || sample.smartScaling);
        const bool interrupted=(!covered && h.fieldBreak!=seen.fieldBreak) ||
                               (s.curve.cooperate && !sample.smartScaling && h.overrideBreak!=seen.overrideBreak);
        const bool discontinuity=interrupted || sample.at<lastSample || sample.at-lastSample>1500;
        // A slow worker may see rain, then rain again, missing a dry
        // interruption in between. Never count this as a continuous hold.
        // Storm exit only needs continuous absence of the storm bit.
        const bool skipped=h.sequence>seen.sequence && h.sequence-seen.sequence>1;
        // Collapsed dry masks may change between sunny and cloudy. Treat
        // them as one family only if every intervening reading was usable.
        const bool dryRun=current==Weather::Rain && s.curve.followClouds==1 &&
            usable_sky(sample) && h.skyBreak<=seen.sequence;
        const bool wetRun=next==Weather::Rain && pending==Weather::Rain &&
            h.lastNonRain<=seen.sequence && crossing==Crossing::IntoRain;
        const bool broken=skipped && !dryRun && !wetRun && (current==Weather::Storm ?
            h.lastStorm>seen.sequence : h.classChange>seen.sequence);
        if(broken){pending=current;range.clear();}
        // Remember only that dry tracking was rebuilding. Equal flag lifts
        // cannot confirm a single shower after the clearing command expires.
        const bool rebuilding=sky.samples>0 && !sky.active();
        if(restart || discontinuity || h.skyBreak!=seen.skyBreak)sky={};
        const bool missedBreak=skipped && !wetRun && h.skyBreak>seen.sequence;
        // A fresh wet observation may coincide with a Calm/Cloud edit.
        // Reprice the previous base once, never extend the original dry lease.
        if(rain.holding && sample.at>lastSample && next==Weather::Rain &&
           now>=rain.dryAt && now-rain.dryAt<=1500 &&
           (rain.calm!=s.calm || rain.cloud!=s.curve.cloud)){
            const float f=rain.dryCover;
            const float cap=adaptive_target(Weather::Cloudy,s.calm,s.curve);
            rain.target=std::clamp(s.calm+(cap-s.calm)*(f*f*(3-2*f)),s.calm,cap);
            rain.calm=s.calm;rain.cloud=s.curve.cloud;
        }
        if(restart || discontinuity || broken || missedBreak ||
           !rain.valid(s,sample,now))rain={};
        const bool continuous=!restart && !discontinuity && !broken &&
            !missedBreak && s.curve.followClouds==1 &&
            sample.hasController && !sample.overrides && valid_factor(sample.cover);
        if(!continuous || (!usable_sky(sample) && next!=Weather::Rain) ||
           !clearing.valid(s,now))clearing={};
        seen=h;
        if(discontinuity)easingSince=now;
        // Flag gains are not the actual command while following cover.
        // A single wet reading cannot inherit time from a pending cloud
        // classification. Alternate dry masks confirm one rain exit.
        const auto boundary=(restart || discontinuity || s.curve.followClouds!=1)?Crossing::None:
            current==Weather::Rain && usable_sky(sample)?Crossing::IntoDry:
            (current==Weather::Sunny || current==Weather::Cloudy) && next==Weather::Rain &&
                ((continuous && rebuilding) || rain.stamp || clearing.active() || crossing==Crossing::IntoRain)?Crossing::IntoRain:Crossing::None;
        const uint64_t wait=s.curve.pace==2?1250:s.curve.pace==1?500:250;
        if(crossing!=boundary && (sample.at>lastSample || boundary==Crossing::None)){
            pending=current;range.clear();crossing=boundary;
        }
        if(boundary!=Crossing::None){
            if(sample.at>lastSample){
                if(pending==current || (boundary==Crossing::IntoRain && pendingTarget!=raw.target))
                    since=sample.at;
                pending=next;pendingTarget=raw.target;
                if(sample.at-since>=wait){
                    current=next;crossing=Crossing::None;
                }
            }
        }else if(restart || discontinuity || next==Weather::Storm || next==current ||
           (current!=Weather::Storm && raw.target==adaptive_target(current,s.calm,s.curve))){
            current=pending=next;since=sample.at;range.clear();
        }else if(sample.at>lastSample){
            // Only a new reading counts. Compare the requested strength as it
            // was observed so edits to Calm or lift cannot backdate confirmation.
            // After a storm, confirm the absence of the storm bit. A changing
            // mix of rain, cloud and sun must not pin the old storm forever.
            if(pending==current || (current!=Weather::Storm && raw.target!=pendingTarget))since=sample.at;
            pending=next;pendingTarget=raw.target;
            if(sample.at>=since && sample.at-since>=wait){
                current=next;
                range.clear();
            }else if(current!=Weather::Storm){
                current=range.observe(s,current,next,raw.target,sample.at,wait);
                // A promoted range may have reached the exact requested
                // strength under another name. Resolve the tie now instead
                // of requiring an extra poll on faster machines.
                if(current!=previous && adaptive_target(current,s.calm,s.curve)==raw.target)
                    current=next;
            }
        }
        if(previous==Weather::Storm && current!=Weather::Storm)easingSince=now;
        pace=s.curve.pace;lastSample=sample.at;
        const Response classified=current==next?raw:Response{adaptive_target(current,s.calm,s.curve),false};
        const auto result=sky.follow(s,sample,current,classified,now);
        const bool leavingWet=wetTrusted && (previous==Weather::Rain || previous==Weather::Storm);
        wetTrusted=(current==Weather::Rain || current==Weather::Storm) &&
            s.curve.followClouds==1 && sample.hasController && !sample.overrides && valid_factor(sample.cover);
        if(sky.active()){
            clearing={};
            rain={sky.previous,sky.baseTarget,s.calm,s.curve.cloud,false,sky.previous,sky.filtered};
        }else if(sky.samples && continuous && (leavingWet || rain.holding)){
            // A single unconfirmed shower already has a non-gust base.
            const float prior=rain.holding?rain.target:adaptive_target(previous,s.calm,s.curve);
            const float cap=adaptive_target(Weather::Cloudy,s.calm,s.curve);
            clearing={sample.at,std::clamp(prior,s.calm,cap),s.calm,s.curve.cloud,s.curve.rain};
            rain={};
        }else if(rain.stamp && next==Weather::Rain &&
                (current==Weather::Sunny || current==Weather::Cloudy)){
            rain.holding=true;
            rain.stamp=sample.at;
            return {rain.target,false};
        }else rain={};
        if(clearing.active()){
            // Chattering rain flags cannot extend this hold. Even a second
            // shower inside the 1.5 s window has to pass normal confirmation.
            if(sky.samples || (next==Weather::Rain &&
               (current==Weather::Sunny || current==Weather::Cloudy)))
                return {clearing.target,false};
            clearing={};
        }
        // Never attenuate a front gust or a wet/clearing handoff.
        if(sky.gustLift>0 || crossing!=Crossing::None)return result;
        return sunny_breeze(s,sample,current,result,now);
    }
    float apply(float factor,Response command,double seconds,double ramp=.5,uint64_t returned=0,
                bool recovering=false,bool verifiedReturn=false) const {
        // Ramp the exponential's speed from zero to normal over the selected interval
        // after a handoff. Integrate smoothstep so splitting a tick is harmless.
        // Do not backdate the new command into a load or pause. A storm can
        // interrupt the ramp immediately. Preserve advance's long-gap guard.
        if(current!=Weather::Storm && seconds>0 && seconds<=2.0){
            const auto origin=std::max(easingSince,returned);
            const double age=last>=origin?double(last-origin)/1000.0:0.;
            if(age-seconds<ramp){
                const auto elapsed=[ramp](double t){
                    if(t<=0)return 0.0;
                    if(t>=ramp)return t-.5*ramp;
                    const double x=t/ramp;
                    return ramp*x*x*x*(1-.5*x);
                };
                seconds=elapsed(age)-elapsed(age-seconds);
            }
        }
        // Keep the normal start ramp. Only shorten the long tail after a
        // field outage or verified dry return. Respect slower pace settings.
        if((recovering || verifiedReturn) && !pace && seconds>0 && seconds<=.25 && factor>command.target)
            seconds*=verifiedReturn?2.5:2.;
        return advance(factor,command,seconds,pace);
    }
};
}
