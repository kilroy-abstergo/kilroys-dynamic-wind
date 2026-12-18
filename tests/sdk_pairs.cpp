// Standalone Windows SDK check. The official host stays idle outside the game.
// Do not call InitializeASI, cdal_init or BSX.Lua plugin_load.
#include <windows.h>
#include <bsx/world.h>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include "runtime_check.hpp"
#include "version.h"
namespace fs=std::filesystem;
using Query=const bsx_plugin_info*(*)();
using Load=int(*)(const bsx_interface*);
using Unload=void(*)();
#define VERIFY(v) do{if(!(v)){std::cerr<<"FAIL "<<__LINE__<<" " #v " error="<<GetLastError()<<"\n";return 1;}}while(0)
int wmain(int argc,wchar_t** argv){
    VERIFY(argc==7);
    auto module=[](const wchar_t* path)->HMODULE{
        if(!fs::path(path).is_absolute())return nullptr;
        return LoadLibraryExW(path,nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    };
    const std::string version=fs::path(argv[5]).string(),bsx=fs::path(argv[6]).string();
    const auto cdal=module(argv[1]);VERIFY(cdal);
    const auto info=kilroy::inspect_runtime(cdal);
    VERIFY(info.issue==kilroy::WindIssue::None && info.api==10 && info.version==version);
    const auto host=module(argv[2]);VERIFY(host);
    const auto service=reinterpret_cast<bsx_get_service_fn>(GetProcAddress(host,"bsx_get_service"));
    VERIFY(service && GetProcAddress(host,"InitializeASI"));
    VERIFY(!service(BSX_WORLD_SERVICE_V1));
    const auto lua=module(argv[3]);VERIFY(lua);
    const auto dll=module(argv[4]);VERIFY(dll);
    VERIFY(GetModuleHandleW(L"cdal.dll")==cdal);
    for(auto plugin:{lua,dll}){
        auto query=reinterpret_cast<Query>(GetProcAddress(plugin,"bsx_plugin_query"));
        VERIFY(query && GetProcAddress(plugin,"bsx_plugin_load"));
        if(plugin==dll)VERIFY(GetProcAddress(plugin,"bsx_plugin_unload"));
        const auto p=query();
        VERIFY(p && p->struct_size>=sizeof(bsx_plugin_info) && p->version && p->name);
        std::cout<<p->name<<" "<<p->version<<" API "<<p->api_version<<"\n";
        VERIFY(p->api_version==BSX_API_VERSION && p->min_api_version<=BSX_API_VERSION);
        VERIFY(std::string(p->version)==(plugin==lua?bsx:std::string(KILROY_VERSION)));
    }
    // A minimal dispatch fixture uses the public ABI and real inactive host
    // service lookup. Full lifecycle and simulated frames are tested separately.
    static bsx_event_fn registered[128]{};
    bsx_interface api{};api.struct_size=sizeof(api);api.api_version=BSX_API_VERSION;
    api.bsx_version=bsx.c_str();api.get_service=service;
    api.subscribe=[](bsx_plugin*,uint32_t id,bsx_event_fn fn,void*){
        if(id>=128 || registered[id])return BSX_E_ARGS;
        registered[id]=fn;return BSX_OK;
    };
    api.unsubscribe=[](bsx_plugin*,uint32_t id,bsx_event_fn fn){
        if(id>=128 || registered[id]!=fn)return BSX_E_ARGS;
        registered[id]=nullptr;return BSX_OK;
    };
    auto load=reinterpret_cast<Load>(GetProcAddress(dll,"bsx_plugin_load"));
    auto unload=reinterpret_cast<Unload>(GetProcAddress(dll,"bsx_plugin_unload"));
    VERIFY(load(&api)==1 && registered[BSX_EVENT_WORLD_READY] && registered[BSX_EVENT_FRAME]);
    unload();
    for(auto fn:registered)VERIFY(!fn);
    for(auto h:{dll,lua,host,cdal})VERIFY(FreeLibrary(h));
    std::cout<<"PASS CDAL "<<version<<" API "<<info.api<<", official BSX host idle, Lua query, reader subscription fixture and unload\n";
}
