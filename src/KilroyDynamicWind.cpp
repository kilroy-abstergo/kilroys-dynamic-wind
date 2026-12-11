#include <windows.h>
#include <cdal/cdal.hpp>
#include <cdal/hooks.hpp>
#include <cdal/ids.hpp>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <string>
#include "wind_core.hpp"
#include "hud.hpp"
#include "wind_thunk.hpp"
#include "version.h"
#include "hotkeys.hpp"

namespace ids = cdal::ids;
namespace {
constexpr char kOwner[] = "Kilroy's Dynamic Wind";
HMODULE g_module = nullptr;
struct State {
    std::atomic<bool> ready{false};
    cdal::hooks::Handle getter_hook;
    cdal::Feature feature{kOwner,"Dynamic wind scaling"};
    std::filesystem::path ini, log;
    bool enabled = true, valid = true, hud_enabled = true, dirty = false;
    bool startup_banner = true;
    kilroy::Bindings keys=kilroy::default_bindings();
    bool keys_enabled=true,keys_valid=true;
    unsigned key_revision=0;
    float factor = 0.10f;
    ULONGLONG changed = 0;
    kilroy::Hud hud;
};
State* g_state = nullptr; // Allocated by the worker; deliberately lives until process exit.

void log(const char* format, ...) {
    if(!g_state)return;
    FILE* f=nullptr;
    if(_wfopen_s(&f,g_state->log.c_str(),L"a")!=0||!f)return;
    SYSTEMTIME t{};GetLocalTime(&t);fprintf(f,"[%02u:%02u:%02u] ",t.wHour,t.wMinute,t.wSecond);
    va_list args;va_start(args,format);vfprintf(f,format,args);va_end(args);fputc('\n',f);fclose(f);
}
std::filesystem::path sibling(const wchar_t* name) {
    wchar_t path[32768]{};const DWORD count=GetModuleFileNameW(g_module,path,32768);
    return std::filesystem::path(std::wstring(path,count)).parent_path()/name;
}
void publish_factor() {
    auto& s=*g_state;
    g_kilroy_factor.store(s.ready.load()&&s.valid&&s.enabled?s.factor:1.0f,std::memory_order_release);
}
void load_hotkeys(){
    auto& s=*g_state;const auto defaults=kilroy::default_bindings();kilroy::Bindings bindings{};
    const wchar_t* names[]={L"Decrease",L"Increase",L"Reload",L"Toggle"};bool valid=true;
    for(size_t i=0;i<bindings.size();++i){
        wchar_t value[128]{};const DWORD n=GetPrivateProfileStringW(L"Hotkeys",names[i],defaults[i].label.c_str(),value,128,s.ini.c_str());
        if(n>=127||!kilroy::parse_hotkey(value,bindings[i])){valid=false;log("HOTKEY CONFIG ERROR: invalid binding for action %zu. Correct [Hotkeys] and restart, or reload with the previous valid reload key.",i);}
    }
    if(!kilroy::unique_bindings(bindings)){valid=false;log("HOTKEY CONFIG ERROR: duplicate key combinations. Give each enabled action a unique binding.");}
    s.keys_enabled=GetPrivateProfileIntW(L"Hotkeys",L"Enabled",1,s.ini.c_str())!=0;
    // On a bad reload retain the previously valid bindings so the old Reload
    // key can recover. A bad initial config disables input until corrected.
    if(valid){s.keys=std::move(bindings);s.keys_valid=true;}else if(s.key_revision==0)s.keys_valid=false;
    if(!valid)log(s.keys_valid?"HOTKEY UPDATE REJECTED: previous valid bindings retained.":"HOTKEYS OFF: fix the INI and restart. Wind strength still follows [Wind].");
    ++s.key_revision;s.hud.bindings(s.keys,s.keys_enabled&&s.keys_valid);
    for(size_t i=0;i<s.keys.size();++i){char value[128]{};WideCharToMultiByte(CP_UTF8,0,s.keys[i].label.c_str(),-1,value,128,nullptr,nullptr);log("HOTKEY action=%zu binding=%s enabled=%d",i,value,s.keys_enabled&&s.keys_valid);}
}
void load_config() {
    auto& s=*g_state;char text[512]{};wchar_t wide[128]{};
    GetPrivateProfileStringW(L"Wind",L"Multiplier",L"0.10",wide,128,s.ini.c_str());
    WideCharToMultiByte(CP_UTF8,0,wide,-1,text,sizeof text,nullptr,nullptr);
    s.valid=kilroy::parse_factor(text,s.factor);
    s.enabled=GetPrivateProfileIntW(L"Wind",L"Enabled",1,s.ini.c_str())!=0;
    s.hud_enabled=GetPrivateProfileIntW(L"HUD",L"Enabled",1,s.ini.c_str())!=0;
    s.startup_banner=GetPrivateProfileIntW(L"HUD",L"StartupBanner",1,s.ini.c_str())!=0;
    load_hotkeys();
    s.dirty=false;publish_factor();
    log("CONFIG enabled=%d multiplier=%.3f valid=%d HUD=%d",s.enabled,s.factor,s.valid,s.hud_enabled);
    if(!s.valid)log("OFF: Multiplier must be a finite number from 0 to 1. Native factor 1 is retained.");
}
void save_config() {
    auto& s=*g_state;wchar_t factor[24];
    const int percent=static_cast<int>(std::lround(s.factor*100.0f));
    swprintf_s(factor,L"%d.%02d",percent/100,percent%100);
    const bool ok=WritePrivateProfileStringW(L"Wind",L"Multiplier",factor,s.ini.c_str())&&
        WritePrivateProfileStringW(L"Wind",L"Enabled",s.enabled?L"1":L"0",s.ini.c_str());
    s.dirty=false;if(!ok)log("WARNING: settings could not be saved (Windows error %lu)",GetLastError());
}
bool checked_site(std::uint32_t id, cdal_kind kind) {
    cdal_entry_info info{};info.struct_size=sizeof info;
    return cdal_lookup(id,&info)==CDAL_OK&&info.ok&&info.kind==kind&&
        (info.status==CDAL_STATUS_RESOLVED||info.status==CDAL_STATUS_VERIFIED)&&info.address!=0;
}
void install_wind() {
    auto& s=*g_state;
    cdal::Options options;options.allow_scan=false;
    if(!cdal::init(options)){s.feature.off("CDAL initialization failed");log("OFF: CDAL: %s",cdal::last_error().c_str());return;}
    log("CDAL runtime=%s database=%s matched=%d",cdal_library_version(),cdal::build().c_str(),cdal_build_matched());
    std::string reason;
    if(!s.feature.require({ids::Weather::GetDustIntensity,ids::Weather::DustClampedInput,ids::Weather::DustSecondPathMaximum},&reason)){
        log("OFF on CDAL build %s: required IDs unavailable: %s",cdal::build().c_str(),reason.c_str());return;
    }
    auto fail=[&](const std::string& why){s.feature.off(why);log("OFF: %s",why.c_str());};
    if(!cdal_build_matched()||!checked_site(ids::Weather::GetDustIntensity,CDAL_KIND_FUNCTION)||
       !checked_site(ids::Weather::DustClampedInput,CDAL_KIND_CODE)||!checked_site(ids::Weather::DustSecondPathMaximum,CDAL_KIND_CODE)){
        fail("Exact CDAL database with resolved/verified code sites is required; no guessed addresses used.");return;
    }
    bool first_changed=false,second_changed=false,entry_changed=false;
    const auto getter=cdal::address(ids::Weather::GetDustIntensity);
    const auto base_address=cdal::address(ids::Weather::DustClampedInput);
    const auto second_address=cdal::address(ids::Weather::DustSecondPathMaximum);
    const auto entry=cdal::hooks::read_original(getter,13,&entry_changed,&reason);
    const auto first=cdal::hooks::read_original(cdal::address(ids::Weather::DustClampedInput),19,&first_changed,&reason);
    const auto second=cdal::hooks::read_original(cdal::address(ids::Weather::DustSecondPathMaximum),5,&second_changed,&reason);
    constexpr std::uint8_t modern_entry[]={0x48,0x8b,0x41,0x38,0x41,0xb8,0x48,0x00,0x00,0x00,0x48,0x85,0xc0};
    constexpr std::uint8_t earlier_entry[]={0x48,0x8b,0x41,0x60,0x41,0xb8,0x48,0x00,0x00,0x00,0x48,0x85,0xc0};
    if(!kilroy::base_contract(first)||!kilroy::second_contract(second)||
       !(kilroy::prefix(entry,modern_entry)||kilroy::prefix(entry,earlier_entry))||
       !(getter<base_address&&base_address<second_address&&second_address-getter<256)){
        fail("Instruction contract changed or unreadable. Update CDAL/mod; no wind hooks installed. "+reason);return;
    }
    if(first_changed||second_changed||entry_changed){fail("A wind hook/patch already occupies the requested sites. Disable other wind mods first.");return;}
    const cdal::hooks::Options hook_options{kOwner,0};
    const auto native_options=hook_options.c();cdal_hook_handle handle=0;
    // Use CDAL's public C ABI so it publishes the assembly's next-slot BEFORE
    // enabling the hook. A post-install copy from FunctionHook::original() races.
    if(cdal_hook_function_id(ids::Weather::GetDustIntensity,reinterpret_cast<void*>(&KilroyWindThunk),
        &g_kilroy_next,&native_options,&handle)!=CDAL_OK){fail("Getter hook failed: "+cdal::last_error());return;}
    s.getter_hook=cdal::hooks::Handle(handle);
    s.ready.store(true);publish_factor();s.feature.on();
    log("READY: register-preserving wind result filter installed; effective factor=%.3f. Bindings are listed in HOTKEY lines.",g_kilroy_factor.load());
}
HWND foreground_game() {
    const HWND window=GetForegroundWindow();DWORD pid=0;GetWindowThreadProcessId(window,&pid);
    return pid==GetCurrentProcessId()?window:nullptr;
}
unsigned held_modifiers(){
    unsigned result=0;
    if(GetAsyncKeyState(VK_CONTROL)&0x8000)result|=kilroy::Control;
    if(GetAsyncKeyState(VK_MENU)&0x8000)result|=kilroy::Alt;
    if(GetAsyncKeyState(VK_SHIFT)&0x8000)result|=kilroy::Shift;
    if((GetAsyncKeyState(VK_LWIN)|GetAsyncKeyState(VK_RWIN))&0x8000)result|=8;
    return result;
}
void report() {
    const auto sample=kilroy::unpack_pair(g_kilroy_sample.load());
    log("LIVE factor=%.3f calls=%llu native=%.6g scaled=%.6g",g_kilroy_factor.load(),g_kilroy_hits.load(),sample[0],sample[1]);
}
DWORD WINAPI start(LPVOID) {
    try {
        g_state=new State;auto& s=*g_state;s.ini=sibling(L"KilroyDynamicWind.ini");s.log=sibling(L"KilroyDynamicWind.log");
        HMODULE pinned=nullptr;GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(&start),&pinned);
        log("START Kilroy's Dynamic Wind %s build %s. Waiting 20 seconds for game startup.",KILROY_VERSION,KILROY_BUILD_STRING);
        load_config();Sleep(20000);install_wind();
        const bool hud_ok=s.hud.init(g_module,[](const char* message){log("%s",message);});if(!hud_ok)log("HUD unavailable: Windows error %lu",GetLastError());
        kilroy::KeyRepeat less,more,reload,toggle;ULONGLONG next_report=GetTickCount64()+10000;
        bool welcomed=false;ULONGLONG focus_since=0;
        for(;;){
            MSG msg{};while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}
            const auto now=GetTickCount64();const HWND game=foreground_game();const bool focus=game!=nullptr;
            if(!focus)focus_since=0;else if(!focus_since)focus_since=now;
            bool changed=false;
            const auto modifiers=held_modifiers();
            const auto pressed=[&](kilroy::Action action){const auto& key=s.keys[action];return kilroy::chord_active(key,key.key&&(GetAsyncKeyState(key.key)&0x8000)!=0,modifiers,focus,s.keys_enabled&&s.keys_valid);};
            const bool down=less.press(pressed(kilroy::Less),now,true),up=more.press(pressed(kilroy::More),now,true);
            if(s.ready.load()&&(down!=up)){
                s.factor=kilroy::step_factor(s.factor,up?1:-1);s.enabled=true;s.valid=true;changed=true;
            }
            if(toggle.press(pressed(kilroy::Toggle),now)&&s.ready.load()){s.enabled=!s.enabled;changed=true;}
            if(reload.press(pressed(kilroy::Reload),now)){load_config();changed=true;less={};more={};toggle={};}
            if(changed){
                publish_factor();s.changed=now;s.dirty=s.valid;
                log("ADJUST enabled=%d configured=%.2f effective=%.2f",s.enabled,s.factor,g_kilroy_factor.load());
            }
            if((changed||less.was||more.was)&&s.hud_enabled&&hud_ok){
                s.hud.show(s.enabled?s.factor:1.0f,s.enabled,s.ready.load()&&s.valid,now);
                welcomed=true;
            }else if(!welcomed&&focus_since&&now-focus_since>=600&&s.hud_enabled&&hud_ok){
                welcomed=true;
                if(s.startup_banner)s.hud.welcome(g_kilroy_factor.load(),s.enabled,s.ready.load()&&s.valid,now);
            }
            if(s.dirty&&now-s.changed>500&&!less.was&&!more.was)save_config();
            if(s.hud_enabled&&hud_ok)s.hud.tick(game,now);else s.hud.hide();
            if(now>=next_report){report();next_report=now+60000;}
            Sleep(16);
        }
    }catch(const std::exception& error){
        if(g_state){g_kilroy_factor.store(1.0f);g_state->ready.store(false);g_state->hud.hide();}
        log("OFF: worker exception: %s",error.what());
    }catch(...){if(g_state){g_kilroy_factor.store(1.0f);g_state->ready.store(false);}log("OFF: unexpected worker failure");}
    return 0;
}
bool in_game_process() {
    wchar_t path[MAX_PATH*4]{};const DWORD n=GetModuleFileNameW(nullptr,path,MAX_PATH*4);
    if(!n||n>=MAX_PATH*4)return false;
    const wchar_t* name=path+n;while(name>path&&name[-1]!=L'\\'&&name[-1]!=L'/')--name;
    return CompareStringOrdinal(name,-1,L"CrimsonDesert.exe",-1,TRUE)==CSTR_EQUAL;
}
}
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,LPVOID) {
    if(reason==DLL_PROCESS_ATTACH&&in_game_process()){
        g_module=module;
        DisableThreadLibraryCalls(module);
        if(HANDLE thread=CreateThread(nullptr,0,start,nullptr,0,nullptr))CloseHandle(thread);
    }
    return TRUE;
}
