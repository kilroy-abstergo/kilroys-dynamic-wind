#include <windows.h>
#include <cdal/cdal.hpp>
#include <cdal/hooks.hpp>
#include <cdal/ids.hpp>
#include <array>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <string>
#include "hud.hpp"
#include "runtime_check.hpp"
static_assert(CDAL_API_VERSION==kilroy::requiredApi,"Review CDAL SDK updates before enabling them");
#include "wind_thunk.hpp"
#include "diagnostics.hpp"
#include "weather_mailbox.hpp"
#include "cmm_menu.hpp"
#include "wind_api.hpp"

namespace ids=cdal::ids;
namespace {
using namespace kilroy;
constexpr char kOwner[]="Kilroy's Dynamic Wind";
HMODULE g_module=nullptr;
WeatherMailbox& mailbox(){static WeatherMailbox m;return m;}
WindFeed feed;
struct State {
    Front front;
    WeatherSample observation;
    std::atomic<bool> ready{false};
    cdal::hooks::Handle getter_hook;
    cdal::Feature feature{kOwner,"Dynamic wind scaling"};
    fs::path dir,ini;
    Diagnostics diag;
    Settings cfg=recommended();
    bool panel=false,dirty=false,degraded=false,providerSeen=false,keysLoaded=false,reportPending=true;
    bool controllerHints=false;
    uint64_t changed=0,lastTick=0,lastHits=0,adjustments=0,saveAttempts=0;
    unsigned invalid=0,healthy=0;
    std::string session,gameVersion="unknown",database="unavailable",cdalVersion="unavailable",hookStatus="pending";
    std::string healthStatus="awaiting calls";
    WindDisplay display;
    unsigned cdalApi=0;
    WindIssue startupIssue=WindIssue::Missing;
    bool menuEnabled=true;
    bool hudOK=false;
    Hud hud;
    explicit State(fs::path folder):dir(std::move(folder)),ini(dir/L"KilroyDynamicWind.ini"),diag(dir/L"KilroyDynamicWind.log"){}
};
State* g_state=nullptr;
fs::path sibling(const wchar_t* name){
    wchar_t path[32768]{};const DWORD n=GetModuleFileNameW(g_module,path,32768);
    return fs::path(std::wstring(path,n)).parent_path()/name;
}
std::string game_version(){
    wchar_t path[32768]{};if(!GetModuleFileNameW(nullptr,path,32768))return "unknown";
    DWORD unused=0, size=GetFileVersionInfoSizeW(path,&unused);if(!size)return "unknown";
    std::vector<BYTE> bytes(size);if(!GetFileVersionInfoW(path,0,size,bytes.data()))return "unknown";
    VS_FIXEDFILEINFO* v=nullptr;UINT len=0;
    if(!VerQueryValueW(bytes.data(),L"\\",reinterpret_cast<void**>(&v),&len)||len<sizeof(*v))return "unknown";
    char s[80];sprintf_s(s,"%u.%u.%u.%u",HIWORD(v->dwFileVersionMS),LOWORD(v->dwFileVersionMS),HIWORD(v->dwFileVersionLS),LOWORD(v->dwFileVersionLS));return s;
}
void event(Level lv,const char* area,const char* id,const std::string& msg){
    if(g_state){g_state->diag.write(lv,area,id,msg);if(lv>=Level::Warning)g_state->reportPending=true;}
}
void log(const char* format,...){
    if(!g_state)return;
    char line[1200]{};va_list args;va_start(args,format);vsnprintf_s(line,sizeof(line),_TRUNCATE,format,args);va_end(args);
    const std::string msg=line;
    if(msg.rfind("OFF",0)==0){g_state->hookStatus=msg.find("occupies")!=std::string::npos?"conflict: another wind modification":"failed compatibility or dependency check";event(Level::Error,"COMPAT","KDW-E201",msg+"; action=native");}
    else if(msg.rfind("READY",0)==0){g_state->hookStatus="installed";event(Level::Info,"HOOK","KDW-I202",msg);}
    else if(msg.rfind("HUD ERROR",0)==0)event(Level::Warning,"HUD","KDW-W301",msg);
    else if(msg.rfind("HUD PRESENT",0)==0)event(Level::Debug,"HUD","KDW-D302",msg);
    else event(Level::Info,"COMPAT","KDW-I203",msg);
}
void publish_factor(){if(!g_state || !g_state->ready||!g_state->cfg.valid)g_kilroy_factor.store(1);}
void load_config(){
    auto& s=*g_state;auto cfg=read_settings(s.ini);
    if(!cfg.bindingsOK && s.keysLoaded){cfg.keys=s.cfg.keys;cfg.pads=s.cfg.pads;cfg.keysOn=s.cfg.keysOn;}
    else if(cfg.bindingsOK)s.keysLoaded=true;
    s.front={};s.cfg=cfg;s.diag.minimum=cfg.level;s.dirty=false;s.reportPending=true;s.panel=false;s.providerSeen=false;
    s.hud.bindings(hud_bindings(cfg.keys,cfg.pads,s.controllerHints),cfg.keysOn&&(cfg.bindingsOK||s.keysLoaded));
    event(cfg.valid?Level::Info:Level::Warning,"CONFIG",cfg.valid?"KDW-I101":"KDW-W101",
        std::string(cfg.valid?"loaded":"invalid configuration; using native until corrected")+" schema="+(cfg.legacy?"legacy":"2")+" mode="+mode_name(cfg.wind.mode));
    if(!cfg.bindingsOK)event(Level::Warning,"INPUT","KDW-W102",s.keysLoaded?"key conflict; keeping previous valid bindings":"invalid keys; input disabled, correct INI and restart");
    publish_factor();
}
bool checked_site(std::uint32_t id, cdal_kind kind) {
    cdal_entry_info info{};info.struct_size=sizeof info;
    return cdal_lookup(id,&info)==CDAL_OK&&info.ok&&info.kind==kind&&
        (info.status==CDAL_STATUS_RESOLVED||info.status==CDAL_STATUS_VERIFIED)&&info.address!=0;
}
void install_wind() {
    auto& s=*g_state;
    s.startupIssue=WindIssue::Database;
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
    s.startupIssue=WindIssue::Filter;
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
    if(first_changed||second_changed||entry_changed){s.startupIssue=WindIssue::Conflict;fail("A wind hook/patch already occupies the requested sites. Disable other wind mods first.");return;}
    const cdal::hooks::Options hook_options{kOwner,0};
    const auto native_options=hook_options.c();cdal_hook_handle handle=0;
    // Use CDAL's public C ABI so it publishes the assembly's next-slot BEFORE
    // enabling the hook. A post-install copy from FunctionHook::original() races.
    if(cdal_hook_function_id(ids::Weather::GetDustIntensity,reinterpret_cast<void*>(&KilroyWindThunk),
        &g_kilroy_next,&native_options,&handle)!=CDAL_OK){fail("Getter hook failed: "+cdal::last_error());return;}
    s.getter_hook=cdal::hooks::Handle(handle);
    s.startupIssue=WindIssue::None;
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

void support_report(){
    auto& s=*g_state;const auto& c=s.cfg;const auto issues=s.diag.issues();
    std::ostringstream json,plain;
    const auto add=[&](const char* k,const std::string& v){json<<"  "<<json_string(k)<<": "<<json_string(v)<<",\n";plain<<k<<": "<<v<<"\n";};
    json<<"{\n";add("mod",kOwner);add("version",KILROY_VERSION);add("build",KILROY_BUILD_STRING);
    add("identifier","atmosphere-" KILROY_VERSION "-b" KILROY_BUILD_STRING);add("session",s.session);
    add("game_file_version",s.gameVersion);add("cdal",s.cdalVersion);add("cdal_database",s.database);
    add("cdal_api",std::to_string(s.cdalApi));add("cdal_supported","0.9.1 / 0.9.2 (API 10)");
    add("wind_blocker",issue_name(s.display.issue));
    add("hook",s.hookStatus);add("health",s.healthStatus);add("weather",weather_name(s.display.field.kind));
    add("field_status",field_status_name(s.display.field.status));add("field_mask",mask_text(s.display.field));
    add("weather_override_count",s.display.field.status==FieldStatus::Live && s.observation.hasController?std::to_string(s.observation.overrides):"unavailable");
    add("pace",c.wind.curve.pace==2?"cinematic":c.wind.curve.pace==1?"steady":"classic");
    add("override_policy",c.wind.curve.cooperate?"yield":"keep scaling");
    add("override_bypass",s.display.yielding?"active":"inactive");
    add("target_percent",std::to_string(s.display.target));
    add("mode",mode_name(c.wind.mode));add("choice",c.automatic?"Auto":"explicit");add("schema",c.legacy?"legacy":"2");
    add("config",c.valid?"valid":"invalid, native");add("hud",!c.hud?"disabled":(s.hudOK?"initialized":"unavailable"));
    add("scope","Shared environmental wind/dust getter. Gameplay consumers and achievements unverified.");
    add("manual_percent",std::to_string(std::lround(100*c.wind.manual)));add("calm_percent",std::to_string(std::lround(100*c.wind.calm)));
    add("session_adjustment_steps",std::to_string(s.adjustments));add("native_calls",std::to_string(g_kilroy_hits.load()));
    add("effective_percent",std::to_string(std::lround(100*g_kilroy_factor.load())));
    json<<"  \"recent_issue_codes\": [";plain<<"Recent issue codes:";
    bool first=true;for(const auto& i:issues){if(!first)json<<", ";first=false;json<<json_string(i);plain<<" "<<i;}
    json<<"]\n}\n";plain<<"\n"; 
    const bool t=atomic_report(s.dir/L"KilroyDynamicWind-report.txt",plain.str());
    const bool j=atomic_report(s.dir/L"KilroyDynamicWind-report.json",json.str());
    s.reportPending=false;if(!t||!j)s.diag.write(Level::Warning,"REPORT","KDW-W501","cannot replace report; check folder permissions");
}
void sample_health(){
    auto& s=*g_state;const auto hits=g_kilroy_hits.load();
    if(hits==s.lastHits)return; // Pauses and menus do not prove a fault.
    s.lastHits=hits;auto pair=unpack_pair(g_kilroy_sample.load());
    bool ok=std::isfinite(pair[0])&&std::isfinite(pair[1])&&pair[0]>=0&&pair[1]>=0&&pair[1]<=pair[0]+0.0001f;
    if(ok){s.invalid=0;s.healthy=std::min(s.healthy+1,3u);}
    else{s.healthy=0;s.invalid=std::min(s.invalid+1,3u);}
    if(s.invalid==3 && !s.degraded){s.degraded=true;s.healthStatus="suspended: invalid samples";event(Level::Warning,"HEALTH","KDW-W204","three invalid active samples; using native");}
    if(s.healthy==3 && s.degraded){s.degraded=false;event(Level::Info,"HEALTH","KDW-I205","three valid active samples; processing resumed");s.reportPending=true;}
    if(ok&&!s.degraded&&s.healthStatus!="receiving valid samples"){s.healthStatus="receiving valid samples";s.reportPending=true;}
}
void tick_engine(uint64_t now,const WeatherSample& w){
    auto& s=*g_state; auto& c=s.cfg;
    const auto field=field_state(w,now);
    if(observe_weather(c,s.providerSeen,field.kind)){
        s.reportPending=true;
        event(Level::Info,"MODE","KDW-I402","Auto selected Adaptive from a valid field weather mask");
    }
    const bool operational=s.ready && c.valid && !s.degraded && s.menuEnabled;
    const auto command=s.front.resolve(c.wind,operational,w,now);
    const double dt=s.lastTick?double(now-s.lastTick)/1000.0:0.0;
    const float applied=advance(g_kilroy_factor.load(),command,dt,c.wind.mode==Mode::Adaptive?c.wind.curve.pace:0);
    g_kilroy_factor.store(applied,std::memory_order_release);
    auto view=wind_display(c.wind,field,command,applied,operational,c.automatic);
    view.issue=!s.ready?s.startupIssue:!c.valid?WindIssue::Settings:s.degraded?WindIssue::Health:
               !s.menuEnabled?WindIssue::Disabled:WindIssue::None;
    view.yielding=operational && yielding(c.wind,w,now);
    view.transition=s.front.pending!=s.front.current;
    feed.update(now,view,w,command,applied);
    s.observation=w;
    if(!s.lastTick || view.issue!=s.display.issue || !(field==s.display.field) || view.yielding!=s.display.yielding ||
        view.transition!=s.display.transition || (view.actual==view.target && s.display.actual!=view.actual)){
        event(Level::Info,"WEATHER","KDW-I401",weather_event(view));
        s.reportPending=true;
    }
    s.lastTick=now;
    s.display=view;
}
DWORD WINAPI start(LPVOID){
    try{
        g_state=new State(sibling(L"KilroyDynamicWind.ini").parent_path());auto& s=*g_state;
        HMODULE pinned=nullptr;
        if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,reinterpret_cast<LPCWSTR>(&start),&pinned))return 0;
        FILETIME ft{};GetSystemTimeAsFileTime(&ft);s.session=std::to_string((uint64_t(ft.dwHighDateTime)<<32)|ft.dwLowDateTime);
        s.gameVersion=game_version();
        event(Level::Info,"BOOT","KDW-I001",std::string(kOwner)+" " KILROY_VERSION " build " KILROY_BUILD_STRING " session="+s.session+" game="+s.gameVersion);
        load_config();Sleep(20000);
        // A missing or ABI-incompatible dependency leaves the ASI in UI/diagnostic-only mode.
        // Keep the verified runtime loaded for the full lifetime of the wind filter.
        const auto cdalModule=LoadLibraryExW(sibling(L"cdal.dll").c_str(),nullptr,
            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        const auto runtime=inspect_runtime(cdalModule);
        s.cdalVersion=runtime.version;s.cdalApi=runtime.api;s.startupIssue=runtime.issue;
        if(runtime.issue==WindIssue::None){
            install_wind();
            s.database=cdal::build();
            if(s.database.empty())s.database="unavailable";
        }else log("OFF: %s. Need CDAL 0.9.1 or 0.9.2 with API 10. Found %s, API %u",
            issue_name(runtime.issue),runtime.version.c_str(),runtime.api);
        s.hudOK=s.hud.init(g_module,[](const char* line){log("%s",line);});
        if(!s.hudOK)event(Level::Warning,"HUD","KDW-W303","overlay initialization failed; INI controls remain available");
        event(Level::Info,"BOOT","KDW-I004",s.ready?"wind filter ready":"native fallback active");
        WindMenu menu;
        menu.game_directory(s.ini.parent_path());
        menu.sync(s.cfg,s.providerSeen);
        std::array<KeyRepeat,ActionCount> keys{};
        uint64_t healthAt=0,reportAt=0,lastReport=0,focusedSince=0;bool welcomed=false;
        std::array<bool,256> held{};
        for(;;){
            MSG msg{};while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}
            const auto now=GetTickCount64();HWND game=foreground_game();const auto w=mailbox().get();
            if(menu.connect(now))event(Level::Info,"MENU","KDW-I601",menu.icons_ready() ?
                "registered with Crimson Mod Menu; slider icons attached" : "registered with Crimson Mod Menu; using text sliders");
            const bool enabled=menu.enabled(now);
            if(enabled!=s.menuEnabled){s.menuEnabled=enabled;s.panel=false;s.hud.dismiss();s.reportPending=true;}
            if(!game){focusedSince=0;if(s.panel){s.panel=false;s.hud.dismiss();}}
            else if(!focusedSince)focusedSince=now;
            const auto mods=held_modifiers();
            std::array<bool,ActionCount> pressed{};
            // Chords with the same primary key are latched until primary release.
            // Releasing Shift before F10 must not open the panel after cycling.
            std::array<bool,256> physical{};
            for(const auto& key:s.cfg.keys)if(key.key)physical[key.key]=(GetAsyncKeyState(key.key)&0x8000)!=0;
            const auto padEvents=menu.take_pad_events();
            bool allowed=game && s.menuEnabled && !menu.menu_open() && s.cfg.keysOn && (s.cfg.bindingsOK||s.keysLoaded) && !(fresh(w,now)&&!w.safe);
            GUITHREADINFO gui{sizeof(gui)};
            if(game && GetGUIThreadInfo(GetWindowThreadProcessId(game,nullptr),&gui)){
                if(gui.flags&(GUI_INMENUMODE|GUI_POPUPMENUMODE|GUI_SYSTEMMENUMODE))allowed=false;
                if(gui.hwndFocus){wchar_t cls[64]{};GetClassNameW(gui.hwndFocus,cls,64);
                    if(!_wcsicmp(cls,L"Edit")||!_wcsnicmp(cls,L"RichEdit",8))allowed=false;}
            }
            for(size_t i=0;i<keys.size();++i){const auto& k=s.cfg.keys[i];
                bool on=chord_active(k,physical[k.key],mods,allowed,true);
                pressed[i]=keys[i].press(on&&(!held[k.key]||keys[i].was),now,i==Less||i==More) ||
                           (allowed && (padEvents & (1u<<i)));}
            held=physical;
            if(std::any_of(pressed.begin(),pressed.end(),[](bool active){return active;}) &&
               s.controllerHints!=(padEvents!=0)){
                s.controllerHints=padEvents!=0;
                s.hud.bindings(hud_bindings(s.cfg.keys,s.cfg.pads,s.controllerHints),s.cfg.keysOn);
            }
            bool change=false,show=false;
            if(pressed[Reload]){load_config();keys={};s.hud.dismiss();show=true;}
            else if(pressed[Panel]&&s.cfg.hud){s.panel=!s.panel;if(!s.panel)s.hud.dismiss();show=s.panel;}
            else if(s.cfg.valid){
                auto& c=s.cfg;
                if(pressed[Defaults]){c.wind=recommended().wind;c.automatic=true;s.providerSeen=false;change=true;}
                else if(pressed[Cycle]){select_mode(c,next_mode(c.wind.mode));change=true;}
                else if(pressed[Toggle]){compare_native(c,s.providerSeen);change=true;}
                else if(pressed[Less]!=pressed[More] && s.ready){
                    auto prev=c.wind;adjust(c.wind,pressed[More]?1:-1);
                    change=prev.mode!=c.wind.mode||prev.manual!=c.wind.manual||prev.calm!=c.wind.calm;
                    if(change){++s.adjustments;c.automatic=false;}show=true;
                }
            }
            if(menu.sync(s.cfg,s.providerSeen)){
                change=true;
                if(menu.shortcuts_changed()){
                    keys={}; s.keysLoaded=true;
                    s.hud.bindings(hud_bindings(s.cfg.keys,s.cfg.pads,s.controllerHints),s.cfg.keysOn);
                }
                event(Level::Info,"MENU","KDW-I602","applied F5 settings");
            }
            menu.refresh(now);
            if(change){s.front={};s.changed=now;s.dirty=true;s.saveAttempts=0;s.reportPending=true;show=true;
                if(pressed[Cycle]||pressed[Toggle]||pressed[Defaults])event(Level::Info,"MODE","KDW-I403",mode_name(s.cfg.wind.mode));}
            if(now>=healthAt){sample_health();healthAt=now+500;}
            tick_engine(now,w);
            if(s.cfg.hud&&s.hudOK)s.hud.presentation(s.display,s.panel);
            if(show||s.panel||keys[Less].was||keys[More].was){
                if(s.cfg.hud&&s.hudOK){s.hud.show(now);welcomed=true;}
            }else if(!welcomed&&focusedSince&&now-focusedSince>=600){
                welcomed=true;if(s.cfg.welcome&&s.cfg.hud&&s.hudOK){s.hud.welcome(now);}
            }
            if(s.dirty && now-s.changed>=(s.saveAttempts?10000:600) && !keys[Less].was&&!keys[More].was){
                if(persist_settings(s.ini,s.cfg)){s.dirty=false;s.cfg.legacy=false;event(Level::Info,"CONFIG","KDW-I103",std::string("saved mode=")+mode_name(s.cfg.wind.mode)+" steps="+std::to_string(s.adjustments));}
                else {s.changed=now;++s.saveAttempts;if(s.saveAttempts==1)event(Level::Warning,"CONFIG","KDW-W104","atomic save failed; original retained; retry in ten seconds");}
            }
            if(s.menuEnabled&&s.cfg.hud&&s.hudOK)s.hud.tick(game,now);else s.hud.hide();
            if(now>=reportAt){event(Level::Debug,"HEALTH","KDW-D206",s.healthStatus+" calls="+std::to_string(g_kilroy_hits.load()));
                event(Level::Trace,"ENGINE","KDW-T404","effective factor="+std::to_string(g_kilroy_factor.load()));reportAt=now+60000;s.reportPending=true;}
            if(s.reportPending && (!lastReport||now-lastReport>=2500)){support_report();lastReport=now;}
            Sleep(game?16:100);
        }
    }catch(...){g_kilroy_factor.store(1);if(g_state){g_state->ready=false;g_state->hud.hide();event(Level::Critical,"BOOT","KDW-C001","worker stopped; native fallback");}}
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
extern "C" __declspec(dllexport) void __cdecl KilroyPublishWorldV1(unsigned mask,unsigned state) noexcept {
    try{mailbox().put({GetTickCount64(),state==1?mask:0,state!=0});}catch(...){}
}

extern "C" __declspec(dllexport) void __cdecl KilroyPublishWorldV2(unsigned mask,unsigned state,unsigned controller,unsigned overrides) noexcept {
    try{const bool known=state==1 && controller==1;
        mailbox().put({GetTickCount64(),state==1?mask:0,state!=0,known,known?overrides:0});}catch(...){}
}
extern "C" __declspec(dllexport) int __cdecl KilroyReadWindV1(KilroyWindV1* out,uint32_t bytes) noexcept {
    return feed.read(out,bytes,GetTickCount64());
}
