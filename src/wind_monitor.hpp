#pragma once
#include "wind_health.hpp"
#include "wind_incident.hpp"
#include <array>
namespace kilroy {
// Worker-only. A positive count proves an override, never its owner. Only
// distinct readings advance the release, and no lease outlives the reader.
enum class OverrideState { Unknown, Clear, Scaling, Yield, Checking, Vanilla };
struct ControllerWatch {
    OverrideState state=OverrideState::Unknown;
    uint64_t positive=0,clearStart=0,clearLast=0,seenBreak=0;
    unsigned zeros=0,count=0;
    void reset_count() noexcept {clearStart=clearLast=zeros=0;}
    bool observe(const WindSettings& s,const WeatherSample& w,uint64_t now) noexcept {
        const bool smart=s.curve.cooperate==2 && s.mode==Mode::Adaptive;
        if(!smart || !fresh(w,now) || world_paused(w,now) || !recent_weather(positive,now) ||
            w.history.overrideBreak!=seenBreak){
            positive=0;reset_count();
        }
        seenBreak=w.history.overrideBreak;
        const bool known=fresh(w,now) && !world_paused(w,now) && w.hasController;
        count=known?w.overrides:0;
        if(count){
            // Already applying dry field scaling. No native pulse on release to zero.
            if(smart)positive=w.smartScaling?0:w.at;
            reset_count();
            state=s.mode==Mode::Vanilla?OverrideState::Vanilla:yielding(s,w,now)?OverrideState::Yield:OverrideState::Scaling;
            return false;
        }
        if(positive){
            if(!known || classify(w.mask)==Weather::Unknown)reset_count();
            else if(w.at>clearLast && w.at>positive){
                if(!zeros)clearStart=w.at;
                ++zeros;clearLast=w.at;
            }
            if(zeros<3 || clearLast-clearStart<500){state=OverrideState::Checking;return true;}
            positive=0;reset_count();
        }
        state=known?OverrideState::Clear:OverrideState::Unknown;
        return false;
    }
};
// Track calls only while a live, advancing, playable field is in focus.
// A menu, alt-tab or late worker tick is not evidence of a stopped filter.
struct CallWatch {
    uint64_t lastField=0,lastCall=0,hits=0,lastGood=0;
    unsigned good=0;
    bool stalled=false;
    void observe(uint64_t stamp,uint64_t calls,bool eligible,bool valid,uint64_t now,bool playing) noexcept {
        // A stalled worker may outlive its weather reader. Require three fresh
        // native results for recovery even in Manual, without a field clock.
        if(stalled){
            if(!playing || !valid || now<lastGood || now-lastGood>1500)good=0;
            if(calls!=hits){
                hits=calls;
                if(!playing || !valid)return;
                lastGood=now;
                if(++good>=3){stalled=false;lastField=lastCall=lastGood=good=0;}
            }
            return;
        }
        if(!eligible || !stamp){lastField=lastCall=good=0;hits=calls;return;}
        if(stamp==lastField)return;
        if(!lastField || stamp<lastField || stamp-lastField>1500){
            lastField=lastCall=stamp;hits=calls;good=0;return;
        }
        lastField=stamp;
        if(calls!=hits){
            lastCall=stamp;hits=calls;
            good=0;
        }else{
            good=0;
            if(stamp-lastCall>=12000)stalled=true;
        }
    }
};
enum class Severity { None, Info, Warning, Error, Restored, Recent };
struct HudAlert {
    Severity level=Severity::None;
    const wchar_t *title=L"",*detail=L"",*action=L"";
    explicit operator bool()const noexcept{return level!=Severity::None;}
    bool operator==(const HudAlert& b) const noexcept {
        return level==b.level && title==b.title && detail==b.detail && action==b.action;
    }
};
inline bool is_problem(const HudAlert& a) noexcept {
    return a.level==Severity::Error || a.level==Severity::Warning;
}
// Keep the HUD clock separate from the reader. Never log or allocate here.
// A discontinuity between samples breaks the line, including a short pause
// observed only by the mailbox. Store actual elapsed time, not frame counts.
struct WindTimeline {
    static constexpr uint64_t window=60000, period=250;
    static constexpr unsigned capacity=unsigned(window/period)+1;
    struct Point {
        uint64_t at;
        int applied,target;
        bool valid,join,overrideActive,switched;
        unsigned events=0;
    };
    std::array<Point,capacity> data{};
    unsigned size=0,next=0;
    uint64_t stamp=0,version=0,pause=0;
    bool broken=false,marker=false;
    unsigned pendingEvents=0;
    const Point& at(unsigned i) const noexcept {return data[(next+capacity-size+i)%capacity];}
    void observe(uint64_t now,const WindDisplay& v,bool blocked,bool controlled,
                 bool switched,uint64_t lastPause,unsigned events=0) noexcept {
        if(size && now<stamp){size=next=0;broken=true;marker=false;pendingEvents=0;}
        pendingEvents|=events|(switched?unsigned(ActorSwap):0u);
        broken|=blocked || pause!=lastPause;
        pause=lastPause;marker|=switched;
        if(size && now-stamp<period)return;
        const bool join=size && !broken && at(size-1).valid && now-stamp<=750;
        data[next]={now,v.actual,v.target,!blocked,join,controlled,marker,pendingEvents};pendingEvents=0;
        next=(next+1)%capacity;
        if(size<capacity)++size;
        stamp=now;++version;broken=marker=false;
    }
};
// An absent FRAME stream gives us no proof that a load has finished.
// Record diagnostic evidence only while the existing native meter advances.
struct SilentReader {
    uint64_t since=0,last=0;
    bool failed=false;
    void observe(uint64_t now,uint64_t sampled,bool expected) noexcept {
        if(!expected){*this={};return;}
        if(!sampled || sampled>now || now-sampled>1500 || sampled<last ||
           (last && sampled-last>1500)){since=last=0;}
        if(!sampled || sampled>now || now-sampled>1500 || sampled==last)return;
        last=sampled;
        if(!since)since=sampled;
        if(sampled-since>=12000)failed=true;
    }
};

// Count transitions into the same fault. A held failure is one occurrence,
// independent of frame rate. No allocations or growing list on the worker.
struct RepeatWatch {
    enum Kind : unsigned { Reader, Invalid, Mismatch, Backup, Report, Settings, Count=Settings+unsigned(ProfileNotice::Recovered)+1 };
    static constexpr unsigned limit=10;
    static constexpr uint64_t window=30000;
    struct Bucket {
        std::array<uint64_t,limit> times{};
        unsigned next=0;
        uint64_t last=0;
        bool notified=false;
        bool begin(uint64_t now) noexcept {
            if(!last || now-last>window)notified=false;
            last=times[next]=now;
            next=(next+1)%limit;
            if(notified || !times[next] || now-times[next]>window)return false;
            notified=true;return true;
        }
    };
    static_assert(Count<32);
    std::array<Bucket,Count> buckets{};
    uint32_t prior=0;
    uint64_t last=0,until=0;
    unsigned active=Count,total=0;
    Mode mode=Mode::Vanilla;
    static const char* name(unsigned kind) noexcept {
        switch(kind){
        case Reader:return "reader_gap";
        case Invalid:return "invalid_sample";
        case Mismatch:return "output_mismatch";
        case Backup:return "backup_failure";
        case Report:return "report_failure";
        case Count:return "none";
        default:return profile_advice(ProfileNotice(kind-Settings)).code;
        }
    }
    bool observe(uint64_t now,bool eligible,Mode selected,uint32_t mask) noexcept {
        if(!eligible || selected!=mode || now<last || now-last>1500){
            if(last){buckets={};prior=0;until=last=0;active=Count;}
            mode=selected;
            if(!eligible)return false;
        }
        last=now;
        auto edges=mask & ~prior;prior=mask;
        bool started=false;
        for(unsigned i=0;edges && i<Count;++i,edges>>=1){
            if((edges&1) && buckets[i].begin(now)){
                ++total;
                if(now>=until){active=i;until=now+10000;started=true;}
            }
        }
        return started;
    }
    HudAlert alert(uint64_t now) const noexcept {
        if(now>=until || active==Count)return {};
        const wchar_t* title=active==Reader?L"Repeated weather gaps":
            active==Invalid?L"Invalid wind readings":active==Mismatch?L"Wind output mismatch":
            active==Backup?L"Backup keeps failing":active==Report?L"Report keeps failing":L"Repeated settings errors";
        return {Severity::Warning,title,L"10 separate occurrences within 30 seconds.",
            active>=Backup?L"Check the settings folder and the wind log.":L"Check the wind report if this continues."};
    }
};
struct Monitor {
    SilentReader silent{};
    RepeatWatch repeats{};
    WindTimeline timeline{};
    ReaderWatch reader{};
    RecoveryCheck recovery{};
    EventEdges edges{};
    IncidentLog incident{};
    FilterMeter meter{};
    HealthView health{};
    bool played=false,previousBypass=true;
    ControllerWatch controller{};
    CallWatch calls{};
    // Keep immediate diagnostics separate from the card the player is reading.
    static constexpr uint64_t confirmMs=3000,readMs=6500,entryMs=5000;
    HudAlert current{},card{};
    uint64_t until=0,switchSince=0,entered=0,since=0,polled=0;
    unsigned recoveries=0;
    bool announced=false;
    // The active F10 diagnosis is independent of automatic notices.
    bool everPlayed=false,bootFault=false;
    unsigned cards=0;
    enum Family { Setup,Wind,Weather,Storage,Families };
    std::array<uint64_t,Families> lastNotice{};
    uint64_t cleanSince=0;
    std::array<bool,Families> latched{};
    void update(HudAlert next,uint64_t now,bool visible,bool panel=false,bool boot=false) noexcept {
        const bool same=next==current;
        const bool gap=polled && (now<polled || now-polled>1500);
        polled=now;
        if(!same || !is_problem(next)){since=0;announced=false;}
        current=next;
        if(gap || !visible || panel){
            since=until=0;card={};
            if(panel && is_problem(next))announced=true; // already on F10
            if(!visible || panel)return;
        }
        if(now>=until)card={};
        if(card && card==current)announced=true; // same fault returned during its reading window
        if(!is_problem(next) || announced)return;
        if(!since)since=now;
        // A later problem cannot take away another card's reading time.
        if(now-since<(boot?600u:confirmMs) || card)return;
        card=next;until=now+readMs;announced=true;
    }
    void present(HudAlert next,uint64_t now,bool visible,bool panel,bool startup,Family family,bool healthy) noexcept {
        bootFault=startup;
        if(!healthy || is_problem(next) || !visible || now<cleanSince ||
           (polled && (now<polled || now-polled>1500)))cleanSince=0;
        else if(!cleanSince)cleanSince=now;
        else if(now-cleanSince>=8000)latched.fill(false);
        const bool recent=lastNotice[family] && now>=lastNotice[family] && now-lastNotice[family]<30000;
        if(is_problem(next) && (latched[family] || recent) && !panel){
            // Let an existing card finish. Do not restart it on a different
            // wording of the same problem or when returning from a menu.
            announced=true;current=next;
        }
        const auto oldUntil=until;
        update(next,now,visible,panel,startup);
        if(card && until!=oldUntil){
            ++cards;lastNotice[family]=now;latched[family]=true;
        }
        if(panel && visible && is_problem(next))latched[family]=true;
    }
    void adjust() noexcept {
        // A deliberate adjustment may replace a past notice, never a live error.
        if(card && !(card==current) && !is_problem(current)){card={};until=0;}
    }
    HudAlert banner(uint64_t now,bool panel) const noexcept {
        if(panel)return current;
        if(!card || now>=until)return {};
        if(card==current)return card;
        // Keep the title readable without claiming a repair or showing
        // instructions that may no longer be valid. Never extend the timer.
        return {Severity::Recent,card.title,L"Earlier alert. The wind status has changed.",
                L"Open the wind panel for the current status."};
    }
};

// Only an accepted strength shortcut can start or extend the compact slider.
// Once released, the existing compositor owns its hold and fade. Changes in
// weather, controller state and background saves never restart that clock.
enum class HudRequest { Hidden, Initialize, Panel, Fault, Adjust, FinishSlider };
struct HudDemand {
    uint64_t began=0,card=0;
    bool done=false;
    HudRequest choose(uint64_t now,bool eligible,bool panel,const HudAlert& alert,
                      bool welcome,bool played,bool menu,
                      bool adjusting=false,bool sliderActive=false) noexcept {
        if(!began)began=now;
        if(played || !welcome || menu || panel || adjusting || is_problem(alert) || now<began)done=true;
        if(!eligible){
            if(card)done=true;
            return HudRequest::Hidden;
        }
        if(panel)return HudRequest::Panel;
        if(menu)return HudRequest::Hidden;
        if(is_problem(alert) || alert.level==Severity::Recent)return HudRequest::Fault;
        if(adjusting)return HudRequest::Adjust;
        if(sliderActive)return HudRequest::FinishSlider;
        if(done)return HudRequest::Hidden;
        if(!card){
            if(now-began>3500){done=true;return HudRequest::Hidden;}
            if(now-began<600)return HudRequest::Hidden;
            card=now;
        }
        if(now<card || now-card>=2400){done=true;return HudRequest::Hidden;}
        return HudRequest::Initialize;
    }
};
}
