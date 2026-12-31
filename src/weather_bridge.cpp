#include <windows.h>
#include <bsx/world.h>
#include <cmath>
#include <mutex>
#include <limits>
#include "weather_snapshot.hpp"
#include "travel_resume.hpp"
#include "version.h"
namespace {
const bsx_interface* host=nullptr;
using kilroy::Gate;
using kilroy::TravelNote;
using NoteFn=void (__cdecl*)(unsigned,unsigned,unsigned,unsigned);
kilroy::TravelGuard travel;
kilroy::TravelRetry travelRetry;
bool afterSubscribed=false;
using Publish4=void (__cdecl*)(unsigned,unsigned,unsigned,unsigned,float,ULONGLONG,Gate);
using Publish6=unsigned (__cdecl*)(unsigned,unsigned,unsigned,unsigned,float,ULONGLONG,Gate,
                                   unsigned,unsigned,kilroy::Proof,float);
using Publish5=unsigned (__cdecl*)(unsigned,unsigned,unsigned,unsigned,float,ULONGLONG,Gate,
                                   unsigned,unsigned,kilroy::Proof);
using Probe=Gate (__cdecl*)(kilroy::SwitchStability*,ULONGLONG,ULONGLONG,kilroy::SwitchReading*);
using Publish2=void (__cdecl*)(unsigned,unsigned,unsigned,unsigned);
using Publish3=void (__cdecl*)(unsigned,unsigned,unsigned,unsigned,float,ULONGLONG);
using Publish=void (__cdecl*)(unsigned,unsigned);
// FRAME and WORLD_READY run on the game thread. Unsubscribe drains other
// threads but a recursive callback can complete after its successor.
ULONGLONG last=0,epoch=0;
bool hasFrame=false,entered=false;
// LOAD_REQUEST and MOVIE may be on other threads. Never capture borrowed payloads.
kilroy::SwitchGuard signals;
std::mutex signalsLock;
kilroy::ProviderRecovery providerRecovery;
kilroy::OverrideEvidence overrideEvidence;
ULONGLONG loadAt=0; // protected by signalsLock
bool bsxOnlyPath=false; // frame thread, set by V5 after the core has identified the path
kilroy::SwitchStability stable; // FRAME thread only
constexpr uint32_t watches[]={BSX_EVENT_SAVE_LOAD,BSX_EVENT_TITLE_SCREEN,BSX_EVENT_LOAD_REQUEST,
                              BSX_EVENT_MOVIE,BSX_EVENT_MOVIE_AFTER};
unsigned subscribed=0;
void signal(uint32_t event,const void* payload,void*){
    std::lock_guard<std::mutex> lock(signalsLock);
    switch(event){
    case BSX_EVENT_SAVE_LOAD:{
        auto data=static_cast<const bsx_save_load_event*>(payload);
        if(!data || data->struct_size<sizeof(*data) || !(data->flags&BSX_EVENT_FLAG_REPLAYED)){
            signals.reset();travel.reset(TravelNote::Save);loadAt=0;
        }
        break;
    }
    case BSX_EVENT_LOAD_REQUEST:{
        loadAt=GetTickCount64();
        auto r=static_cast<const bsx_load_request_event*>(payload);
        const bool valid=r && r->struct_size>=sizeof(*r);
        travel.request(signals,valid,valid?r->requested_stage:255,valid?r->previous_stage:255,loadAt);
        signals.request(r && r->struct_size>=sizeof(*r) && r->requested_stage!=2 && r->requested_stage!=255);
        break;
    }
    case BSX_EVENT_LOAD_REQUEST_AFTER:{
        const auto* r=static_cast<const bsx_load_request_after_event*>(payload);
        const bool valid=r && r->struct_size>=sizeof(*r);
        travel.after(signals,valid,valid?r->requested_stage:255,valid?r->previous_stage:255,valid?r->current_stage:255);
        break;
    }
    case BSX_EVENT_MOVIE:case BSX_EVENT_MOVIE_AFTER:
        signals.movie(event==BSX_EVENT_MOVIE);
        travel.movie(GetTickCount64(),signals.movies!=0);break;
    default:signals.reset();travel.reset(TravelNote::Title);loadAt=0;break;
    }
}
void unwatch(){
    if(afterSubscribed){
        host->unsubscribe(host->self,BSX_EVENT_LOAD_REQUEST_AFTER,signal);
        afterSubscribed=false;
    }
    while(subscribed)host->unsubscribe(host->self,watches[--subscribed],signal);
}
void reset_reader(){
    {std::lock_guard<std::mutex> lock(signalsLock);signals.reset();travel={};loadAt=0;}
    stable={};providerRecovery={};overrideEvidence={};bsxOnlyPath=false;
    travelRetry={};++epoch;host=nullptr;entered=false;hasFrame=false;last=0;
}
struct Observation {
    kilroy::FieldReading field{0,2};
    bool known=false;
    unsigned overrides=0,providerMask=0;
    bool hasMask=false;
    kilroy::Evidence evidence;
    float cover=-1.f,providerCover=-1.f,precip=-1.f;
    bool controllerOff=false;
    ULONGLONG captured=0;
    const bsx_world_service_v1* provider=nullptr; // borrowed for this FRAME only
};
Observation observe(bool withController,ULONGLONG token){
    // V1 and V2 timestamp on receipt. Never renew a sample that expired
    // inside the service or mix a field with a different provider's count.
    const auto start=GetTickCount64();
    auto current=[&]{return token==epoch && GetTickCount64()-start<=1500;};
    auto service=[](){return static_cast<const bsx_world_service_v1*>(host->get_service(BSX_WORLD_SERVICE_V1));};
    const auto* world=service();
    if(!world || !current())return {};
    auto retained=[&]{return current() && service()==world && current();};
    Observation sample;
    sample.captured=start;sample.provider=world;
    sample.field=kilroy::observe_world(world);
    // A confirmed stop carries no weather or controller data to combine.
    // Keep it even if the provider retires as the getter returns, but never
    // allow an expired or superseded frame to stop a newer session.
    if(sample.field.state==0){
        if(sample.field.gate==Gate::NotReady && withController){
            // Provider retirement during a failed read must not invite recovery.
            try{if(!retained())sample.field.gate=Gate::Loading;}
            catch(...){sample.field.gate=Gate::Loading;}
        }
        return current()?sample:Observation{};
    }
    if(sample.field.state==2 || !retained())return {};
    if(withController && sample.field.state==1 && world->snapshot_weather){
        bsx_world_weather_v1 controller{};controller.struct_size=sizeof(controller);
        // A provider may populate only the common prefix without shortening
        // struct_size. Distinguish an untouched tail from explicit zero cover.
        controller.cloudiness=controller.precipitation=-1.f;
        // A prefix-only reply can advertise the controller yet leave its
        // count untouched. Only an explicit zero may admit dry tracking.
        constexpr auto untouched=(std::numeric_limits<decltype(controller.override_count)>::max)();
        controller.override_count=untouched;
        char error[128]{};
        const auto status=world->snapshot_weather(world->context,&controller,error,sizeof(error));
        if(status!=BSX_OK && kilroy::world_not_ready(error) && current()){
            Observation pause;pause.field={0,0,Gate::Loading};pause.controllerOff=true;return pause;
        }
        if(!retained())return {};
        sample.known=status==BSX_OK &&
            (!controller.struct_size || controller.struct_size>=offsetof(bsx_world_weather_v1,override_count)+sizeof(controller.override_count)) &&
            controller.has_weather_ctrl && controller.override_count!=untouched;
        if(sample.known)sample.overrides=controller.override_count;
        sample.hasMask=sample.known && controller.has_weather_ctrl==1 && controller.has_weather_mask==1 &&
            controller.struct_size>=offsetof(bsx_world_weather_v1,weather_mask)+sizeof(controller.weather_mask);
        if(sample.hasMask)sample.evidence.controller=controller.weather_mask;
        if(sample.hasMask && sample.field.mask==controller.weather_mask &&
           controller.struct_size>=offsetof(bsx_world_weather_v1,precipitation)+sizeof(controller.precipitation) &&
           std::isfinite(controller.precipitation) && controller.precipitation>=0.f && controller.precipitation<=1.f)
            sample.precip=controller.precipitation;
        if(sample.field.corroborationKey && sample.known && controller.has_weather_ctrl==1 &&
           controller.has_weather_mask==1 && !sample.overrides &&
           controller.struct_size>=offsetof(bsx_world_weather_v1,weather_mask)+sizeof(controller.weather_mask) &&
           (!sample.field.mask || sample.field.mask==controller.weather_mask))
            sample.providerMask=controller.weather_mask;
        // V3 uses the existing controller read. An absent or truncated tail
        // must not look like clear sky. A mask mismatch can occur mid-transition.
        if(sample.known && controller.struct_size>=offsetof(bsx_world_weather_v1,cloudiness)+sizeof(controller.cloudiness) &&
           std::isfinite(controller.cloudiness) && controller.cloudiness>=0.f && controller.cloudiness<=1.f){
            if(!controller.has_weather_mask || controller.weather_mask==sample.field.mask)
                sample.cover=controller.cloudiness;
            else if(sample.providerMask)sample.providerCover=controller.cloudiness;
        }
    }
    return sample;
}
void publish_weather(bool shuttingDown){
    const auto token=++epoch;
    // Either plugin can be unloaded first. Hold a reference only for this call.
    HMODULE core=nullptr;
    if(!GetModuleHandleExW(0,L"KilroyDynamicWind.asi",&core))return;
    const auto note=reinterpret_cast<NoteFn>(GetProcAddress(core,"KilroyTravelNoteV1"));
    const auto publish=reinterpret_cast<Publish>(GetProcAddress(core,"KilroyPublishWorldV1"));
    const auto publish2=reinterpret_cast<Publish2>(GetProcAddress(core,"KilroyPublishWorldV2"));
    const auto publish3=reinterpret_cast<Publish3>(GetProcAddress(core,"KilroyPublishWorldV3"));
    const auto publish4=reinterpret_cast<Publish4>(GetProcAddress(core,"KilroyPublishWorldV4"));
    const auto publish6=reinterpret_cast<Publish6>(GetProcAddress(core,"KilroyPublishWorldV6"));
    const auto publish5=reinterpret_cast<Publish5>(GetProcAddress(core,"KilroyPublishWorldV5"));
    const auto probe=reinterpret_cast<Probe>(GetProcAddress(core,"KilroySwitchSampleV1"));
    if(publish||publish2||publish3||publish4||publish5){
        kilroy::SwitchGuard before;
        ULONGLONG request=0;
        bool retry=false,withoutAfter=false;
        unsigned readyEvents=0,rejoins=0,hits=0;
        TravelNote why=TravelNote::Waiting,barrier=TravelNote::Waiting;
        {std::lock_guard<std::mutex> lock(signalsLock);
            before=signals;request=loadAt;barrier=travel.barrier;
            retry=travel.mayInspect(signals);withoutAfter=retry && travel.fallback;
        }
        const bool travelling=publish5 && bsxOnlyPath && request && entered && !shuttingDown;
        Observation sample;
        // BSX-only travel: avoid both getters during the initial load. READY
        // clears the fence immediately. A timeout permits a read, never play.
        const bool closedWorld=publish5 && bsxOnlyPath && entered && before.closed && !retry && !shuttingDown;
        const bool retryWait=travelRetry.waiting(before.generation,GetTickCount64(),travelling && !closedWorld);
        const bool fenced=retryWait || closedWorld || (travelling && GetTickCount64()-request<(withoutAfter?4000u:2000u));
        if(fenced){
            sample.field={0,0,Gate::Loading};
        }else if(!shuttingDown && entered){
            // Do not let a C++ exception in a borrowed provider escape the
            // FRAME callback or skip the core release. Retry at normal cadence.
            try{sample=observe(publish5 || publish4 || publish3 || publish2,token);}
            catch(...){sample={};}
            if(token==epoch && travelling)
                travelRetry.observed(GetTickCount64(),sample.field.state==2 ||
                    sample.field.gate==Gate::NotReady || sample.controllerOff);
        }
        // A missing provider, valid cutscene or closed title/save must never
        // be promoted to play just because a timeout has elapsed.
        if(token==epoch && (publish4 || publish5)){
            why=!entered || shuttingDown?TravelNote::Waiting:
                closedWorld?(barrier==TravelNote::Request?TravelNote::AwaitReady:barrier):
                fenced?TravelNote::Request:sample.controllerOff?TravelNote::ControllerOff:
                kilroy::observed_travel(sample.field.gate,sample.field.state);
            if(travelling && (sample.field.gate==Gate::NotReady || sample.field.state==2))
                sample.field={0,0,Gate::Loading};
            const bool gap=sample.field.gate==Gate::NotReady;
            const auto now=GetTickCount64();
            if(gap && probe && sample.captured && now-sample.captured<=250){
                sample.field.gate=before.qualify(subscribed==sizeof(watches)/sizeof(*watches));
                if(sample.field.gate==Gate::Change){
                    kilroy::SwitchReading r{};
                    auto attempt=stable;
                    bool same;
                    {std::lock_guard<std::mutex> lock(signalsLock);same=before.generation==signals.generation;}
                    Gate g=same?probe(&attempt,now,before.generation,&r):Gate::Changing;
                    // A provider can retire while the alternate actor is sampled.
                    // Recheck before publishing or carrying stability to the next frame.
                    if(token==epoch){
                        try{
                            if(host->get_service(BSX_WORLD_SERVICE_V1)!=sample.provider){
                                g=Gate::Loading;attempt={};
                            }
                        }catch(...){g=Gate::Loading;attempt={};}
                    }
                    if(token==epoch){
                        if(GetTickCount64()-sample.captured>250){g=Gate::Changing;attempt={};}
                        stable=attempt;
                        sample.field.gate=g;
                        if(g==Gate::Recovered || g==Gate::NoField){
                            sample.field={r.mask,1,g};
                            sample.known=r.known!=0;sample.overrides=r.overrides;sample.cover=r.cover;
                        }
                    }
                }else stable={};
            }else stable={};
            if(token==epoch){
                std::lock_guard<std::mutex> lock(signalsLock);
                // Reconcile a stale movie-open bracket or a cancelled selector.
                // Never query a hard-closed title/save or accept a timer as proof.
                const auto checkAt=GetTickCount64();
                const bool recover=publish5 && bsxOnlyPath && entered && !shuttingDown &&
                    subscribed==sizeof(watches)/sizeof(*watches) && before.generation==signals.generation;
                const bool guardMovie=recover && travel.staleMovie(signals,checkAt);
                const bool cancelled=recover && retry && travel.mayInspect(signals);
                if(guardMovie || cancelled){
                    const auto& f=sample.field;
                    const bool live=!fenced && f.state==1 && f.gate==Gate::Normal && f.present==1 &&
                        sample.known && sample.hasMask && sample.provider && travel.matches(f.corroborationKey);
                    if(travel.proof.confirm(signals.generation,sample.captured,checkAt,f.corroborationKey,
                                            f.mask,sample.evidence.controller,sample.overrides,live)){
                        travel.joined(signals);loadAt=0;before=signals;
                        stable={};overrideEvidence={};providerRecovery={};
                        why=TravelNote::Rejoined;
                    }else if(f.state==1){
                        why=TravelNote::Checking;sample={{0,0,Gate::Loading}};
                    }
                }else travel.proof.clear();
                if(recover && signals.movies && sample.field.state==1){
                    why=TravelNote::Movie;sample={{0,0,Gate::Movie}};
                }
                if(before.generation!=signals.generation)why=TravelNote::Changed;
                readyEvents=travel.readyEvents;rejoins=travel.rejoins;hits=travel.proof.count;
                // Train on fresh controller evidence during agreement too.
                // Never replace an explicit player field or replay a prior mask.
                const bool eligible=!shuttingDown && entered && !signals.closed && !signals.movies &&
                    before.generation==signals.generation && subscribed==sizeof(watches)/sizeof(*watches) &&
                    sample.field.state==1 && sample.field.gate==Gate::Normal &&
                    sample.captured && GetTickCount64()-sample.captured<=250;
                travel.remember(signals,sample.captured,sample.field.corroborationKey,
                    eligible && recover && sample.provider && sample.field.present==1 && sample.field.mask &&
                    sample.hasMask && sample.known && sample.overrides<=1 &&
                    sample.field.mask==sample.evidence.controller);
                auto& proof=sample.evidence;
                proof.player=sample.field.mask;
                proof.state=overrideEvidence.read(eligible && publish5,before.generation,sample.captured,
                    sample.field,sample.known,sample.overrides,proof.controller,sample.hasMask);
                const bool corroborate=eligible && sample.providerMask;
                if(!corroborate)providerRecovery={};
                else if(providerRecovery.confirm(before.generation,sample.captured,
                         sample.field.corroborationKey,sample.providerMask) && !sample.field.mask){
                    sample.field.mask=sample.providerMask;
                    sample.cover=sample.providerCover;
                    sample.field.gate=Gate::ProviderField;
                    proof.state=kilroy::Proof::ClearBackup;
                }
                if(before.generation!=signals.generation){
                    const bool loading=publish5 && bsxOnlyPath && (loadAt || signals.closed);
                    sample={{0,0,loading?Gate::Loading:Gate::Changing}};stable={};
                }else if(sample.field.state==2){
                    // Do not manufacture a player sample, weather or a switch.
                    // Retain V1-V3 semantics. Revoke the witness on every load.
                    const bool watched=entered && subscribed==sizeof(watches)/sizeof(*watches);
                    const bool armed=watched && !shuttingDown && !signals.closed && !signals.movies &&
                        signals.readyForService;
                    sample.field.gate=armed?Gate::ReadyGap:watched?Gate::Loading:Gate::Service;
                }else if(!sample.field.state){
                    signals.readyForService=false;
                }else if(!gap && sample.field.state==1 && !signals.closed){
                    if(eligible)loadAt=0;
                    signals.playable();
                }
            }
        }
        // Dropping a superseded frame preserves a newer pause or unload.
        if(token==epoch){
            if(note)note(static_cast<unsigned>(why),readyEvents,rejoins,hits);
            if(publish6 && publish5)bsxOnlyPath=publish6(sample.field.mask,sample.field.state,sample.known?1u:0u,
                sample.overrides,sample.cover,sample.captured,sample.field.gate,
                sample.evidence.player,sample.evidence.controller,sample.evidence.state,sample.precip)==1;
            else if(publish5)bsxOnlyPath=publish5(sample.field.mask,sample.field.state,sample.known?1u:0u,
                sample.overrides,sample.cover,sample.captured,sample.field.gate,
                sample.evidence.player,sample.evidence.controller,sample.evidence.state)==1;
            else if(publish4)publish4(sample.field.mask,sample.field.state,sample.known?1u:0u,sample.overrides,
                sample.cover,sample.captured,sample.field.gate);
            else if(publish3)publish3(sample.field.mask,sample.field.state,sample.known?1u:0u,sample.overrides,sample.cover,sample.captured);
            else if(publish2)publish2(sample.field.mask,sample.field.state,sample.known?1u:0u,sample.overrides);
            else publish(sample.field.mask,sample.field.state);
        }
    }
    FreeLibrary(core);
}
void world_ready(uint32_t,const void*,void*){
    // WORLD_READY precedes FRAME. Repeated deliveries must not defeat the
    // four Hz limit. No service getter runs until an actual readiness event.
    travelRetry={};++epoch;entered=true;stable={};providerRecovery={};overrideEvidence={};
    std::lock_guard<std::mutex> lock(signalsLock);signals.ready();loadAt=0;
    travel.ready(GetTickCount64(),signals.movies!=0);
}

void frame(uint32_t,const void*,void*){
    const auto now=GetTickCount64();
    if(!host || (hasFrame && now-last<250))return;
    if(hasFrame && now-last>1500){
        // Discard stale corroboration on the first returning FRAME. Preserve
        // every load barrier. Reacquire the provider via observe() below.
        stable={};providerRecovery={};overrideEvidence={};travelRetry={};
        std::lock_guard<std::mutex> lock(signalsLock);
        travel.proof.clear();
    }
    hasFrame=true;last=now;
    publish_weather(false);
}
const bsx_plugin_info info={sizeof(bsx_plugin_info),BSX_API_VERSION,"Kilroy Wind Weather Reader",KILROY_VERSION,"Kilroy",nullptr,0,nullptr,nullptr,0,3};
}
extern "C" BSX_EXPORT const bsx_plugin_info* bsx_plugin_query(){return &info;}
extern "C" BSX_EXPORT int bsx_plugin_load(const bsx_interface* api){
    if(host || !api || api->struct_size<offsetof(bsx_interface,get_service)+sizeof(api->get_service)||api->api_version<3||!api->subscribe||!api->unsubscribe||!api->get_service)return 0;
    host=api;
    // This event is never replayed. Arm it before the recurring frame handler.
    if(api->subscribe(api->self,BSX_EVENT_WORLD_READY,world_ready,nullptr)!=BSX_OK){reset_reader();return 0;}
    if(api->subscribe(api->self,BSX_EVENT_FRAME,frame,nullptr)!=BSX_OK){
        api->unsubscribe(api->self,BSX_EVENT_WORLD_READY,world_ready);
        reset_reader();return 0;
    }
    for(auto id:watches){
        if(api->subscribe(api->self,id,signal,nullptr)!=BSX_OK){unwatch();break;}
        ++subscribed;
    }
    if(subscribed==sizeof(watches)/sizeof(*watches)){
        const auto result=api->subscribe(api->self,BSX_EVENT_LOAD_REQUEST_AFTER,signal,nullptr);
        afterSubscribed=result==BSX_OK;
        std::lock_guard<std::mutex> lock(signalsLock);
        travel.afterUnavailable=result==BSX_E_UNAVAILABLE;
    }
    return 1;
}
extern "C" BSX_EXPORT void bsx_plugin_unload(){
    if(!host)return;
    host->unsubscribe(host->self,BSX_EVENT_FRAME,frame);
    host->unsubscribe(host->self,BSX_EVENT_WORLD_READY,world_ready);
    unwatch();
    publish_weather(true);
    reset_reader();
}
