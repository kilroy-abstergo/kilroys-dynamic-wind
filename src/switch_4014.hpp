#pragma once
#include "switch_state.hpp"
#include <cdal/cdal.h>
#include <cdal/ids.hpp>
#include <atomic>
#include <algorithm>
#include <string>
#include <cmath>
#include <cstring>
namespace kilroy::handoff {
// Optional FRAME-only reader. Fixed member contracts are exclusive to 4014.
// Resolve all callable addresses through the exact CDAL database, once.
using Ptr=uintptr_t;
namespace ids=cdal::ids;
struct Layout {
    Ptr world=0,completion=0,userTable=0,lookup=0,drop=0,field=0;
    Ptr stage=0,dropStage=0,readLock=0,scene=0,uiRoot=0;
    Ptr manager=0,local=0,controlled=0,components=0,status=0,sync=0;
    Ptr key=0,dead=0,done=0,blocked=0,owner=0;
};
inline bool matched(){
    const char* name=cdal_build_name();
    constexpr auto bits=CDAL_BUILD_HAS_VALUES|CDAL_BUILD_BSX_CHECKED;
    return name && std::strcmp(name,"1.0.0.4014")==0 && cdal_build_matched() && (cdal_build_flags() & bits)==bits;
}
template<class Get> bool resolve(Layout& v,Get get){
    auto data=[&](unsigned id,Ptr& p){return get(id,CDAL_KIND_DATA,p);};
    auto fn=[&](unsigned id,Ptr& p){return get(id,CDAL_KIND_FUNCTION,p);};
    auto off=[&](unsigned id,Ptr& p,Ptr expected){return get(id,CDAL_KIND_OFFSET,p)&&p==expected;};
    return data(ids::WorldSystem::sInstance,v.world) &&
        data(ids::LoadingManager::CompletionProperty,v.completion) &&
        get(ids::pa::ClientUserActor::vftable,CDAL_KIND_VTABLE,v.userTable) &&
        off(ids::WorldSystem::ActorManager,v.manager,0x30) &&
        off(ids::ClientActorManager::ControlledActor,v.local,0x50) &&
        off(ids::ClientUserActor::ControlledActorOffset,v.controlled,0xd8) &&
        off(ids::Actor::Components,v.components,0x68) &&
        off(ids::ActorComponents::Status,v.status,0x20) &&
        off(ids::ActorComponents::TransformSync,v.sync,0x1a0) &&
        off(ids::ClientTransformSyncActorComponent::Owner,v.owner,8) &&
        off(ids::Actor::Key,v.key,0x60) &&
        off(ids::CommonStatusActorComponent::DeadFlag,v.dead,0x293) &&
        off(ids::LoadingManager::CompletionPropertyValue,v.done,0x38) &&
        off(ids::ClientInputActorComponent::BlockFlags,v.blocked,0x178) &&
        fn(ids::ClientActorManager::FindActorScope,v.lookup) &&
        fn(ids::ClientActorScope::Release,v.drop) &&
        fn(ids::ActorWeather::GetStateMask,v.field) &&
        fn(ids::Actor::CallTransformSyncSlot40,v.stage) &&
        fn(ids::ClientTransformSyncActorComponent::StageRef_Release,v.dropStage) &&
        fn(ids::ReadLockScope::Acquire,v.readLock) &&
        fn(ids::ClientSequencerStageManager::GetCutsceneHandle,v.scene);
}
inline bool stored(unsigned id,cdal_kind kind,Ptr& p){
    cdal_entry_info e{};e.struct_size=sizeof e;
    if(!cdal_build_supports(id,0) || cdal_lookup(id,&e)!=CDAL_OK || !e.ok || e.kind!=kind ||
        (e.status!=CDAL_STATUS_RESOLVED && e.status!=CDAL_STATUS_VERIFIED))return false;
    p=kind==CDAL_KIND_OFFSET?e.value:e.address;
    return p!=0;
}
inline Layout layout;
inline std::atomic<bool> available{false},fault{false};
inline void prepare(const std::string& game){
    Layout v{};
    if(game!="1.0.0.4014" || !matched() || !resolve(v,stored))return;
    if(!stored(ids::UiPhaseManager::OwnerRoot,CDAL_KIND_DATA,v.uiRoot))v.uiRoot=0;
    if(!matched())return;
    layout=v;
    available.store(true,std::memory_order_release);
}
inline bool valid(Ptr a){return a>=65536 && a<0x00007fffffff0000ull && !(a&7);}
template<class T> inline T read(Ptr a){return *reinterpret_cast<const volatile T*>(a);}
inline Ptr child(Ptr base,Ptr off=0){
    if(!valid(base))return 0;
    const auto p=read<Ptr>(base+off);
    return valid(p)?p:0;
}
struct Pair {Ptr manager=0,actor=0;uint32_t active=0,base=0;};
inline Gate inspect(const Layout& v,Pair& p){
    if(read<uint8_t>(v.completion+v.done)!=1)return Gate::Loading;
    p.manager=child(child(v.world),v.manager);
    const Ptr user=child(p.manager,0x58),local=child(p.manager,v.local);
    if(!user || child(user)!=v.userTable || !local)return Gate::Guarded;
    p.actor=child(user,v.controlled);
    if(!p.actor || p.actor==local)return Gate::SameActor;
    p.active=read<uint32_t>(p.actor+v.key);
    p.base=read<uint32_t>(local+v.key);
    if(!p.active || !p.base || p.active==p.base || p.active==UINT32_MAX || p.base==UINT32_MAX)return Gate::SameActor;
    const Ptr table=child(p.actor,v.components),status=child(table,v.status);
    const Ptr sync=child(table,v.sync),input=child(table,0x1b0),play=child(table,0x1c0);
    if(!status || !sync || child(sync,v.owner)!=p.actor || !input || child(input,8)!=p.actor || !play)return Gate::Guarded;
    if(read<uint8_t>(status+v.dead))return Gate::Dead;
    if(read<uint8_t>(input+v.blocked))return Gate::Controls;
    const auto n=read<uint32_t>(play+0x28);
    if(n>128)return Gate::Guarded;
    if(n){
        const Ptr list=child(play,0x20);
        if(!list)return Gate::Guarded;
        for(unsigned i=0;i<n;++i){
            const auto why=read<uint8_t>(list+4*i);
            if(why==4 || why==11)return Gate::Loading;
        }
    }
    return Gate::Change;
}
inline void release(Ptr op,Ptr* scope){reinterpret_cast<void(*)(Ptr*)>(op)(scope);}
// Take temporary scopes only during the FRAME callback. The stage owner
// supplies the current scene handle. Unknown state keeps vanilla wind.
inline Gate scene_state(const Layout& v,Ptr actor){
    Ptr ref[6]{};
    reinterpret_cast<void*(*)(Ptr,Ptr*)>(v.stage)(actor,ref);
    Gate result=Gate::Guarded;
    __try{
        if(!(ref[2]&255) || !valid(ref[1]))__leave;
        const auto slot=child(child(ref[1]),9*sizeof(Ptr));
        if(!slot)__leave;
        const auto sequencer=reinterpret_cast<Ptr(*)(Ptr)>(slot)(ref[1]);
        const auto lock=child(sequencer,8);
        if(!lock || child(child(sequencer),11*sizeof(Ptr))!=v.scene)__leave;
        const auto unlock=child(child(lock),4*sizeof(Ptr));
        if(!unlock)__leave;
        Ptr hold[2]{};
        reinterpret_cast<void*(*)(Ptr*,Ptr)>(v.readLock)(hold,lock);
        __try{
            if(hold[0]!=lock)__leave;
            uint64_t h=UINT64_MAX;
            reinterpret_cast<uint64_t*(*)(Ptr,uint64_t*)>(v.scene)(sequencer,&h);
            result=(h&0x1fffffffu)?Gate::Cutscene:Gate::Change;
        }__finally{
            if(hold[0])reinterpret_cast<void(*)(Ptr,uint8_t)>(unlock)(hold[0],1);
        }
    }__finally{release(v.dropStage,ref);}
    return result;
}
inline void controller(const Layout& v,SwitchReading& s){
    const auto ctrl=child(child(v.uiRoot),0x70);
    if(!ctrl)return;
    const auto n=read<uint32_t>(ctrl+0x88);
    if(n>256)return;
    s.known=1;s.overrides=n;
    if(n)return;
    const Ptr from=child(ctrl,0x90),to=child(ctrl,0x98);
    if(!from || !to)return;
    const float t=read<float>(ctrl+0xa8),a=read<float>(from+0x18),b=read<float>(to+0x18);
    if(std::isfinite(t) && a>=0 && a<=1 && b>=0 && b<=1)
        s.cover=a+(b-a)*std::clamp(t,0.f,1.f);
}
inline Gate read_field(const Layout& v,const Pair& p,SwitchReading& s){
    Ptr scope[4]{};
    reinterpret_cast<void*(*)(Ptr,Ptr*,uint32_t)>(v.lookup)(p.manager,scope,p.active);
    Gate g=Gate::Guarded;
    __try{
        if(!(scope[2]&255) || scope[1]!=p.actor || read<uint32_t>(p.actor+v.key)!=p.active)__leave;
        g=scene_state(v,p.actor);
        if(g!=Gate::Change)__leave;
        uint8_t unused=0;
        reinterpret_cast<void(*)(Ptr,uint32_t*,uint8_t*)>(v.field)(p.actor,&s.mask,&unused);
        g=(s.mask && !(s.mask&~127u))?Gate::Recovered:Gate::NoField;
    }__finally{release(v.drop,scope);}
    return g;
}
inline Gate poll(const Layout& v,SwitchStability& chain,uint64_t now,uint64_t token,uint64_t hits,SwitchReading& out){
    Pair first{},end{};
    auto g=inspect(v,first);
    if(g!=Gate::Change){chain={};return g;}
    g=chain.confirm(now,token,first.active,first.base,hits);
    if(g!=Gate::Change)return g;
    SwitchReading sample{};
    g=read_field(v,first,sample);
    // A valid playing character with no weather can still use F10 and
    // Manual. Adaptive must fall back to native just like a blank BSX mask.
    if(g!=Gate::Recovered && g!=Gate::NoField){chain={};return g;}
    const auto weatherGate=g;
    if(g==Gate::NoField)sample.mask=0;
    controller(v,sample);
    g=inspect(v,end);
    if(g!=Gate::Change || first.manager!=end.manager || first.actor!=end.actor ||
       first.active!=end.active || first.base!=end.base){
        chain={};return g==Gate::Change?Gate::Changing:g;
    }
    out=sample;return weatherGate;
}
inline Gate probe(SwitchStability& chain,uint64_t now,uint64_t token,uint64_t hits,SwitchReading& sample){
    if(fault.load()){chain={};return Gate::Fault;}
    if(!available.load(std::memory_order_acquire) || !matched()){chain={};return Gate::Unsupported;}
    __try{
        auto g=poll(layout,chain,now,token,hits,sample);
        if(!matched()){chain={};return Gate::Unsupported;}
        return g;
    }__except(EXCEPTION_EXECUTE_HANDLER){
        chain={};fault.store(true);return Gate::Fault;
    }
}
}
