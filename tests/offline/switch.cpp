// Standalone FRAME replay. Synthetic local objects only. No game, DLL loading or real input.
#include <windows.h>
#include <bsx/world.h>
#include <iostream>
#include <cstring>
#include "wind_input.hpp"
#include "switch_4014.hpp"
#include "smart_adaptive.hpp"
using namespace kilroy;
using namespace kilroy::handoff;
#define REQUIRE(b) do{if(!(b)){std::cerr<<"FAIL "<<__LINE__<<" " #b "\n";std::exit(1);}}while(0)
namespace mock {
struct alignas(16) Object{
    unsigned char data[800]{};
    Ptr ptr(){return reinterpret_cast<Ptr>(data);}
    template<class T> void put(unsigned offset,T x){std::memcpy(data+offset,&x,sizeof x);}
    void link(unsigned offset,Object& x){put(offset,x.ptr());}
};
Object root,world,manager,user,primary,a,b,components,status,input,play,transform,completion,vt,
    stage,stageTable,scene,sceneTable,mutexObj,lockTable,ui,uiRoot,ctrl,cloudA,cloudB,reasons;
uint64_t clockMs=10000,hits=100,handle=0;
uint32_t weather=32;
unsigned actorRefs=0,stageRefs=0,locks=0,probes=0,delivered=0;
bool retireDuring=false,replaced=false,closed=false,missing=false,swapDuring=false,badScope=false,wrongStage=false,providerSwap=false;
bsx_event_fn listeners[32]{};
bsx_world_service_v1 service{},other{};
bsx_world_player_state_v1 playerData{};
WeatherMailbox mailbox;
Layout v;
InputContinuity keys;Front front;WindSettings settings;

uint32_t denied=0;
void event(uint32_t kind,const void* payload=nullptr){if(listeners[kind])listeners[kind](kind,payload,nullptr);}
void load(unsigned stageNum=1){bsx_load_request_event r{};r.struct_size=sizeof r;r.requested_stage=uint8_t(stageNum);event(BSX_EVENT_LOAD_REQUEST,&r);closed=true;}
void resume(){closed=false;event(BSX_EVENT_WORLD_READY);}
void* acquireActor(Ptr m,Ptr* scope,uint32_t k){
    REQUIRE(m==manager.ptr() && (k==201 || k==301));++actorRefs;
    scope[1]=k==201?a.ptr():b.ptr();scope[2]=badScope?0:1;return scope;
}
void dropActor(Ptr*){REQUIRE(actorRefs==1 && stageRefs==0);--actorRefs;}
void* stageOf(Ptr,Ptr* ref){++stageRefs;ref[1]=stage.ptr();ref[2]=!wrongStage;return ref;}
void releaseStage(Ptr*){REQUIRE(stageRefs==1 && !locks);--stageRefs;}
Ptr getScene(Ptr){return scene.ptr();}
void* acquireLock(Ptr* lease,Ptr lock){++locks;lease[0]=lock;return lease;}
void releaseLock(Ptr lock,uint8_t shared){REQUIRE(lock==mutexObj.ptr() && locks==1 && shared);--locks;}
uint64_t* sceneHandle(Ptr,uint64_t* out){REQUIRE(locks==1);*out=handle;return out;}
void readWeather(Ptr actor,uint32_t* out,uint8_t*){
    REQUIRE(actorRefs && !locks && !stageRefs && !handle && (actor==a.ptr()||actor==b.ptr()));
    *out=weather;
    if(swapDuring){user.link(0xd8,b);input.link(8,b);transform.link(8,b);}
    if(retireDuring)providerSwap=missing=true;
    if(replaced)event(BSX_EVENT_TITLE_SCREEN);
}
void fixture(){
    root.link(0,world);world.link(0x30,manager);manager.link(0x50,primary);manager.link(0x58,user);
    user.link(0,vt);user.link(0xd8,primary);primary.put(0x60,101u);a.put(0x60,201u);b.put(0x60,301u);
    a.link(0x68,components);b.link(0x68,components);components.link(0x20,status);
    components.link(0x1a0,transform);components.link(0x1b0,input);components.link(0x1c0,play);
    play.link(0x20,reasons);completion.put(0x38,1u);
    stage.link(0,stageTable);stageTable.put(72,Ptr(getScene));scene.link(0,sceneTable);sceneTable.put(88,Ptr(sceneHandle));
    scene.link(8,mutexObj);mutexObj.link(0,lockTable);lockTable.put(32,Ptr(releaseLock));
    ui.link(0,uiRoot);uiRoot.link(0x70,ctrl);ctrl.link(0x90,cloudA);ctrl.link(0x98,cloudB);
    ctrl.put(0xa8,.5f);cloudA.put(0x18,.25f);cloudB.put(0x18,.75f);
    v={root.ptr(),completion.ptr(),vt.ptr(),Ptr(acquireActor),Ptr(dropActor),Ptr(readWeather),
       Ptr(stageOf),Ptr(releaseStage),Ptr(acquireLock),Ptr(sceneHandle),ui.ptr(),
       0x30,0x50,0xd8,0x68,0x20,0x1a0,0x60,0x293,0x38,0x178,8};
}
void selectActor(Object& who){
    user.link(0xd8,who);input.link(8,who);transform.link(8,who);
}
bool bsxOnly=false;
bool v5=false;
unsigned playerReads=0;
unsigned receive5(unsigned mask,unsigned state,unsigned known,unsigned overrides,float cover,
                  ULONGLONG stamp,Gate gate,unsigned player,unsigned ctl,Proof proof){
    ++delivered;
    auto msg=sky_message(clockMs,mask,state,known,overrides,cover,stamp);
    msg.gate=gate;
    if(msg.captured && state==1)msg.evidence={player,ctl,proof};
    mailbox.put(msg);return bsxOnly?1:0;
}
Gate sensor(SwitchStability* c,ULONGLONG now,ULONGLONG token,SwitchReading* r){
    if(bsxOnly){*c={};return Gate::Unsupported;}
    ++probes;return poll(v,*c,now,token,hits,*r);
}
void receive(unsigned mask,unsigned state,unsigned known,unsigned overrides,float cover,ULONGLONG stamp,Gate gate){
    ++delivered;
    auto msg=sky_message(clockMs,mask,state,known,overrides,cover,stamp);
    msg.gate=gate;mailbox.put(msg);
}
FARPROC sym(HMODULE,const char* name){
    if(v5 && !strcmp(name,"KilroyPublishWorldV5"))return reinterpret_cast<FARPROC>(receive5);
    if(!strcmp(name,"KilroySwitchSampleV1"))return reinterpret_cast<FARPROC>(sensor);
    if(!strcmp(name,"KilroyPublishWorldV4"))return reinterpret_cast<FARPROC>(receive);
    return nullptr;
}
bsx_result player(void*,bsx_world_player_state_v1* p,char* err,size_t len){
    ++playerReads;
    if(missing)return BSX_E_UNAVAILABLE;
    if(providerSwap)missing=true;
    if(closed){REQUIRE(len>=19);std::memcpy(err,"world is not ready",19);return BSX_E_UNAVAILABLE;}
    *p=playerData;return BSX_OK;
}
bsx_result listen(bsx_plugin*,uint32_t id,bsx_event_fn fn,void*){
    if(id==denied)return BSX_E_UNAVAILABLE;
    REQUIRE(id<32 && !listeners[id]); listeners[id]=fn;return BSX_OK;
}
bsx_result unlisten(bsx_plugin*,uint32_t id,bsx_event_fn fn){
    REQUIRE(listeners[id]==fn);listeners[id]=nullptr;return BSX_OK;
}
bsx_interface api{};
void configure(){
    service.struct_size=sizeof service;service.api_version=1;service.snapshot_player_state=player;
    api.struct_size=sizeof api;api.api_version=3;api.subscribe=listen;api.unsubscribe=unlisten;
    api.get_service=[](const char*)->void*{return providerSwap && missing?&other:&service;};
    playerData.struct_size=sizeof playerData;playerData.world_ready=1;
    playerData.has_weather_mask=1;playerData.weather_mask=32;
}
}
#define GetModuleHandleExW(flags,name,out) ((*(out)=HMODULE(1)),TRUE)
#define GetProcAddress mock::sym
#define GetTickCount64() mock::clockMs
#define FreeLibrary(x) ((void)(x))
#include "../../src/weather_bridge.cpp"
#undef FreeLibrary
#undef GetTickCount64
#undef GetProcAddress
#undef GetModuleHandleExW
namespace mock {
bool inputOK=false;
Response command{};
void step(Gate expected,bool advance=true){
    if(advance)++hits;
    clockMs+=250;
    const auto n=delivered;
    event(BSX_EVENT_FRAME);
    REQUIRE(delivered==n+1 && !actorRefs && !stageRefs && !locks);
    auto msg=mailbox.get();
    if(msg.gate!=expected)std::cerr<<"got "<<gate_name(msg.gate)<<" expected "<<gate_name(expected)<<" at "<<clockMs<<"\n";
    REQUIRE(msg.gate==expected);
    inputOK=keys.ready(msg,clockMs);
    command=front.resolve(settings,true,msg,clockMs);
    if(expected!=Gate::ProviderField && expected!=Gate::Recovered && expected!=Gate::Normal && expected!=Gate::Service && expected!=Gate::NoField){
        REQUIRE(command.bypass && command.target==1.f && !inputOK);
    }
}
void settle(){step(Gate::Settling);step(Gate::Settling);step(Gate::Recovered);}
void replay(){
    fixture();configure();REQUIRE(bsx_plugin_load(&api));
    step(Gate::Service);resume();step(Gate::Normal);REQUIRE(inputOK);
    bsx_save_load_event late{};late.struct_size=sizeof late;late.flags=BSX_EVENT_FLAG_REPLAYED;
    event(BSX_EVENT_SAVE_LOAD,&late);
    load();step(Gate::SameActor);
    selectActor(a);
    completion.put(0x38,0u);
    for(int i=0;i<240;++i)step(Gate::Loading);
    completion.put(0x38,1u);
    providerSwap=true;step(Gate::Loading);providerSwap=missing=false;
    step(Gate::Settling);step(Gate::NoActivity,false);step(Gate::Settling);step(Gate::Recovered);
    REQUIRE(inputOK && command.target==.15f && !command.bypass && mailbox.get().cover==.5f);
    retireDuring=true;step(Gate::Loading);REQUIRE(!mailbox.get().mask);
    retireDuring=providerSwap=missing=false;settle();
    auto bindings=default_bindings();HeldKeys held{},physical{};KeyLatches latch{};
    physical[VK_F10]=true;
    REQUIRE(sample_actions(bindings,latch,held,physical,0,0,inputOK,clockMs)[Panel]);
    weather=65;step(Gate::Recovered);REQUIRE(command.target==1.f);
    weather=32;load();selectActor(b);step(Gate::Settling);
    REQUIRE(!sample_actions(bindings,latch,held,physical,0,0,inputOK,clockMs)[Panel]);
    step(Gate::Settling);step(Gate::Recovered);
    REQUIRE(inputOK && !sample_actions(bindings,latch,held,physical,0,0,true,clockMs)[Panel]);
    physical[VK_F10]=false;sample_actions(bindings,latch,held,physical,0,0,true,clockMs);
    physical[VK_F10]=true;REQUIRE(sample_actions(bindings,latch,held,physical,0,0,true,clockMs)[Panel]);
    handle=1;step(Gate::Cutscene);handle=0;settle();
    input.put(0x178,1u);step(Gate::Controls);input.put(0x178,0u);settle();
    status.put(0x293,1u);step(Gate::Dead);status.put(0x293,0u);settle();
    play.put(0x28,1u);reasons.put(0,11u);step(Gate::Loading);play.put(0x28,0u);settle();
    weather=128;step(Gate::NoField);REQUIRE(inputOK && command.bypass && !mailbox.get().mask);
    settings.mode=Mode::Manual;step(Gate::NoField);REQUIRE(inputOK && !command.bypass && command.target==settings.manual);
    settings.mode=Mode::Adaptive;weather=32;step(Gate::Recovered);
    badScope=true;step(Gate::Guarded);badScope=false;settle();
    wrongStage=true;step(Gate::Guarded);wrongStage=false;settle();
    event(BSX_EVENT_MOVIE);step(Gate::Movie);event(BSX_EVENT_MOVIE_AFTER);settle();
    settings.curve.cooperate=1;ctrl.put(0x88,1u);step(Gate::Recovered);REQUIRE(command.bypass);
    ctrl.put(0x88,0u);step(Gate::Recovered);REQUIRE(!command.bypass);
    selectActor(a);settle();swapDuring=true;step(Gate::Changing);swapDuring=false;
    selectActor(b);settle();input.link(8,a);step(Gate::Guarded);selectActor(b);settle();replaced=true;step(Gate::Changing);replaced=false;step(Gate::Closed);
    load();step(Gate::Closed);selectActor(primary);resume();step(Gate::Normal);
    selectActor(a);load();event(BSX_EVENT_SAVE_LOAD);load();step(Gate::Closed);
    resume();step(Gate::Normal);
    playerData.in_movie=1;step(Gate::Movie);playerData.in_movie=0;
    playerData.has_cutscene=playerData.in_cutscene=1;step(Gate::Cutscene);playerData.in_cutscene=0;
    playerData.has_controlled_dead=playerData.controlled_dead=1;step(Gate::Dead);playerData.controlled_dead=0;
    step(Gate::Normal);
    // A repeated READY can race a still-blocked non-save character handoff.
    selectActor(a);load();event(BSX_EVENT_WORLD_READY);event(BSX_EVENT_WORLD_READY);settle();
    REQUIRE(inputOK && !command.bypass);
    selectActor(primary);resume();step(Gate::Normal);
    closed=true;step(Gate::NotReady);resume();step(Gate::Normal);
    selectActor(a);load();event(BSX_EVENT_SAVE_LOAD);event(BSX_EVENT_WORLD_READY);
    step(Gate::NotReady);selectActor(primary);resume();step(Gate::Normal);
    for(int i=0;i<10000;++i){
        selectActor(a);load();if(i%3==0)event(BSX_EVENT_WORLD_READY);settle();
        selectActor(b);load();if(i%7==0)event(BSX_EVENT_WORLD_READY);settle();
        selectActor(primary);resume();step(Gate::Normal);
        REQUIRE(inputOK && command.target==.15f && !command.bypass);
    }
    // Rehearse unrecognised and future builds. Do not sample alternate actors.
    bsxOnly=true;
    const auto directBefore=probes;
    for(unsigned i=0;i<10000;++i){
        load();step(Gate::Unsupported);
        if(i%3==0)step(Gate::Unsupported);
        if(i%5==0)event(BSX_EVENT_WORLD_READY);
        closed=false;playerData.world_ready=1;
        step(Gate::Normal);REQUIRE(inputOK && !command.bypass && mailbox.get().mask==32);
    }
    REQUIRE(probes==directBefore);
    std::cout<<"PASS 10000 BSX-only denied-to-playable transitions. No legacy actor reads\n";
    // No offsets or synthetic actor lookup involved in this second route.
    static unsigned alt=32,overrideCount=0;
    service.snapshot_weather=[](void*,bsx_world_weather_v1* out,char*,size_t)->bsx_result {
        out->has_weather_ctrl=out->has_weather_mask=1;
        out->override_count=overrideCount;out->weather_mask=alt;out->cloudiness=.41f;
        return BSX_OK;
    };
    playerData.has_weather_mask=0;playerData.has_controlled_dead=playerData.has_cutscene=1;
    for(unsigned i=1;i<=10000;++i){
        playerData.controlled_key=i;
        step(Gate::Normal);step(Gate::Normal);REQUIRE(!mailbox.get().mask);
        step(Gate::ProviderField);REQUIRE(inputOK && mailbox.get().mask==32 && mailbox.get().cover==.41f);
        switch(i%8){
        case 0:overrideCount=1;step(Gate::Normal);overrideCount=0;break;
        case 1:alt=256;step(Gate::Normal);alt=32;break;
        case 2:playerData.world_ready=0;step(Gate::Loading);playerData.world_ready=1;break;
        case 3:playerData.in_cutscene=1;step(Gate::Cutscene);playerData.in_cutscene=0;break;
        case 4:playerData.controlled_dead=1;step(Gate::Dead);playerData.controlled_dead=0;break;
        case 5:playerData.has_cutscene=0;step(Gate::Normal);playerData.has_cutscene=1;break;
        case 6:clockMs+=1700;step(Gate::Normal);break;
        default:playerData.has_weather_mask=1;playerData.weather_mask=0;step(Gate::Normal);playerData.has_weather_mask=0;
        }
        REQUIRE(!mailbox.get().mask);
        step(Gate::Normal);REQUIRE(!mailbox.get().mask);
    }
    playerData.has_weather_mask=1;playerData.weather_mask=32;
    std::cout<<"PASS 10000 BSX field recovery cycles with control changes, stale clocks, unknown masks, overrides and player barriers\n";
    // One player field every other poll, but a complete agreeing controller
    // on every FRAME. Measure bypasses after two initial warm-up polls.
    playerData.controlled_key=20001;
    unsigned bypasses=0, supplements=0;
    for(unsigned i=0;i<240;++i){
        playerData.has_weather_mask=i%2;
        clockMs+=250;
        event(BSX_EVENT_FRAME);
        const auto msg=mailbox.get();
        REQUIRE(msg.at==clockMs && msg.hasController && !msg.overrides &&
                (msg.gate==Gate::Normal || msg.gate==Gate::ProviderField));
        command=front.resolve(settings,true,msg,clockMs);
        if(i<2)continue;
        bypasses+=command.bypass;
        supplements+=mailbox.get().gate==Gate::ProviderField;
        REQUIRE(command.bypass || command.target==.15f);
    }
    std::cout<<"Intermittent player field: "<<bypasses<<" bypasses, "<<supplements<<" corroborated readings after warmup\n";
    REQUIRE(!bypasses && supplements==119 && probes==directBefore);
    // An absent controller must not renew its own evidence. Restore the
    // service without another WORLD_READY and require new confirmation.
    auto snapshots=service.snapshot_weather;
    service.snapshot_weather=nullptr;
    playerData.has_weather_mask=0;
    step(Gate::Normal);REQUIRE(command.bypass && !mailbox.get().hasController);
    service.snapshot_weather=snapshots;
    step(Gate::Normal);REQUIRE(command.bypass);
    step(Gate::Normal);REQUIRE(command.bypass);
    step(Gate::ProviderField);REQUIRE(!command.bypass);
    playerData.has_weather_mask=1;step(Gate::Normal);
    overrideCount=1;step(Gate::Normal);
    overrideCount=0;playerData.has_weather_mask=0;
    step(Gate::Normal);REQUIRE(command.bypass);
    step(Gate::Normal);REQUIRE(command.bypass);
    step(Gate::ProviderField);REQUIRE(!command.bypass);
    // Two directly observed masks prove a third, missing one. Never replace
    // a mismatched live player mask, even after the controller was proven.
    for(unsigned i=0;i<1000;++i){
        playerData.controlled_key=30000+i;
        playerData.has_weather_mask=1;playerData.weather_mask=alt=32;
        step(Gate::Normal);step(Gate::Normal);
        playerData.has_weather_mask=0;step(Gate::ProviderField);
        REQUIRE(mailbox.get().mask==32 && !command.bypass);
        playerData.has_weather_mask=1;
        playerData.weather_mask=i%3==0?64:i%3==1?0:128;
        step(Gate::Normal);
        REQUIRE(mailbox.get().mask==playerData.weather_mask && command.target==1.f);
        REQUIRE(command.bypass==(playerData.weather_mask!=64));
        playerData.has_weather_mask=0;
        step(Gate::Normal);REQUIRE(command.bypass);
        step(Gate::Normal);REQUIRE(command.bypass);
        step(Gate::ProviderField);REQUIRE(!command.bypass && command.target==.15f);
    }
    playerData.has_weather_mask=1;playerData.weather_mask=32;
    step(Gate::Normal);step(Gate::Normal);
    resume();playerData.has_weather_mask=0;
    step(Gate::Normal);REQUIRE(command.bypass);
    step(Gate::Normal);REQUIRE(command.bypass);
    alt=64;step(Gate::Normal);REQUIRE(command.bypass);
    step(Gate::Normal);step(Gate::ProviderField);
    REQUIRE(!command.bypass && command.target==1.f && mailbox.get().mask==64);
    REQUIRE(probes==directBefore);
    playerData.has_weather_mask=1;playerData.weather_mask=32;
    std::cout<<"PASS player priority, lifecycle reset, controller changes and storm recovery\n";
    // V5 is independent of the legacy path tested above. Use live mock fields,
    // never an injected value in the installed mod.
    v5=true;overrideCount=1;alt=playerData.weather_mask=56;playerData.has_weather_mask=1;
    settings.curve.cooperate=0;settings.calm=.10f;front={};
    auto read=[&](int ms=250){
        clockMs+=ms;event(BSX_EVENT_FRAME);
        return select_weather(mailbox.get(),settings,clockMs,true);
    };
    auto train=[&]{
        playerData.has_weather_mask=1;playerData.weather_mask=alt=56;overrideCount=1;
        read();read();REQUIRE(read().evidence.state==Proof::Agreement);
    };
    train();
    unsigned rescued=0,confirmed=0;
    for(int i=0;i<240;++i){
        playerData.has_weather_mask=i%2==0;
        const auto msg=read();
        const auto cmd=front.resolve(settings,true,msg,clockMs);
        REQUIRE(msg.mask==56 && msg.overrides==1 && !cmd.bypass && std::abs(cmd.target-.244f)<.0001f);
        if(i%2){
            REQUIRE(msg.gate==Gate::Bridge && !msg.evidence.player && msg.evidence.controller==56);
            ++rescued;
        }
    }
    train();playerData.has_weather_mask=0;
    for(int i=0;i<120;++i){
        auto msg=read();REQUIRE(bridged(msg.gate) && msg.mask==56);
        if(msg.gate==Gate::Corroborated)++confirmed;
    }
    REQUIRE(rescued==120 && confirmed==119);
    auto raw=mailbox.get();
    REQUIRE(select_weather(raw,settings,clockMs+300,true).mask==56);
    REQUIRE(!select_weather(raw,settings,clockMs+301,true).mask);
    REQUIRE(!select_weather(raw,settings,clockMs,false).mask);
    for(auto policy:{1,2}){
        settings.curve.cooperate=policy;
        auto msg=select_weather(raw,settings,clockMs,true);
        REQUIRE(!msg.mask && response(settings,true,msg,clockMs).bypass);
    }
    settings.curve.cooperate=0;
    for(int i=0;i<10;i++){
        train();playerData.has_weather_mask=0;
        if(i==0)++playerData.controlled_key;
        if(i==1)alt=64;
        if(i==2)alt=32;
        if(i==3)alt=0;
        if(i==4)overrideCount=2;
        if(i==5)playerData.has_weather_mask=1,playerData.weather_mask=0;
        if(i==6)event(BSX_EVENT_WORLD_READY);
        if(i==7)alt=256;
        if(i==8)playerData.controlled_dead=1;
        auto msg=read(i==9?320:250);
        REQUIRE(!msg.mask && !bridged(msg.gate));
        playerData.controlled_dead=0;
    }
    train();alt=32;auto direct=read();
    REQUIRE(direct.mask==56 && direct.evidence.state==Proof::Conflict);
    playerData.has_weather_mask=0;REQUIRE(!read().mask);
    train();load();
    const auto priorReads=playerReads;
    for(int i=0;i<7;++i){auto msg=read();REQUIRE(msg.gate==Gate::Loading && !msg.safe);}
    REQUIRE(playerReads==priorReads);
    for(int i=0;i<60;++i)REQUIRE(read().gate==Gate::Loading);
    resume();playerData.has_weather_mask=0;REQUIRE(!read().mask);
    train();load();REQUIRE(!read().safe);resume();REQUIRE(read().mask==56);
    event(BSX_EVENT_TITLE_SCREEN);const auto titleReads=playerReads;
    for(int i=0;i<20;i++)REQUIRE(read().gate==Gate::Loading);
    REQUIRE(playerReads==titleReads);resume();REQUIRE(read().mask==56);
    load();for(int i=0;i<7;++i)REQUIRE(read().gate==Gate::Loading);
    closed=false;REQUIRE(read().mask==56); // no READY, real playable field required
    REQUIRE(probes==directBefore);
    std::cout<<"PASS V5 120/120 alternating and 120/120 ongoing, proof barriers, exact expiry, load fence and early READY\n";
    // Both values have a wind flag alongside a dry classification.
    settings.curve.cooperate=2;settings.calm=.15f;
    SmartAdaptive smart;
    auto decide=[&](){
        read();const auto msg=mailbox.get();
        return select_weather(msg,settings,clockMs,true,smart.inspect(msg,settings,clockMs,true));
    };
    for(unsigned flags:{0x34u,0x3cu}){
        alt=playerData.weather_mask=flags;playerData.has_weather_mask=1;
        for(int i=0;i<12;++i){auto sample=decide();REQUIRE(!sample.smartScaling && yielding(settings,sample,clockMs));}
        REQUIRE(decide().smartScaling);
        for(unsigned sky:{32u,48u,56u,48u,32u,flags}){
            alt=playerData.weather_mask=sky;
            for(int frameNumber=0;frameNumber<4;++frameNumber){
                auto w=decide();REQUIRE(w.smartScaling && !yielding(settings,w,clockMs));
                REQUIRE(!response(settings,true,w,clockMs).bypass);
            }
        }
        REQUIRE(smart.dryChanges>=5);
        for(int n=0;n<96;++n){
            const unsigned dry[]={32u,48u,56u,48u};
            alt=playerData.weather_mask=dry[n%4];
            for(int j=0;j<6;++j){
                auto w=decide();REQUIRE(w.smartScaling && !response(settings,true,w,clockMs).bypass);
                REQUIRE(smart.inspect(mailbox.get(),settings,clockMs+15,true));
            }
        }
        read(1750);REQUIRE(!smart.inspect(mailbox.get(),settings,clockMs,true));
        alt=playerData.weather_mask=flags;
        for(int j=0;j<14;++j)decide();
        REQUIRE(smart.active);
        for(unsigned i=0;i<20;++i){
            alt=playerData.weather_mask=flags^((i%2)?0u:4u);
            REQUIRE(decide().smartScaling);
        }
        playerData.has_weather_mask=0;
        for(int i=0;i<120;++i){auto sample=decide();REQUIRE(sample.smartScaling && sample.mask==flags);}
        alt=flags^4u;REQUIRE(!decide().smartScaling);alt=flags;
        playerData.has_weather_mask=1;
        for(int i=0;i<13;++i)decide();
        REQUIRE(smart.active);
        playerData.has_weather_mask=1;++playerData.controlled_key;
        REQUIRE(!decide().smartScaling);
        for(int i=0;i<12;++i)decide();
        REQUIRE(smart.active);
        load();REQUIRE(!decide().smartScaling && !smart.active);resume();
        REQUIRE(!decide().smartScaling);
    }
    std::cout<<"PASS real FRAME path, Smart 0x34 and 0x3C, actor switches and load revoke approval\n";
    settings.curve.cooperate=0;
    v5=false;overrideCount=0;playerData.weather_mask=32;
    service.snapshot_weather=nullptr;
    bsx_plugin_unload();denied=BSX_EVENT_TITLE_SCREEN;
    REQUIRE(bsx_plugin_load(&api));resume();step(Gate::Normal);
    load();step(Gate::NoSignals);bsx_plugin_unload();
    for(auto l:listeners)REQUIRE(!l);
    std::cout<<"PASS 10000 synthetic Kliff > alternate A > alternate B > Kliff cycles, F10, live masks, override, load, save, title, death, movie, scene, scope, actor race, unavailable events; "<<delivered<<" samples\n";
}
}
int main(){mock::replay();}
