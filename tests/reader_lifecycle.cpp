#include <windows.h>
#include <bsx/bsx.h>
#include <bsx/world.h>
#include <iostream>

namespace {
bsx_event_fn onFrame = nullptr;
bsx_event_fn onReady = nullptr;
bsx_result subscribe(bsx_plugin*, uint32_t event, bsx_event_fn fn, void*) {
    if (event == BSX_EVENT_FRAME) onFrame = fn;
    else if (event == BSX_EVENT_WORLD_READY) onReady = fn;
    else return BSX_E_UNAVAILABLE;
    return BSX_OK;
}
bsx_result unsubscribe(bsx_plugin*, uint32_t event, bsx_event_fn fn) {
    auto& slot = event == BSX_EVENT_FRAME ? onFrame : onReady;
    if (slot != fn) return BSX_E_ARGS;
    slot = nullptr;
    return BSX_OK;
}
}
int wmain(int argc, wchar_t** argv) {
    if (argc != 3) return 1;
    HMODULE reader = LoadLibraryW(argv[1]);
    if (!reader) return 2;
    auto load = reinterpret_cast<int(*)(const bsx_interface*)>(GetProcAddress(reader,"bsx_plugin_load"));
    auto unload = reinterpret_cast<void(*)()>(GetProcAddress(reader,"bsx_plugin_unload"));
    if (!load || !unload) return 3;
    bsx_interface api{};
    api.api_version = BSX_API_VERSION;
    api.struct_size = sizeof(api);
    api.subscribe = subscribe;
    api.get_service = [](const char*) -> void* { return nullptr; };
#ifdef CHECK_V2
    static bsx_world_service_v1 service{};
    service.api_version=1;service.struct_size=sizeof(service);
    service.snapshot_player_state=[](void*,bsx_world_player_state_v1* out,char*,size_t)->bsx_result{
        out->world_ready=1;out->has_weather_mask=1;out->weather_mask=17;return BSX_OK;};
    service.snapshot_weather=[](void*,bsx_world_weather_v1* out,char*,size_t)->bsx_result{
        out->has_weather_ctrl=1;out->override_count=3;return BSX_OK;};
    api.get_service=[](const char*)->void*{return &service;};
#endif
    if (load(&api) || onFrame || onReady) return 4;
    api.unsubscribe = unsubscribe;
    api.subscribe=[](bsx_plugin* p,uint32_t ev,bsx_event_fn fn,void* user)->bsx_result{
        return ev==BSX_EVENT_WORLD_READY?BSX_E_UNAVAILABLE:subscribe(p,ev,fn,user);};
    if(load(&api)||onFrame||onReady)return 16;
    api.subscribe=subscribe;
    if (!load(&api) || !onFrame || !onReady || load(&api)) return 5;
    onFrame(BSX_EVENT_FRAME, nullptr, nullptr);
    HMODULE core = LoadLibraryW(argv[2]);
    if (!core) return 6;
    auto received = reinterpret_cast<unsigned(*)()>(GetProcAddress(core,"ReceivedCalls"));
    if (!received) return 7;
    onReady(BSX_EVENT_WORLD_READY, nullptr, nullptr);
    onFrame(BSX_EVENT_FRAME, nullptr, nullptr);
    if (received() != 1) return 8;
#ifdef CHECK_V2
    auto kind=reinterpret_cast<unsigned(*)()>(GetProcAddress(core,"ReceivedKind"));
    if(!kind||kind()!=1)return 18;
#endif
    FreeLibrary(core);
    if (GetModuleHandleW(L"KilroyDynamicWind.asi")) return 9;
    onReady(BSX_EVENT_WORLD_READY, nullptr, nullptr);
    onFrame(BSX_EVENT_FRAME, nullptr, nullptr);
    unload();
    if (onFrame || onReady) return 10;
    if (!load(&api)) return 11;
    core = LoadLibraryW(argv[2]);
    if (!core) return 12;
    received = reinterpret_cast<unsigned(*)()>(GetProcAddress(core,"ReceivedCalls"));
    unload();
    if (!received || received() != 1 || onFrame || onReady) return 13;
#ifdef CHECK_V2
    kind=reinterpret_cast<unsigned(*)()>(GetProcAddress(core,"ReceivedKind"));
    if(!kind||kind()!=2)return 19;
#endif
    unload();
    FreeLibrary(core);
    FreeLibrary(reader);
    std::cout << "Reader lifecycle checks passed for both unload orders.\n";
    return 0;
}
