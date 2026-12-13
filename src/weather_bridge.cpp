#include <windows.h>
#include <bsx/world.h>
#include "weather_snapshot.hpp"
#include "version.h"
namespace {
const bsx_interface* host=nullptr;
using Publish2=void (__cdecl*)(unsigned,unsigned,unsigned,unsigned);
using Publish=void (__cdecl*)(unsigned,unsigned);
ULONGLONG last=0;
bool readyEvent=false, entered=false;
void publish_weather(bool shuttingDown){
    // Either plugin can be unloaded first. Hold a reference only for this call.
    HMODULE core=nullptr;
    if(!GetModuleHandleExW(0,L"KilroyDynamicWind.asi",&core))return;
    const auto publish=reinterpret_cast<Publish>(GetProcAddress(core,"KilroyPublishWorldV1"));
    const auto publish2=reinterpret_cast<Publish2>(GetProcAddress(core,"KilroyPublishWorldV2"));
    if(publish||publish2){
        bsx_world_weather_v1 controller{};controller.struct_size=sizeof(controller);
        bool known=false;
        kilroy::FieldReading reading{0,2};
        if(!shuttingDown && entered){
            const auto* world=static_cast<const bsx_world_service_v1*>(host->get_service(BSX_WORLD_SERVICE_V1));
            reading=kilroy::observe_world(world);
            if(reading.state==1 && world && world->snapshot_weather){
                char error[128]{};
                known=world->snapshot_weather(world->context,&controller,error,sizeof(error))==BSX_OK && controller.has_weather_ctrl;
            }
        }
        if(publish2)publish2(reading.mask,reading.state,known?1u:0u,known?controller.override_count:0);
        else publish(reading.mask,reading.state);
    }
    FreeLibrary(core);
}
void world_ready(uint32_t,const void*,void*){
    last=0;entered=true;
}

void frame(uint32_t,const void*,void*){
    const auto now=GetTickCount64();
    if(!host || (last && now-last<250))return;
    last=now;
    publish_weather(false);
}
const bsx_plugin_info info={sizeof(bsx_plugin_info),BSX_API_VERSION,"Kilroy Wind Weather Reader",KILROY_VERSION,"Kilroy",nullptr,0,nullptr,nullptr,0,3};
}
extern "C" BSX_EXPORT const bsx_plugin_info* bsx_plugin_query(){return &info;}
extern "C" BSX_EXPORT int bsx_plugin_load(const bsx_interface* api){
    if(host || !api || api->struct_size<sizeof(*api)||api->api_version<3||!api->subscribe||!api->unsubscribe||!api->get_service)return 0;
    host=api;
    if(api->subscribe(api->self,BSX_EVENT_FRAME,frame,nullptr)!=BSX_OK){host=nullptr;return 0;}
    readyEvent=api->subscribe(api->self,BSX_EVENT_WORLD_READY,world_ready,nullptr)==BSX_OK;
    if(!readyEvent){api->unsubscribe(api->self,BSX_EVENT_FRAME,frame);host=nullptr;return 0;}
    return 1;
}
extern "C" BSX_EXPORT void bsx_plugin_unload(){
    if(!host)return;
    host->unsubscribe(host->self,BSX_EVENT_FRAME,frame);
    if(readyEvent)host->unsubscribe(host->self,BSX_EVENT_WORLD_READY,world_ready);
    publish_weather(true);
    readyEvent=false;entered=false;last=0;host=nullptr;
}
