// Standalone FRAME replay. Synthetic local objects only. No game, DLL loading or real input.
#include <windows.h>
#include <bsx/world.h>
#include <iostream>
#include <cstring>
#include "wind_input.hpp"
#include "switch_4014.hpp"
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
    if(!strcmp(name,"KilroySwitchSampleV1"))return reinterpret_cast<FARPROC>(sensor);
    if(!strcmp(name,"KilroyPublishWorldV4"))return reinterpret_cast<FARPROC>(receive);
    return nullptr;
}
bsx_result player(void*,bsx_world_player_state_v1* p,char* err,size_t len){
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
    service.snapshot_weather=nullptr;
    playerData.has_weather_mask=1;playerData.weather_mask=32;
    std::cout<<"PASS 10000 BSX field recovery cycles with control changes, stale clocks, unknown masks, overrides and player barriers\n";
    bsx_plugin_unload();denied=BSX_EVENT_TITLE_SCREEN;
    REQUIRE(bsx_plugin_load(&api));resume();step(Gate::Normal);
    load();step(Gate::NoSignals);bsx_plugin_unload();
    for(auto l:listeners)REQUIRE(!l);
    std::cout<<"PASS 10000 synthetic Kliff > alternate A > alternate B > Kliff cycles, F10, live masks, override, load, save, title, death, movie, scene, scope, actor race, unavailable events; "<<delivered<<" samples\n";
}
}
int main(){mock::replay();}
