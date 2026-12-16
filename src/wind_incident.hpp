#pragma once
#include "wind_health.hpp"
#include <sstream>
#include <iomanip>
#include <locale>
namespace kilroy {
// 10 seconds either side of an incident, sampled at 2 Hz. Preserve the
// trigger frame even when the preceding sample landed on this same tick.
struct IncidentLog {
    struct Row {
        uint64_t ms=0;
        unsigned events=0,mask=0,overrides=0;
        Gate gate=Gate::Normal;
        Mode mode=Mode::Manual;
        FieldStatus field=FieldStatus::Waiting;
        WindIssue issue=WindIssue::None;
        int applied=0,target=0;
        float in=0,out=0,ratio=-1,requested=1;
        Signal signal=Signal::Waiting;
        bool bypass=false,known=false;
    };
    static constexpr unsigned before=20,after=20;
    std::array<Row,before> ring{};
    std::array<Row,before+after+1> record{};
    unsigned next=0,size=0,n=0,events=0,number=0;
    uint64_t last=0,trigger=0,revision=0;
    bool active=false;
    const wchar_t* reason=L"";
    bool observe(uint64_t now,const WindDisplay& v,const WeatherSample& w,
                 const FilterMeter& meter,bool bypass,unsigned bits,const wchar_t* why) noexcept {
        if(last && now<last)*this={};
        events|=bits;
        const bool start=!active && (bits&Failure);
        const bool end=active && now-trigger>=10000;
        if(!start && !end && last && now-last<500)return false;
        const bool known=fresh(w,now) && w.safe && w.hasController;
        const Row row{now,events,v.field.mask,known?w.overrides:0,w.gate,v.mode,v.field.status,v.issue,
            v.actual,v.target,meter.input,meter.output,meter.ratio,meter.expected,meter.state,bypass,known};
        events=0;
        if(start){
            ++number;trigger=now;active=true;n=0;reason=why;
            for(unsigned i=0;i<size;++i){
                const auto& prev=ring[(next+before-size+i)%before];
                if(now-prev.ms<=10000)record[n++]=prev;
            }
        }
        const auto oldRevision=revision;
        if(active){
            if(n<record.size())record[n++]=row;
            if(start || end || (row.events&(Failure|Restored)))++revision;
            if(end)active=false;
        }
        ring[next]=row;next=(next+1)%before;size=std::min(size+1,before);last=now;
        return oldRevision!=revision;
    }
    std::string text(const std::string& session,const char* version,const char* build)const {
        std::ostringstream out;out.imbue(std::locale::classic());
        out<<"Kilroy's Dynamic Wind "<<version<<" / "<<build<<"\nSession "<<session
           <<"\nIncident "<<number<<" at "<<trigger<<" ms\n";
        for(auto p=reason;*p;++p)out<<(*p<128?char(*p):'?');
        out<<"\n"<<(active?"Capturing":"Capture complete")
           <<"\nEvent bits 1 storm, 2 character, 4 override, 8 fault, 16 verified recovery"
           <<"\nrelative_ms,events,mode,gate,field,mask,overrides,issue,bypass,applied_pct,target_pct,check,input,output,ratio,pair_request\n";
        for(unsigned i=0;i<n;++i){
            const auto& r=record[i];
            out<<int64_t(r.ms)-int64_t(trigger)<<','<<r.events<<','<<mode_name(r.mode)<<','
               <<gate_name(r.gate)<<','<<field_status_name(r.field)<<','<<r.mask<<',';
            if(r.known)out<<r.overrides;
            out<<','<<issue_name(r.issue)<<','<<r.bypass<<','<<r.applied<<','<<r.target<<','<<signal_name(r.signal)<<',';
            if(r.ratio>=0)out<<r.in<<','<<r.out<<','<<r.ratio<<','<<r.requested;
            else out<<",,,";
            out<<'\n';
        }
        return out.str();
    }
};
}
