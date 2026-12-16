#pragma once
#include "weather_mailbox.hpp"
#include <sstream>
#include <locale>

namespace kilroy {
// Private worker-owned history. Never called by the wind getter or the
// provider. No I/O, allocation or new report requests during collection.
struct WeatherTrace {
    static constexpr unsigned capacity=256;
    enum class Status { Waiting, Future, Stale, Pause, Missing, Unknown, Live, Conflict };
    struct Row {
        uint64_t tick=0;
        WeatherMessage sample{};
        Status status=Status::Waiting;
        Mode mode=Mode::Vanilla;
        unsigned seeds=0;
        float filtered=-1, target=1, applied=1;
        bool bypass=false, follow=false, yield=false;
        Weather confirmed=Weather::Unknown;
        int gustSetting=0;
        float gustLift=0;
        bool rainHold=false,clearing=false,receding=false;
        int direction=0,rainSetting=0;
        float rainLift=0;
    };
    std::array<Row,capacity> rows{};
    unsigned size=0, next=0;
    uint64_t evicted=0;
    static Status status(const WeatherMessage& w,uint64_t now) noexcept {
        if(!w.at)return Status::Waiting;
        if(now<w.at)return Status::Future;
        if(!fresh(w,now))return Status::Stale;
        if(!w.safe)return Status::Pause;
        if(w.unavailable)return Status::Missing;
        if(w.conflict)return Status::Conflict;
        return classify(w.mask)==Weather::Unknown?Status::Unknown:Status::Live;
    }
    void observe(bool enabled,uint64_t now,const WeatherMessage& w,const WindSettings& settings,
                 const Front& front,Response command,float applied,bool checking=false) noexcept {
        if(!enabled){size=next=0;evicted=0;return;}
        const auto state=status(w,now);
        const bool follow=settings.curve.followClouds==1;
        const bool yield=checking || yielding(settings,w,now);
        if(size){
            const auto& prev=rows[(next+capacity-1)%capacity];
            // Repeated ticks are not new observations. Keep transitions on
            // the same publication (especially timeout and disabling).
            if(prev.sample.history.sequence==w.history.sequence && prev.sample.at==w.at &&
               prev.status==state && prev.seeds==front.sky.samples && prev.mode==settings.mode &&
               prev.bypass==command.bypass && prev.follow==follow && prev.yield==yield &&
               prev.target==command.target && prev.confirmed==front.current &&
               prev.gustSetting==settings.curve.cloudGust && prev.gustLift==front.sky.gustLift &&
               prev.rainSetting==settings.curve.rainGust && prev.rainLift==front.arrival.lift &&
               prev.rainHold==front.rain.holding && prev.clearing==front.clearing.active() &&
               prev.direction==front.sky.trend.direction && prev.receding==front.sky.edge.receding)return;
        }
        rows[next]={now,w,state,settings.mode,front.sky.samples,
                    front.sky.active()?front.sky.filtered:-1.f,command.target,applied,
                    command.bypass,follow,yield,front.current,settings.curve.cloudGust,front.sky.gustLift,front.rain.holding,front.clearing.active(),
                    front.sky.edge.receding,front.sky.trend.direction,settings.curve.rainGust,front.arrival.lift};
        next=(next+1)%capacity;
        if(size<capacity)++size;else ++evicted;
    }
    // Formatted only when the existing diagnostic report is captured.
    std::string csv() const {
        constexpr const char* states[]={"waiting","future","stale","pause","missing","unknown","live","conflict"};
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out<<"worker_ms,stamp_ms,clock,seq,status,mask,overrides,cover,field_break,override_break,sky_break,"
              "mode,follow,yielding,confirmed,seeds,filtered,target,applied,bypass,gust_setting,gust_lift,rain_hold,class_change_seq,last_storm_seq,clearing_hold,clock_conflicts,last_conflict_seq,cover_direction,gust_receding,rain_gust_setting,rain_gust_lift\n";
        for(unsigned i=0;i<size;++i){
            const auto& r=rows[(next+capacity-size+i)%capacity];
            const auto& w=r.sample;
            const auto& h=w.history;
            out<<r.tick<<','<<w.at<<','<<(!w.at?"none":w.conflict?"tie":w.captured?"capture":"receipt")<<','
               <<h.sequence<<','<<states[static_cast<unsigned>(r.status)]<<','<<w.mask<<',';
            if(w.hasController)out<<w.overrides;
            out<<',';
            if(w.hasController && valid_factor(w.cover))out<<w.cover;
            out<<','<<h.fieldBreak<<','<<h.overrideBreak<<','<<h.skyBreak<<','
               <<(static_cast<unsigned>(r.mode)<=static_cast<unsigned>(Mode::Vanilla)?mode_name(r.mode):"invalid")<<','<<r.follow<<','<<r.yield<<','<<weather_name(r.confirmed)<<','<<r.seeds<<',';
            if(valid_factor(r.filtered))out<<r.filtered;
            out<<','<<r.target<<','<<r.applied<<','<<r.bypass<<','<<r.gustSetting<<','<<r.gustLift<<','<<r.rainHold<<','<<h.classChange<<','<<h.lastStorm<<','<<r.clearing
               <<','<<h.conflicts<<','<<h.lastConflict<<','<<r.direction<<','<<r.receding<<','<<r.rainSetting<<','<<r.rainLift<<'\n';
        }
        return out.str();
    }
};
}
