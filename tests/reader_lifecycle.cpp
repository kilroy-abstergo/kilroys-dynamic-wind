#include <windows.h>
#ifdef CHECK_V4
#include "../src/switch_state.hpp"
#include "../src/travel_resume.hpp"
#include "../src/weather_evidence.hpp"
#endif
#include <bsx/bsx.h>
#include <bsx/world.h>
#include <cstring>
#include <iostream>

namespace {
bsx_event_fn onFrame=nullptr,onReady=nullptr;
#ifdef CHECK_V4
bsx_event_fn otherEvents[32]{};
#endif
bool earlyReady=false,failReady=false,failFrame=false;
unsigned fieldOverride=0,actorKey=88;
bool noAfter=false;
unsigned queries=0,playerReads=0,controllerReads=0;
enum class Result { Off, Dead, Cut, Live, Empty, FieldGap, FieldAgrees, WorldNotReady, Movie, Truncated, ShortMovie, NoProvider, BadController, ShortController,
    SlowPlayer, SlowController, SwapPlayer, SwapController, Nested, Stop, ShortCloud, BadCloud, OtherCloud, MissingCloud, MissingCount, DelayedCloud,
    ControllerWorldClosed, ThrowLookup, ThrowPlayer, ThrowController, ThrowAfterPause };
void (*stopReader)()=nullptr;
Result result=Result::Live;
bsx_world_service_v1 service{},replacement{};
bsx_world_service_v1* active=&service;
void ready(){
    bsx_world_ready_event data{};
    data.struct_size=sizeof(data);
    onReady(BSX_EVENT_WORLD_READY,&data,nullptr);
}
void frame(){onFrame(BSX_EVENT_FRAME,nullptr,nullptr);}
bsx_result subscribe(bsx_plugin*,uint32_t event,bsx_event_fn fn,void*){
    if(event==BSX_EVENT_WORLD_READY && !failReady)onReady=fn;
    else if(event==BSX_EVENT_FRAME){
        // Simulate readiness during the second registration, even if it fails.
        if(earlyReady && onReady)ready();
        if(failFrame)return BSX_E_UNAVAILABLE;
        onFrame=fn;
    }
#ifdef CHECK_V4
    else if(noAfter && event==BSX_EVENT_LOAD_REQUEST_AFTER)return BSX_E_UNAVAILABLE;
    else if(event!=BSX_EVENT_WORLD_READY && event<32)otherEvents[event]=fn;
#endif
    else return BSX_E_UNAVAILABLE;
    return BSX_OK;
}
bsx_result unsubscribe(bsx_plugin*,uint32_t event,bsx_event_fn fn){
#ifdef CHECK_V4
    if(event!=BSX_EVENT_FRAME && event!=BSX_EVENT_WORLD_READY && event<32){
        if(otherEvents[event]!=fn)return BSX_E_ARGS;
        otherEvents[event]=nullptr;return BSX_OK;
    }
#endif
    auto& slot=event==BSX_EVENT_FRAME?onFrame:onReady;
    if(!slot || slot!=fn)return BSX_E_ARGS;
    slot=nullptr;
    return BSX_OK;
}
bsx_result player(void* context,bsx_world_player_state_v1* out,char* why,size_t size){
    ++playerReads;
    if(!out || out->struct_size!=sizeof(*out))return BSX_E_ARGS;
    out->world_ready=result!=Result::Off;
    if(result==Result::Dead)out->has_controlled_dead=out->controlled_dead=1;
    if(result==Result::Cut)out->has_cutscene=out->in_cutscene=1;
    out->has_weather_mask=result!=Result::Empty;
    out->weather_mask=context==&replacement?32:17;
    if(result==Result::FieldGap || result==Result::FieldAgrees){
        out->has_weather_mask=result==Result::FieldAgrees;out->weather_mask=32;out->controlled_key=actorKey;
        out->has_cutscene=out->has_controlled_dead=1;
    }
    if(result==Result::SlowPlayer)Sleep(1600);
    if(result==Result::SwapPlayer)active=&service;
    if(result==Result::Stop)stopReader();
    if(result==Result::ThrowPlayer)throw 1;
    if(result==Result::Nested || result==Result::ThrowAfterPause){
        // The host can finish a recursive dispatch while the outer callback is still active.
        const bool fail=result==Result::ThrowAfterPause;
        Sleep(300);
        result=Result::Movie;
        frame();
        result=Result::Live;
        if(fail)throw 2;
    }
    if(result==Result::WorldNotReady){
        if(why && size>=19)std::memcpy(why,"world is not ready",19);
        return BSX_E_UNAVAILABLE;
    }
    if(result==Result::NoProvider)return BSX_E_UNAVAILABLE;
    if(result==Result::Movie || result==Result::ShortMovie)out->in_movie=1;
    if(result==Result::Truncated || result==Result::ShortMovie)out->struct_size=offsetof(bsx_world_player_state_v1,weather_mask);
    return BSX_OK;
}
static float testWet=.375f;
bsx_result weather(void*,bsx_world_weather_v1* out,char* why,size_t size){
    ++controllerReads;
    if(!out || out->struct_size!=sizeof(*out))return BSX_E_ARGS;
    out->has_weather_ctrl=1;if(result!=Result::MissingCount)out->override_count=3;
    if(result==Result::FieldGap || result==Result::FieldAgrees){
        out->has_weather_mask=1;out->weather_mask=32;out->override_count=fieldOverride;out->precipitation=testWet;
    }
    if(result!=Result::MissingCloud)out->cloudiness=.375f;
    if(result==Result::ShortCloud)out->struct_size=offsetof(bsx_world_weather_v1,cloudiness);
    if(result==Result::BadCloud)out->cloudiness=1.2f;
    if(result==Result::OtherCloud){out->has_weather_mask=1;out->weather_mask=16;}
    if(result==Result::DelayedCloud)Sleep(220);
    if(result==Result::ThrowController)throw 3;
    if(result==Result::ControllerWorldClosed){
        if(why && size>=19)std::memcpy(why,"world is not ready",19);
        return BSX_E_UNAVAILABLE;
    }
    if(result==Result::SlowController)Sleep(1600);
    if(result==Result::SwapController)active=&service;
    if(result==Result::ShortController)out->struct_size=offsetof(bsx_world_weather_v1,override_count);
    return result==Result::BadController?BSX_E_UNAVAILABLE:BSX_OK;
}
}
#define CHECK(expr) do { if(!(expr)){std::cerr<<"Reader failure line "<<__LINE__<<" (" #expr ")\n";return 1;} }while(0)
int wmain(int argc,wchar_t** argv){
    CHECK(argc==3);
    HMODULE reader=LoadLibraryW(argv[1]);
    CHECK(reader);
    auto load=reinterpret_cast<int(*)(const bsx_interface*)>(GetProcAddress(reader,"bsx_plugin_load"));
    auto unload=reinterpret_cast<void(*)()>(GetProcAddress(reader,"bsx_plugin_unload"));
    CHECK(load && unload);
    stopReader=unload;
    service.api_version=1;service.struct_size=sizeof(service);
    service.snapshot_player_state=player;service.snapshot_weather=weather;
    replacement=service;replacement.context=&replacement;
    bsx_interface api{};
    api.api_version=BSX_API_VERSION;api.struct_size=sizeof(api);api.subscribe=subscribe;
    api.get_service=[](const char* name)->void*{
        ++queries;
        if(result==Result::ThrowLookup)throw 4;
        return std::strcmp(name,BSX_WORLD_SERVICE_V1)==0?active:nullptr;
    };
    CHECK(!load(&api) && !onFrame && !onReady);
    api.unsubscribe=unsubscribe;
    failReady=true;
    CHECK(!load(&api) && !onFrame && !onReady);
    failReady=false;failFrame=earlyReady=true;
    CHECK(!load(&api) && !onFrame && !onReady);
    failFrame=earlyReady=false;
    CHECK(load(&api) && onFrame && onReady && !load(&api));
    frame(); // no core loaded
    CHECK(!queries);
    HMODULE core=LoadLibraryW(argv[2]);
    CHECK(core);
    auto bind=[&]{return reinterpret_cast<unsigned(*)()>(GetProcAddress(core,"ReceivedCalls"));};
    auto match=[&]{return reinterpret_cast<int(*)(unsigned,unsigned,unsigned,unsigned)>(GetProcAddress(core,"Received"));};
    auto received=bind();
    auto matches=match();
    CHECK(received && matches);
    auto next=[&](unsigned mask,unsigned state,unsigned ctrl=0,unsigned overrides=0){
        const auto count=received();
        const auto start=GetTickCount64();
        do{
            frame();
            if(received()!=count)return received()==count+1 && matches(mask,state,ctrl,overrides);
            Sleep(4);
        }while(GetTickCount64()-start<2000);
        return false;
    };
    CHECK(next(0,2) && !queries && !playerReads); // failed registration did not leak readiness
    unload();
    CHECK(!onFrame && !onReady && matches(0,2,0,0));
    earlyReady=true;
    CHECK(load(&api) && !queries); // no service calls during registration
    earlyReady=false;
    const auto start=GetTickCount64();
    CHECK(next(17,1,1,3) && playerReads==1);
#ifdef CHECK_V4
    CHECK(otherEvents[BSX_EVENT_LOAD_REQUEST] && otherEvents[BSX_EVENT_SAVE_LOAD]);
    bsx_load_request_event rq{};rq.struct_size=sizeof rq;rq.requested_stage=1;
    otherEvents[BSX_EVENT_LOAD_REQUEST](BSX_EVENT_LOAD_REQUEST,&rq,nullptr);
    result=Result::WorldNotReady;
    CHECK(next(0,0) && next(0,0) && next(16,1,1,0));
    otherEvents[BSX_EVENT_SAVE_LOAD](BSX_EVENT_SAVE_LOAD,nullptr,nullptr);
    CHECK(next(0,0));
    result=Result::Live;
    std::cout<<"PASS V4 actual reader DLL to test core, non-save recovery and save barrier\n";
#endif
    const auto priorPlayerReads=playerReads;
    ready();ready();
    active=nullptr;
    CHECK(next(0,2) && GetTickCount64()-start>=250 && playerReads==priorPlayerReads);
#ifdef CHECK_V4
    auto reportedGate=reinterpret_cast<unsigned(*)()>(GetProcAddress(core,"ReceivedGate"));
    CHECK(reportedGate && reportedGate()==unsigned(kilroy::Gate::ReadyGap));
    otherEvents[BSX_EVENT_LOAD_REQUEST](BSX_EVENT_LOAD_REQUEST,&rq,nullptr);
    CHECK(next(0,2) && reportedGate()==unsigned(kilroy::Gate::Loading));
    ready();CHECK(next(0,2) && reportedGate()==unsigned(kilroy::Gate::ReadyGap));
    otherEvents[BSX_EVENT_TITLE_SCREEN](BSX_EVENT_TITLE_SCREEN,nullptr,nullptr);
    CHECK(next(0,2) && reportedGate()==unsigned(kilroy::Gate::Loading));
    ready();
    active=&service;result=Result::FieldGap;
    CHECK(next(0,1,1,0) && next(0,1,1,0));
    result=Result::WorldNotReady;CHECK(next(0,0));
    result=Result::FieldGap;
    CHECK(next(0,1,1,0) && next(0,1,1,0) && next(32,1,1,0));
    CHECK(reportedGate()==unsigned(kilroy::Gate::ProviderField));
    ready();result=Result::FieldAgrees;
    CHECK(next(32,1,1,0) && next(32,1,1,0) && reportedGate()==unsigned(kilroy::Gate::Normal));
    result=Result::FieldGap;
    CHECK(next(32,1,1,0) && reportedGate()==unsigned(kilroy::Gate::ProviderField));
    std::cout<<"PASS intermittent gap after matching player and controller samples\n";
#ifdef CHECK_V5
#ifdef CHECK_V6
    auto wet=reinterpret_cast<float(*)()>(GetProcAddress(core,"ReceivedPrecip"));
    CHECK(wet && wet()==-1.f);
    result=Result::FieldAgrees;
    CHECK(next(32,1,1,0) && wet()==.375f);
    testWet=1.1f;
    CHECK(next(32,1,1,0) && wet()==-1.f);
    std::cout<<"PASS V6 precipitation transport, missing player and invalid value\n";
#endif
    auto proof=reinterpret_cast<unsigned(*)()>(GetProcAddress(core,"ReceivedProof"));
    CHECK(proof);
    fieldOverride=1;result=Result::FieldAgrees;
    CHECK(next(32,1,1,1) && next(32,1,1,1) && next(32,1,1,1));
    result=Result::FieldGap;
    CHECK(next(0,1,1,1) && proof()==unsigned(kilroy::Proof::Brief));
    CHECK(next(0,1,1,1) && proof()==unsigned(kilroy::Proof::Confirmed));
    fieldOverride=0;
    std::cout<<"PASS V5 real DLL, value-only override evidence, worker owns policy\n";
#endif
    otherEvents[BSX_EVENT_SAVE_LOAD](BSX_EVENT_SAVE_LOAD,nullptr,nullptr);
    CHECK(next(0,1,1,0) && next(0,1,1,0) && next(0,1,1,0));
    ready();
    std::cout<<"PASS corroborated ready-world weather, pause resets and save barrier\n";
#ifdef CHECK_V5
    {
        using Note=kilroy::TravelNote;
        auto mode=reinterpret_cast<void(*)(unsigned)>(GetProcAddress(core,"ReaderBSXMode"));
        auto note=reinterpret_cast<unsigned(*)(unsigned)>(GetProcAddress(core,"TravelObserved"));
        CHECK(mode && note && otherEvents[BSX_EVENT_LOAD_REQUEST_AFTER]);
        mode(1);result=Result::FieldAgrees;
        CHECK(next(32,1,1,0) && note(1)>0);
        auto emit=[](unsigned id,const void* payload=nullptr){otherEvents[id](id,payload,nullptr);};
        auto checkNote=[&](Note v){return note(0)==unsigned(v);};
        emit(BSX_EVENT_MOVIE);
        ready();
        result=Result::Cut;
        CHECK(next(0,0) && checkNote(Note::Cutscene));
        result=Result::Movie;
        CHECK(next(0,0) && checkNote(Note::Movie));
        result=Result::Dead;
        CHECK(next(0,0) && checkNote(Note::Dead));
        result=Result::Off;
        CHECK(next(0,0) && checkNote(Note::PlayerOff));
        Sleep(3100);
        CHECK(next(0,0) && note(3)==0 && !note(2));
        result=Result::FieldAgrees;
        CHECK(next(0,0) && checkNote(Note::Checking) && note(3)==1);
        CHECK(next(0,0) && note(3)==2);
        result=Result::WorldNotReady;
        CHECK(next(0,0) && !note(3) && checkNote(Note::PlayerWait));
        result=Result::FieldAgrees;
        CHECK(next(0,0) && next(0,0) && next(0,0) && next(32,1,1,0));
        CHECK(note(2)==1 && checkNote(Note::Rejoined));
        emit(BSX_EVENT_MOVIE_AFTER);
        CHECK(next(32,1,1,0));
        bsx_load_request_event before{};before.struct_size=sizeof(before);
        before.requested_stage=255;before.previous_stage=1;
        bsx_load_request_after_event after{};after.struct_size=sizeof(after);
        after.requested_stage=255;after.previous_stage=after.current_stage=1;
        emit(BSX_EVENT_LOAD_REQUEST,&before);
        emit(BSX_EVENT_LOAD_REQUEST_AFTER,&after);
        const auto skip=playerReads;
        CHECK(next(0,0) && playerReads==skip);
        Sleep(2050);
        CHECK(next(0,0) && next(0,0) && next(0,0) && next(32,1,1,0));
        CHECK(note(2)==2 && checkNote(Note::Rejoined));
        emit(BSX_EVENT_LOAD_REQUEST,&before);
        emit(BSX_EVENT_SAVE_LOAD);
        emit(BSX_EVENT_LOAD_REQUEST_AFTER,&after);
        const auto locked=playerReads;
        Sleep(2050);
        CHECK(next(0,0) && playerReads==locked && checkNote(Note::Save));
        emit(BSX_EVENT_TITLE_SCREEN);
        CHECK(next(0,0) && playerReads==locked && checkNote(Note::Title));
        ready();CHECK(next(32,1,1,0) && note(2)==2);
        result=Result::ControllerWorldClosed;
        CHECK(next(0,0) && checkNote(Note::ControllerOff));
        result=Result::FieldAgrees;
        CHECK(next(32,1,1,0));
        unload();noAfter=true;CHECK(load(&api));ready();
        CHECK(!otherEvents[BSX_EVENT_LOAD_REQUEST_AFTER]);
        CHECK(next(32,1,1,0) && next(32,1,1,0));
        emit(BSX_EVENT_LOAD_REQUEST,&before);
        const auto fencedReads=playerReads;
        CHECK(next(0,0) && playerReads==fencedReads);
        Sleep(4000);
        actorKey=89;
        CHECK(next(0,0) && next(0,0) && next(0,0) && next(0,0) && note(3)==0);
        actorKey=88;
        CHECK(next(0,0) && next(0,0) && note(3)==2);
        result=Result::Cut;CHECK(next(0,0) && note(3)==0);
        result=Result::FieldAgrees;
        CHECK(next(0,0) && next(0,0) && next(0,0) && next(32,1,1,0));
        CHECK(note(2)==1 && checkNote(Note::Rejoined));
        emit(BSX_EVENT_LOAD_REQUEST,&before);emit(BSX_EVENT_SAVE_LOAD);
        const auto barrierReads=playerReads;
        Sleep(4050);
        CHECK(next(0,0) && playerReads==barrierReads && checkNote(Note::Save));
        emit(BSX_EVENT_TITLE_SCREEN);
        CHECK(next(0,0) && playerReads==barrierReads && checkNote(Note::Title));
        ready();CHECK(next(32,1,1,0));
        std::cout<<"PASS 4090 without event 20, stale actor refused, cutscene resets, four fresh readings, hard save and title barriers\n";
        noAfter=false;mode(0);ready();
        std::cout<<"PASS BSX-only scene and cancelled travel recovery, interrupted proof, save and title hold, diagnostic reasons\n";
    }
#endif
    std::cout<<"PASS provider-free readiness, load and title invalidate the diagnostic witness\n";
#endif
    active=&replacement;
    const auto reads=controllerReads;
    result=Result::NoProvider;CHECK(next(0,2));
    result=Result::WorldNotReady;CHECK(next(0,0));
    result=Result::Movie;CHECK(next(0,0));
    result=Result::Truncated;CHECK(next(0,2));
    result=Result::ShortMovie;CHECK(next(0,0));
    CHECK(controllerReads==reads);
#ifdef CHECK_V2
#ifdef CHECK_V3
    auto sky=reinterpret_cast<int(*)(float,ULONGLONG)>(GetProcAddress(core,"SkyMatches"));
    CHECK(sky);
    result=Result::Live;CHECK(next(32,1,1,3) && sky(.375f,GetTickCount64()));
    result=Result::DelayedCloud;CHECK(next(32,1,1,3) && sky(.375f,GetTickCount64()-180));
    for(auto fault:{Result::ShortCloud,Result::BadCloud,Result::OtherCloud,Result::MissingCloud}){
        result=fault;CHECK(next(32,1,1,3) && sky(-1.f,GetTickCount64()));
    }
    std::cout<<"PASS V3 cover, capture clock, truncated, invalid and conflicting sky data\n";
#endif
    result=Result::MissingCount;CHECK(next(32,1));
    result=Result::BadController;CHECK(next(32,1));
    result=Result::ShortController;CHECK(next(32,1));
    // The world went away between player and weather calls. Do not publish
    // the earlier live field or the count the failing getter left behind.
    result=Result::ControllerWorldClosed;CHECK(next(0,0));
    result=Result::ThrowController;CHECK(next(0,2));
#else
    CHECK(controllerReads==0);
#endif
    // A provider failure must not escape into the host, cancel subscriptions
    // or leave an extra core reference behind (checked at FreeLibrary below).
    const auto beforeFaults=controllerReads;
    result=Result::ThrowLookup;CHECK(next(0,2));
    result=Result::ThrowPlayer;CHECK(next(0,2));
    result=Result::ThrowAfterPause;CHECK(next(0,0));
    CHECK(controllerReads==beforeFaults && onFrame && onReady);
    result=Result::Live;CHECK(next(32,1,1,3));
    // A delayed or withdrawn provider must not turn an old mask into a new sample.
    const auto previous=controllerReads;
    result=Result::SlowPlayer;CHECK(next(0,2) && controllerReads==previous);
    result=Result::SwapPlayer;CHECK(next(0,2) && controllerReads==previous);
    active=&replacement;
#ifdef CHECK_V2
    result=Result::SlowController;CHECK(next(0,2));
    result=Result::SwapController;CHECK(next(0,2));
    active=&replacement;
#endif
    result=Result::Nested;CHECK(next(0,0));
    result=Result::Empty;CHECK(next(0,1,1,3));
    result=Result::Live;CHECK(next(32,1,1,3)); // recovers on a new provider, no new ready required
    CHECK(FreeLibrary(core) && !GetModuleHandleW(L"KilroyDynamicWind.asi"));
    ready();frame();unload();
    CHECK(!onFrame && !onReady);
    CHECK(load(&api));
    core=LoadLibraryW(argv[2]);
    CHECK(core);
    received=bind();matches=match();
    CHECK(received && matches && !received());
    const auto oldQueries=queries;
    CHECK(next(0,2) && queries==oldQueries);
    ready();CHECK(next(32,1,1,3));
    const auto before=received();
    // Unsubscribe drains other threads, but an already executing callback may return later.
    result=Result::Stop;CHECK(next(0,2));
    unload();unload();
    CHECK(received()==before+1 && matches(0,2,0,0) && !onFrame && !onReady);
    CHECK(FreeLibrary(core) && FreeLibrary(reader));
    std::cout<<"Reader lifecycle passed. Late readiness, cadence, delayed and superseded callbacks, provider faults, service replacement, reset and both unload orders.\n";
}
