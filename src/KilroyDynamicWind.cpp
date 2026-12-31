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
static_assert(CDAL_API_VERSION==kilroy::requiredApi || CDAL_API_VERSION==11,"Review CDAL SDK updates before enabling them");
#include "wind_thunk.hpp"
#include "diagnostics.hpp"
#include "profile_io.hpp"
#include "cmm_menu.hpp"
#include "wind_api.hpp"
#include "weather_trace.hpp"
#include "wind_alerts.hpp"
#include "wind_drive.hpp"
#include "adaptive_rise.hpp"
#include "wind_input.hpp"
#include "travel_resume.hpp"
#include "switch_4014.hpp"
#include "adaptive_watch.hpp"
#include "smart_adaptive.hpp"

namespace ids=cdal::ids;
namespace {
using namespace kilroy;
// Published by the matching reader. These fields are diagnostic only.
std::atomic<unsigned> travelReason{0},travelReady{0},travelJoins{0},travelHits{0};
constexpr char kOwner[]="Kilroy's Dynamic Wind";
HMODULE g_module=nullptr;
WeatherMailbox& mailbox(){static WeatherMailbox m;return m;}
WindFeed feed;
struct State {
    Front front;
    WindDrive drive;
    DryRise rise;
    EditWindow editWindow;
    uint64_t riseHits=0;
    WeatherSample observation;
    unsigned switchCount=0,fieldRecoveries=0;
    Gate lastGate=Gate::Normal;
    ReaderFiles files;
    ReaderState reader=ReaderState::Unverified;
    AdaptiveHistory adaptiveHistory;
    AdaptiveWatch watch;
    SmartAdaptive smart;
    uint64_t wetUsed=0,wetOverride=0,wetMissing=0;
    uint64_t nextFileCheck=0;
    std::string readerVersion="unknown";
    bool readerMismatch=false;
    // Bounded session history, serialised only when a report is due.
    struct Entry {const char* reason=nullptr;uint64_t when=0;unsigned mask=0;};
    Entry recent[5]{};
    unsigned recentCount=0;
    void remember(const char* reason,uint64_t now,unsigned mask){
        recent[recentCount++%5]={reason,now,mask};reportPending=true;
    }
    WeatherLogGate weatherLog;
    WeatherTrace weatherTrace;
    Monitor monitor;
    bool backupFailed=false;
    uint64_t submittedIncident=0,savedIncident=0;
    std::atomic<bool> ready{false};
    cdal::hooks::Handle getter_hook;
    cdal::Feature feature{kOwner,"Dynamic wind scaling"};
    fs::path dir,ini;
    Diagnostics diag;
    Settings cfg=recommended();
    SettingsRevision revision;
    const Dispatch dispatch;
    DiskTask<ProfileRequest> profile;
    DiskTask<ReaderCheck> fileCheck;
    uint64_t edit=0,saveWaitAt=0;
    bool reloadAfterSave=false,recoverySession=false;
    bool policyOnly=false;
    ProfileNotice notice=ProfileNotice::None;
    TravelWait travelWait;
    unsigned lastJoined=0;
    bool panel=false,dirty=false,degraded=false,providerSeen=false,keysLoaded=false,reportPending=true;
    bool controllerHints=false;
    uint64_t saveAt=0,saveDeadline=0,readAt=0,reportRetryAt=0,lastTick=0,lastHits=0,adjustments=0,saveAttempts=0;
    uint64_t reportSequence=0,hudRetryAt=0,lastReport=0;
    ReportWriter reportWriter;
    unsigned invalid=0,healthy=0;
    uint64_t lastHealthPair=0;
    std::string session,gameVersion="unknown",database="unavailable",cdalVersion="unavailable",hookStatus="pending";
    std::string healthStatus="awaiting calls";
    WindDisplay display;
    unsigned cdalApi=0;
    WindSupport windSupport;
    const char* missingExport="";
    const char* bsxChecked="unknown";
    WindIssue startupIssue=WindIssue::Missing;
    bool menuEnabled=true;
    bool hudOK=false;
    Hud hud;
    explicit State(fs::path folder,Dispatch io=Dispatch::Background):dir(std::move(folder)),ini(dir/L"KilroyDynamicWind.ini"),diag(dir/L"KilroyDynamicWind.log"),dispatch(io){}
};
State* g_state=nullptr;
fs::path sibling(const wchar_t* name){
    wchar_t path[32768]{};const DWORD n=GetModuleFileNameW(g_module,path,32768);
    return fs::path(std::wstring(path,n)).parent_path()/name;
}
std::string binary_version(const wchar_t* path){
    DWORD unused=0, size=GetFileVersionInfoSizeW(path,&unused);if(!size)return "unknown";
    std::vector<BYTE> bytes(size);if(!GetFileVersionInfoW(path,0,size,bytes.data()))return "unknown";
    VS_FIXEDFILEINFO* v=nullptr;UINT len=0;
    if(!VerQueryValueW(bytes.data(),L"\\",reinterpret_cast<void**>(&v),&len)||len<sizeof(*v))return "unknown";
    char s[80];sprintf_s(s,"%u.%u.%u.%u",HIWORD(v->dwFileVersionMS),LOWORD(v->dwFileVersionMS),HIWORD(v->dwFileVersionLS),LOWORD(v->dwFileVersionLS));return s;
}
std::string game_version(){
    wchar_t path[32768]{};
    return GetModuleFileNameW(nullptr,path,32768)?binary_version(path):"unknown";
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
void native_filter() noexcept {
    g_kilroy_rise_limit.store(DryRise::open);
    g_kilroy_peak_input.store(0);
    g_kilroy_factor.store(1);
}
void publish_factor(){if(!g_state || !g_state->ready||!g_state->cfg.valid)native_filter();}
void queue_save(uint64_t now){
    auto& s=*g_state;
    s.policyOnly=false; // a real edit supersedes any passive upgrade
    // A real edit always takes precedence over passive shortcut repair.
    if(s.cfg.valid)s.readAt=0;
    // Edits during a failed write update the queued value, not the retry deadline.
    if(s.notice==ProfileNotice::InvalidSave)s.notice=ProfileNotice::None;
    // Coalesce taps, but a held key or repeated edits must not postpone a
    // write forever. An I/O retry keeps its original backoff even when held.
    ++s.edit;
    if(!s.dirty || !s.saveDeadline)s.saveDeadline=now+2000;
    if(!s.saveAttempts)s.saveAt=std::min(now+200,s.saveDeadline);
    s.dirty=true;s.reportPending=true;
}
void flag_conflict(){
    auto& s=*g_state;
    s.notice=ProfileNotice::Conflict;
    event(Level::Warning,"CONFIG","KDW-W106","INI changed externally; keeping session values until explicit reload");
}
// A completion advances the file revision even if the user has made more
// edits. It may only acknowledge the exact generation that was submitted.
bool finish_save(State& s,ProfileRequest& job,uint64_t now){
    s.saveWaitAt=0;
    const bool latest=job.edit==s.edit;
    const bool explicitSave=s.reloadAfterSave;
    s.reloadAfterSave=false;
    s.reportPending=true;
    if(job.issue==SaveIssue::None){
        s.backupFailed=!job.backupOK;
        if(!job.backupOK)event(Level::Warning,"CONFIG","KDW-W108","INI saved but recovery copy could not be updated");
        if(explicitSave)s.nextFileCheck=0;
        s.revision=std::move(job.disk);
        if(!job.policyOnly)s.cfg.legacy=false;
        s.cfg.needsSmartDefault=false;s.policyOnly=false;
        if(job.policyOnly)event(Level::Info,"CONFIG","KDW-I109","Smart default recorded for this profile");
        s.saveAttempts=0;s.notice=ProfileNotice::None;
        s.dirty=!latest;
        if(!latest){
            // The older revision is now safe to build on. Do not wait out
            // the old retry after an in-flight slider or menu change.
            s.saveAt=now;
            if(explicitSave){s.saveDeadline=now;s.reloadAfterSave=true;}
        }else if(explicitSave)s.panel=false;
        event(Level::Info,"CONFIG","KDW-I103",std::string("saved mode=")+mode_name(job.settings.wind.mode)+" steps="+std::to_string(s.adjustments));
        return latest;
    }
    if(job.issue==SaveIssue::Conflict){flag_conflict();return false;}
    if(job.issue==SaveIssue::Invalid){
        if(!latest){s.notice=ProfileNotice::None;s.saveAttempts=0;s.saveAt=now;return false;}
        s.notice=s.cfg.bindingsOK?ProfileNotice::InvalidSave:ProfileNotice::Bindings;
        event(Level::Warning,"CONFIG","KDW-W107","settings not written; check INI values and shortcuts");
        return false;
    }
    s.notice=ProfileNotice::Retry;
    s.saveAt=now+(s.saveAttempts==0?1000:s.saveAttempts==1?3000:10000);
    if(s.saveAttempts++==0)event(Level::Warning,"CONFIG","KDW-W104","save failed; original retained; retry scheduled");
    return false;
}
// Initial reads fail closed. A failed or superseded read cannot replace
// the last good profile or consume an edit accepted after it started.
bool finish_read(State& s,ProfileRequest& job,uint64_t now){
    if(job.edit!=s.edit)return false;
    const bool reload=job.op==ProfileOp::Reload;
    const bool repair=job.op==ProfileOp::Recover && s.cfg.valid && !s.cfg.bindingsOK;
    auto& cfg=job.settings;
    auto& disk=job.disk;
    const auto issue=job.issue;
    if(repair && (!cfg.valid || !cfg.bindingsOK || !disk.exists)){
        // Bad shortcuts can disable input. Keep the working wind profile
        // while checking for a fully repaired file, never adopt partial edits.
        s.readAt=now+10000;
        return false;
    }
    s.nextFileCheck=0;s.reportPending=true;
    if(reload)s.reportRetryAt=0;
    // Only a clean first launch may create defaults for a missing file. A file
    // can briefly disappear while an editor is repairing an invalid profile.
    if(s.readAt && cfg.valid && !disk.exists && !job.recovered){
        s.readAt=now+10000;
        return false;
    }
    if(reload && (!cfg.valid || (!cfg.bindingsOK && s.keysLoaded) || ((s.revision.exists || s.recoverySession) && !disk.exists))){
        if(!s.cfg.valid && !job.offer && s.notice==ProfileNotice::BackupAvailable)s.notice=ProfileNotice::StartupInvalid;
        if(!s.recoverySession && !s.readAt && (!s.dirty || s.notice==ProfileNotice::None))s.notice=ProfileNotice::ReloadFailed;
        event(Level::Warning,"CONFIG","KDW-W105","reload rejected; kept current profile and pending changes");
        return false;
    }
    // Auto is a policy, not the effective mode. Once promoted, a reload of
    // Auto cannot let an expired reader silently turn scaling back on.
    const bool keepAdaptive=(reload || repair) && cfg.automatic && s.cfg.valid && s.cfg.automatic &&
                            s.cfg.wind.mode==Mode::Adaptive && s.providerSeen;
    if(keepAdaptive)cfg.wind.mode=Mode::Adaptive;
    s.recoverySession=job.recovered;
    const auto notice=job.recovered?ProfileNotice::Recovered:job.offer?ProfileNotice::BackupAvailable:
                      issue==SaveIssue::Io?ProfileNotice::StartupRetry:!cfg.valid?ProfileNotice::StartupInvalid:
                      !cfg.bindingsOK?ProfileNotice::Bindings:ProfileNotice::None;
    const bool repeatedRead=s.readAt && s.notice==notice;
    // Rechecking the same damaged disk profile must not close the
    // recovery prompt or silently change the meaning of the next chord.
    const bool keepPrompt=s.panel && !reload && repeatedRead && !cfg.valid &&
        notice==ProfileNotice::BackupAvailable && cfg.hud && cfg.keysOn &&
        cfg.bindingsOK && cfg.keys==s.cfg.keys;
    s.readAt=cfg.valid && cfg.bindingsOK?0:now+10000;
    s.notice=notice;
    s.revision=std::move(disk);
    s.keysLoaded=cfg.bindingsOK;
    s.cfg=cfg;s.diag.minimum=cfg.valid?cfg.level:Level::Info;
    s.dirty=false;s.reloadAfterSave=false;s.saveAttempts=0;s.panel=keepPrompt;s.providerSeen=keepAdaptive;
    s.policyOnly=false;
    if(cfg.valid && cfg.bindingsOK && cfg.needsSmartDefault && s.revision.exists && !job.recovered){
        queue_save(now);
        s.policyOnly=true;
    }
    if(!cfg.valid)s.controllerHints=false;
    s.hud.bindings(hud_bindings(cfg.keys,cfg.pads,s.controllerHints),cfg.keysOn&&cfg.bindingsOK);
    if(!repeatedRead){
        event(cfg.valid?Level::Info:Level::Warning,"CONFIG",cfg.valid?"KDW-I101":"KDW-W101",
            std::string(cfg.valid?"loaded":issue==SaveIssue::Io?"cannot read configuration; retry scheduled":"invalid configuration; using native and retrying")+
            " schema="+(cfg.legacy?"legacy":"2")+" mode="+mode_name(cfg.wind.mode));
        if(cfg.valid && !cfg.bindingsOK)event(Level::Warning,"INPUT","KDW-W102","invalid keys; input disabled, correct INI or use the menu");
    }
    publish_factor();
    return cfg.valid;
}
// Read the boot profile before activation. After that every INI operation,
// including optional reloads and automatic repair, shares one ordered background channel.
// Deterministic time-based fixtures may opt into inline completion.
bool request_profile(State& s,ProfileOp op,uint64_t now){
    if(s.profile.busy())return false;
    ProfileRequest job{op,s.edit,s.ini,{},{}};
    job.allowRecovery=op==ProfileOp::Reload && !s.cfg.valid && s.notice==ProfileNotice::BackupAvailable;
    if(op==ProfileOp::Save && s.recoverySession)return false;
    if(op==ProfileOp::Save){
        job.settings=s.cfg;
        job.policyOnly=s.policyOnly;
        job.disk=s.revision;
        s.saveDeadline=0;
    }
    if(op==ProfileOp::Startup || s.dispatch==Dispatch::Inline)job.execute();
    else{
        if(s.profile.submit(std::move(job))){
            if(op==ProfileOp::Save)s.saveWaitAt=now+2000;
            return false;
        }
        // Scheduling failed before the request could run. Use the same
        // recovery policy as an inaccessible profile, never block the loop.
        job.issue=SaveIssue::Io;
        job.settings.valid=job.settings.bindingsOK=false;
    }
    return op==ProfileOp::Save?finish_save(s,job,now):finish_read(s,job,now);
}
bool load_config(uint64_t now,bool reload=false){
    auto& s=*g_state;
    if(reload && !s.recoverySession && s.dirty && s.notice!=ProfileNotice::Conflict && s.notice!=ProfileNotice::InvalidSave){
        // Reload while editing is a checkpoint. A repeat while that checkpoint
        // is pending is never confirmation to overwrite an external change.
        s.reloadAfterSave=true;
        s.saveAt=s.saveDeadline=now;
        s.reportRetryAt=0;
        return request_profile(s,ProfileOp::Save,now);
    }
    if(s.profile.busy())return false;
    if(!reload && s.readAt && s.dirty){s.readAt=0;return false;}
    return request_profile(s,reload?ProfileOp::Reload:s.readAt?ProfileOp::Recover:ProfileOp::Startup,now);
}
struct ProfileUpdate {bool reset=false,show=false;};
ProfileUpdate poll_profile(State& s,WindMenu& menu,uint64_t now){
    auto job=s.profile.poll();
    if(!job){
        if(s.saveWaitAt && now>=s.saveWaitAt && s.notice==ProfileNotice::None){
            s.notice=ProfileNotice::Saving;s.reportPending=true;s.saveWaitAt=0;
            return {false,true};
        }
        return {};
    }
    const auto prior=s.notice;
    const bool saving=job->op==ProfileOp::Save;
    const bool explicitAction=saving?s.reloadAfterSave:job->op==ProfileOp::Reload;
    const bool applied=saving?finish_save(s,*job,now):finish_read(s,*job,now);
    if(applied && explicitAction)menu.finish_reload();
    return {applied && (!saving || explicitAction),explicitAction || (prior!=s.notice && s.notice!=ProfileNotice::None)};
}
bool service_save(uint64_t now,bool held){
    auto& s=*g_state;
    if(!s.dirty || s.recoverySession || s.profile.busy() || now<s.saveAt || (held && !s.saveAttempts && now<s.saveDeadline) ||
       s.notice==ProfileNotice::Conflict || s.notice==ProfileNotice::InvalidSave ||
       (s.notice==ProfileNotice::Bindings && !s.cfg.bindingsOK))return false;
    const auto prior=s.notice;
    request_profile(s,ProfileOp::Save,now);
    return s.notice!=prior && s.notice!=ProfileNotice::None;
}
// Drain committed F5 edits before sampling shortcuts. A save followed
// immediately by Reload must go through the same conflict guard as slider taps.
bool consume_menu(WindMenu& menu,uint64_t now){
    auto& s=*g_state;
    const auto prior=s.cfg.wind;
    if(!menu.sync(s.cfg,s.providerSeen))return false;
    s.drive.edit.observe(prior,s.cfg.wind);
    if(menu.shortcuts_changed()){
        s.keysLoaded=true;
        s.hud.bindings(hud_bindings(s.cfg.keys,s.cfg.pads,s.controllerHints),s.cfg.keysOn);
    }
    queue_save(now);
    event(Level::Info,"MENU","KDW-I602","applied F5 settings");
    return true;
}
bool reload_profile(WindMenu& menu,uint64_t now,bool protectEdits){
    // A fresh save or a warning that just appeared cannot confirm a discard.
    const auto notice=g_state->notice;
    if(protectEdits && (notice==ProfileNotice::Conflict || notice==ProfileNotice::InvalidSave))return false;
    // A repeated press during an existing read does not start a second
    // request. Preserve the boundary between old drafts and later edits.
    if(!g_state->profile.busy() || (g_state->dirty && !g_state->reloadAfterSave))menu.mark_reload();
    if(!load_config(now,true))return false;
    menu.finish_reload();
    return true;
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
    const auto stamp=[&](){
        const auto* name=cdal_build_name();
        const bool matched=cdal_build_matched()!=0;
        const auto flags=cdal_build_flags();
        s.database=name && *name?name:"unavailable";
        s.bsxChecked=matched?((flags & CDAL_BUILD_BSX_CHECKED)?"yes":"no"):"unknown";
        return DatabaseStamp{matched,name?name:"",flags};
    };
    constexpr uint32_t requiredWindData[]={ids::Weather::GetDustIntensity,ids::Weather::DustClampedInput,
                                          ids::Weather::DustSecondPathMaximum};
    s.windSupport=check_wind_data(requiredWindData,stamp,
        [](uint32_t id){return cdal_build_supports(id,0)!=0;},CDAL_BUILD_HAS_VALUES);
    if(s.windSupport.ready && s.gameVersion!="unknown" && s.gameVersion!=s.database)
        s.windSupport={"executable_version_mismatch"};
    if(!s.windSupport.ready){
        s.feature.off("Wind data unavailable on this game build");
        log("OFF: CDAL database %s (%s). Install the matching CDAL data and restart.",
            s.database.c_str(),s.windSupport.status);
        return;
    }
    log("CDAL runtime=%s database=%s matched=1",s.cdalVersion.c_str(),s.database.c_str());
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
    handoff::prepare(s.gameVersion);
    log("READY: register-preserving wind result filter installed; effective factor=%.3f. Bindings are listed in HOTKEY lines.",g_kilroy_factor.load());
}
HWND foreground_game() {
    const HWND window=GetForegroundWindow();DWORD pid=0;GetWindowThreadProcessId(window,&pid);
    return pid==GetCurrentProcessId()?window:nullptr;
}
// Only a visible, already offered recovery panel can repurpose Compare.
// A normal comparison, a hidden HUD or a newly reported failure cannot
// consume the companion. Its contents are checked again on the disk worker.
bool backup_confirmed(const State& s,bool visible,const Actions& pressed) noexcept {
    return pressed[Toggle] && !s.cfg.valid && s.notice==ProfileNotice::BackupAvailable &&
        s.display.issue==WindIssue::Settings && s.display.notice==ProfileNotice::BackupAvailable &&
        s.panel && visible && s.cfg.hud && s.cfg.keysOn && s.cfg.bindingsOK &&
        !s.cfg.keys[Reload].key && s.cfg.keys[Panel].key && s.cfg.keys[Toggle].key;
}
bool key_is_down(int key){return (GetAsyncKeyState(key)&0x8000)!=0;}
unsigned held_modifiers(){
    unsigned result=0;
    if(GetAsyncKeyState(VK_CONTROL)&0x8000)result|=kilroy::Control;
    if(GetAsyncKeyState(VK_MENU)&0x8000)result|=kilroy::Alt;
    if(GetAsyncKeyState(VK_SHIFT)&0x8000)result|=kilroy::Shift;
    if((GetAsyncKeyState(VK_LWIN)|GetAsyncKeyState(VK_RWIN))&0x8000)result|=8;
    return result;
}

ReportPair capture_report(){
    auto& s=*g_state;const auto& c=s.cfg;const auto issues=s.diag.issues();
    std::ostringstream json,plain;
    const auto add=[&](const char* k,const std::string& v){json<<"  "<<json_string(k)<<": "<<json_string(v)<<",\n";plain<<k<<": "<<v<<"\n";};
    json<<"{\n";add("mod",kOwner);add("version",KILROY_VERSION);add("build",KILROY_BUILD_STRING);
    add("identifier","atmosphere-" KILROY_VERSION "-b" KILROY_BUILD_STRING);add("session",s.session);
    // The files are promoted separately. Pair by session + report_sequence
    // to spot an older companion report while one path is locked.
    add("report_sequence",std::to_string(++s.reportSequence));
    add("release_channel",KILROY_RELEASE_CHANNEL);
    add("profile_source",s.recoverySession?"verified_session_copy":!s.cfg.valid?"unavailable":
        s.revision.exists?"primary_ini":"defaults");
    add("profile_write_policy",s.recoverySession?"repair_before_saving":!s.cfg.valid?"native_until_valid":
        s.notice==ProfileNotice::Conflict?"paused_external_change":
        !s.cfg.bindingsOK?"check_bindings":s.notice==ProfileNotice::InvalidSave?"check_values":
        s.notice==ProfileNotice::Retry?"retrying":s.dirty?"pending":"idle");
    add("game_file_version",s.gameVersion);add("cdal",s.cdalVersion);add("cdal_database",s.database);
    add("cdal_api",std::to_string(s.cdalApi));add("cdal_supported","API 10+ with required exports");
    add("cdal_missing_export",s.missingExport);
    add("cdal_wind_data",s.windSupport.status);
    add("cdal_missing_wind_id",s.windSupport.missing?std::to_string(s.windSupport.missing):"");
    add("cdal_bsx_checked",s.bsxChecked);
    add("patch_status",patch_status(s.display.issue,s.windSupport,s.bsxChecked));
    add("patch_action",patch_action(s.display.issue,s.windSupport,s.bsxChecked));
    add("bsx_startup_evidence",startup_name(s.files.startup));
    add("travel_module",s.files.travelLoaded?"SimpleCinematicTravel.asi loaded":"not observed by name");
    add("wind_shortcuts",!s.cfg.keysOn?"disabled":s.cfg.bindingsOK?"enabled":"check bindings");
    add("wind_blocker",issue_name(s.display.issue));
    add("hook",s.hookStatus);add("health",s.healthStatus);add("weather",weather_name(s.display.field.kind));
    add("field_status",field_status_name(s.display.field.status));add("field_mask",mask_text(s.display.field));
    const auto advice=reader_advice(s.reader);
    add("switch_probe",handoff::fault.load()?"fault":handoff::available.load()?"4014_ready":"off");
    add("switch_state",gate_name(s.observation.gate));
    add("travel_detail",travel_name(TravelNote(travelReason.load())));
    add("travel_ready_events",std::to_string(travelReady.load()));
    add("travel_confirmations",std::to_string(travelHits.load()));
    add("travel_reconnections",std::to_string(travelJoins.load()));
    add("travel_paused_ms",std::to_string(s.travelWait.elapsed(s.lastTick)));
    add("travel_last_long_pause_ms",std::to_string(s.travelWait.lastDuration));
    add("travel_last_long_reason",s.travelWait.lastDuration?travel_name(s.travelWait.lastReason):"none");
    add("switch_path",handoff::fault.load()?"BSX only after read fault":handoff::available.load()?
        "BSX with 4014 fallback":"BSX only. Waiting for control is required during loads.");
    add("bsx_field_recoveries",std::to_string(s.fieldRecoveries));
    const auto& watch=s.watch;
    add("source_evidence",evidence_name(watch.evidence.state));
    add("raw_player_mask",std::to_string(watch.evidence.player));
    add("raw_controller_mask",std::to_string(watch.evidence.controller));
    add("short_bridge_polls",std::to_string(watch.shortPolls));
    add("confirmed_override_polls",std::to_string(watch.confirmedPolls));
    add("clear_backup_polls",std::to_string(watch.clearPolls));
    add("declined_field_polls",std::to_string(watch.declined));
    add("last_field_block",watch.lastBlock);
    add("last_block_player_mask",std::to_string(watch.lastPlayer));
    add("last_block_controller_mask",std::to_string(watch.lastController));
    add("field_restorations",std::to_string(watch.returns));
    add("last_outage_ms",std::to_string(watch.lastGapMs));
    add("last_settled_ms",watch.settledAt?std::to_string(watch.settledMs):"unverified");
    add("last_measured_ms",watch.measuredMs?std::to_string(watch.measuredMs):"unverified");
    add("load_barriers",std::to_string(watch.journeys));
    add("last_load_to_field_ms",std::to_string(watch.travelMs));
    add("switch_recoveries",std::to_string(s.switchCount));
    add("last_switch_guard",gate_name(s.lastGate));
    add("reader_status",advice.code);add("reader_hint",advice.help);
    const bool easing=s.smart.releasing && !s.monitor.previousBypass;
    add("adaptive_reason",easing?"late_pair_release":adaptive_reason(s.display,s.reader,s.monitor.previousBypass));
    add("adaptive_status",easing?"Late reading. Easing toward game wind.":bridged(s.observation.gate) && s.reader==ReaderState::Live &&
        s.display.operational && !s.monitor.previousBypass?
        "Adaptive active. Using a corroborated controller field.":menu_status(s.display,s.reader));
    add("native_bypass",s.monitor.previousBypass?"yes":"no");
    add("adaptive_weather_gaps",std::to_string(s.adaptiveHistory.gaps));
    add("adaptive_weather_returns",std::to_string(s.adaptiveHistory.returns));
    add("adaptive_last_gap",s.adaptiveHistory.gaps?reader_advice(s.adaptiveHistory.lastGap).code:"none");
    add("reader_disk_version",s.readerVersion);
    add("reader_version_match",s.readerMismatch?"no":s.readerVersion=="unknown"?"unknown":"yes");
    add("smart_verified_gap_returns",std::to_string(s.smart.gapReturns));
    add("smart_verified_load_returns",std::to_string(s.smart.loadReturns));
    add("smart_dry_transitions",std::to_string(s.smart.dryChanges));
    for(unsigned i=0;i<5 && i<s.recentCount;++i){
        const auto& item=s.recent[(s.recentCount-1-i)%5];
        const std::string value=std::string(item.reason)+" tick_ms="+std::to_string(item.when)+" mask="+std::to_string(item.mask);
        const auto key="recent_wind_"+std::to_string(i+1);
        add(key.c_str(),value);
    }
    add("reader_file",presence_name(s.files.reader));add("reader_loaded",s.files.readerLoaded?"yes":"no");
    add("bsx_file",presence_name(s.files.host));add("bsx_loaded",s.files.hostLoaded?"yes":"no");
    add("bsx_lua_file",presence_name(s.files.lua));add("bsx_lua_loaded",s.files.luaLoaded?"yes":"no");
    add("weather_override_count",s.display.field.status==FieldStatus::Live && s.observation.hasController?std::to_string(s.observation.overrides):"unavailable");
    add("pace",c.wind.curve.pace==2?"cinematic":c.wind.curve.pace==1?"steady":"classic");
    add("override_policy",c.wind.curve.cooperate==2?"smart adaptive":c.wind.curve.cooperate?"yield":"keep scaling");
    add("smart_default_update",s.policyOnly?"pending":c.needsSmartDefault?"memory_only":"current");
    add("override_checking",s.monitor.controller.state==OverrideState::Checking?"yes":"no");
    add("override_owner","not_exposed_by_bsx");
    add("override_single_polls",std::to_string(s.smart.singlePolls));
    add("override_single_ms",std::to_string(s.smart.oneMs));
    add("override_longest_single_ms",std::to_string(s.smart.maxOneMs));
    add("smart_override_state",s.smart.reason);
    add("smart_override_last_stop",s.smart.lastStop);
    add("smart_override_resumes",std::to_string(s.smart.resumes));
    add("smart_override_withdrawals",std::to_string(s.smart.withdrawals));
    add("smart_override_scaled_polls",std::to_string(s.smart.scaledPolls));
    add("smart_direct_jitter_polls",std::to_string(s.smart.delayed));
    add("smart_witnessed_jitter_polls",std::to_string(s.smart.extended));
    add("smart_age_ms",std::to_string(s.smart.ageMs));
    add("smart_late_releases",std::to_string(s.smart.releaseCount));
    add("smart_fresh_returns",std::to_string(s.smart.quickReturns));
    add("smart_poll_gap_ms",std::to_string(s.smart.gapMs));
    add("wind_calls_stalled",s.monitor.calls.stalled?"yes":"no");
    add("hud_recoveries",std::to_string(s.monitor.recoveries));
    add("automatic_fault_cards",std::to_string(s.monitor.cards));
    add("startup_fault",s.monitor.bootFault?"yes":"no");
    const auto& meter=s.monitor.meter;
    add("wind_sample_status",signal_name(meter.state));
    add("adaptive_input_softened_samples",std::to_string(s.rise.limited));
    add("adaptive_input_softening",s.rise.easing?"yes":"no");
    add("measured_input",meter.ratio>=0?std::to_string(meter.input):"unavailable");
    add("measured_output",meter.ratio>=0?std::to_string(meter.output):"unavailable");
    add("measured_ratio",meter.ratio>=0?std::to_string(meter.ratio):"unavailable");
    add("sample_request",meter.ratio>=0?std::to_string(meter.expected):"unavailable");
    add("reader_unstable",s.monitor.reader.unstable?"yes":"no");
    add("reader_gap_ms",std::to_string(s.monitor.reader.debt));
    add("reader_frames_missing",s.monitor.silent.failed?"yes":"no");
    add("repeated_faults",std::to_string(s.monitor.repeats.total));
    add("repeat_reason",RepeatWatch::name(s.monitor.repeats.active));
    add("recovery_pending",s.monitor.recovery.pending?"yes":"no");
    add("recovery_matches",std::to_string(s.monitor.recovery.matches));
    add("incident_count",std::to_string(s.monitor.incident.number));
    add("incident_status",s.monitor.incident.active?"capturing":s.monitor.incident.number?"captured":"none");
    add("sunny_breeze_depth",std::to_string(c.wind.curve.breeze));
    add("cloud_response",c.wind.curve.followClouds?"follow cover":"field flags");
    add("cloud_cover_percent",s.display.field.status==FieldStatus::Live && valid_factor(s.observation.cover)
        ?std::to_string(whole_percent(s.observation.cover)):"unavailable");
    add("weather_clock_conflicts",std::to_string(s.observation.history.conflicts));
    add("weather_last_conflict_seq",std::to_string(s.observation.history.lastConflict));
    const int direction=s.front.sky.trend.direction;
    add("cover_alternating",s.front.sky.trend.alternating?"yes":"no");
    add("cover_direction",direction>0?"increasing":direction<0?"decreasing":"unconfirmed");
    add("cloud_gust_setting",std::to_string(c.wind.curve.cloudGust));
    add("cloud_gust_added_points",std::to_string(s.front.sky.gustLift*100.f));
    add("wind_only_lift",std::to_string(c.wind.curve.windOnly));
    add("gust_guard_setting",std::to_string(c.wind.curve.gustGuard));
    add("gust_guard_samples",std::to_string(s.drive.guard.count));
    add("gust_guard_reference",std::to_string(s.drive.guard.baseline));
    add("gust_guard_cut_percent",std::to_string(s.drive.guard.cut*100.f));
    add("gust_guard_episodes",std::to_string(s.drive.episodes));
    add("wind_soft_returns",std::to_string(s.drive.softReturns));
    add("wind_steps_limited",std::to_string(s.drive.limited));
    add("wind_seconds_clipped",std::to_string(s.drive.skipped));
    add("wet_polls_scaled",std::to_string(s.wetUsed));
    add("wet_polls_override",std::to_string(s.wetOverride));
    add("wet_polls_missing",std::to_string(s.wetMissing));
    add("precipitation_sample",valid_factor(s.observation.precip)?std::to_string(s.observation.precip):"unavailable");
    add("precipitation_tracking",s.front.wet.tracking?"active":"inactive");
    add("precipitation_filtered",s.front.wet.tracking?std::to_string(s.front.wet.level):"unavailable");
    add("rain_gust_setting",std::to_string(c.wind.curve.rainGust));
    add("rain_gust_added_points",std::to_string(s.front.arrival.lift*100.f));
    add("hud_cover_percent",s.display.observedCover>=0?std::to_string(s.display.observedCover):"unavailable");
    add("clearing_hold",s.front.clearing.active()?"active":"inactive");
    add("rain_transition_hold",s.front.rain.holding?"active":"inactive");
    const bool pendingCover=s.front.rain.holding && s.front.last>=s.front.rain.dryAt && s.front.last-s.front.rain.dryAt<=1500;
    add("cloud_tracking",pendingCover?"awaiting rain":s.front.sky.active()?"tracking":s.front.sky.samples?"collecting":"inactive");
    add("cloud_filtered_percent",pendingCover?std::to_string(whole_percent(s.front.rain.dryCover)):s.front.sky.active()?std::to_string(whole_percent(s.front.sky.filtered)):"unavailable");
    if(s.diag.minimum==Level::Trace && s.weatherTrace.size){
        add("weather_trace_rows",std::to_string(s.weatherTrace.size));
        add("weather_trace_evicted",std::to_string(s.weatherTrace.evicted));
        add("weather_trace_csv",s.weatherTrace.csv());
    }
    add("override_bypass",easing?"easing":s.display.yielding?"active":"inactive");
    add("target_percent",std::to_string(s.display.target));
    add("mode",mode_name(c.wind.mode));add("choice",c.automatic?"Auto":"explicit");add("schema",c.legacy?"legacy":"2");
    add("config",c.valid?"valid":"invalid, native");add("hud",!c.hud?"disabled":(s.hudOK?"initialized":"unavailable"));
    add("settings_status",profile_advice(s.notice).code);
    add("settings_pending",s.dirty?"yes":"no");
    add("recovery_session",s.recoverySession?"yes":"no");
    add("settings_hint",profile_advice(s.notice).detail);
    add("scope","Shared environmental wind/dust getter. Gameplay consumers and achievements unverified.");
    add("manual_percent",std::to_string(std::lround(100*c.wind.manual)));add("calm_percent",std::to_string(std::lround(100*c.wind.calm)));
    add("session_adjustment_steps",std::to_string(s.adjustments));add("native_calls",std::to_string(g_kilroy_hits.load()));
    add("effective_percent",std::to_string(std::lround(100*g_kilroy_factor.load())));
    json<<"  \"recent_issue_codes\": [";plain<<"Recent issue codes:";
    bool first=true;for(const auto& i:issues){if(!first)json<<", ";first=false;json<<json_string(i);plain<<" "<<i;}
    json<<"]\n}\n";plain<<"\n";
    const auto& incident=s.monitor.incident;
    return {s.dir,plain.str(),json.str(),incident.revision!=s.savedIncident?
        incident.text(s.session,KILROY_VERSION,KILROY_BUILD_STRING):std::string{}};
}
void complete_report(State& s,bool ok,uint64_t now){
    if(ok){s.reportRetryAt=0;return;}
    if(!s.reportRetryAt)
        s.diag.write(Level::Warning,"REPORT","KDW-W501","cannot replace report; retry scheduled");
    s.reportPending=true;
    s.reportRetryAt=now+10000;
}
template<class Writer> void service_reports(State& s,Writer& writer,uint64_t now) noexcept {
    const auto result=writer.poll();
    if(result==ReportProgress::Busy)return;
    if(result==ReportProgress::Saved)s.savedIncident=s.submittedIncident;
    if(result!=ReportProgress::Idle)complete_report(s,result==ReportProgress::Saved,now);
    if(!report_due(s.reportPending,s.lastReport,s.reportRetryAt,now))return;
    // Generating optional diagnostics must never stop wind processing.
    s.lastReport=now;
    try{
        if(writer.submit(capture_report())){s.submittedIncident=s.monitor.incident.revision;s.reportPending=false;return;}
    }catch(...){}
    complete_report(s,false,now);
}
void sample_health(uint64_t now=GetTickCount64()){
    auto& s=*g_state;const auto hits=g_kilroy_hits.load();
    if(hits==s.lastHits)return; // Pauses and menus do not prove a fault.
    if(now<s.lastHealthPair || now-s.lastHealthPair>1500)s.healthy=s.invalid=0;
    s.lastHealthPair=now;
    s.lastHits=hits;auto pair=unpack_pair(g_kilroy_sample.load());
    s.monitor.meter.read(pair[0],pair[1],g_kilroy_factor.load(),now,g_kilroy_rise_limit.load());
    bool ok=std::isfinite(pair[0])&&std::isfinite(pair[1])&&pair[0]>=0&&pair[1]>=0&&pair[1]<=pair[0]+0.0001f;
    if(ok){s.invalid=0;s.healthy=std::min(s.healthy+1,3u);}
    else{s.healthy=0;s.invalid=std::min(s.invalid+1,3u);}
    if(s.invalid==3 && !s.degraded){s.degraded=true;s.healthStatus="suspended: invalid samples";event(Level::Warning,"HEALTH","KDW-W204","three invalid active samples; using native");}
    if(s.healthy==3 && s.degraded){s.degraded=false;event(Level::Info,"HEALTH","KDW-I205","three valid active samples; processing resumed");s.reportPending=true;}
    if(ok&&!s.degraded&&!s.monitor.calls.stalled&&s.healthStatus!="receiving valid samples"){s.healthStatus="receiving valid samples";s.reportPending=true;}
}
void monitor_calls(State& s,const WeatherMessage& w,uint64_t now,bool playing){
    const auto calls=s.lastHits; // Same generation as sample_health.
    const auto before=s.monitor.calls.stalled;
    const auto field=observed_field(w,now);
    const bool eligible=playing && s.ready && s.cfg.valid && s.menuEnabled &&
        s.cfg.wind.mode!=Mode::Vanilla && field.status==FieldStatus::Live && field.kind!=Weather::Unknown;
    // If the reader disappears after a stall, Manual can still recover on
    // fresh native calls. Never start a new stall timer from worker time.
    s.monitor.calls.observe(w.at,calls,eligible,s.invalid==0,now,playing && !world_paused(w,now));
    if(before==s.monitor.calls.stalled)return;
    if(s.monitor.calls.stalled)s.healthStatus="waiting for wind calls";
    s.reportPending=true;
    if(before){s.healthStatus="receiving valid samples";event(Level::Info,"HEALTH","KDW-I208","wind callbacks resumed after three valid checks");}
    else event(Level::Warning,"HEALTH","KDW-W207","field advancing without wind calls for 12 s, using native");
}
void service_reader_files(State& s,const WeatherMessage& w,const FieldState& field,uint64_t now){
    // File presence is diagnostic only. An unavailable drive must not delay
    // bypass, input processing or use of a live published weather sample.
    auto accept=[&](const ReaderCheck& check){
        const auto& a=s.files;const auto& b=check.files;
        const bool changed=a.reader!=b.reader || a.host!=b.host || a.lua!=b.lua ||
            a.misplaced!=b.misplaced || a.readerLoaded!=b.readerLoaded || a.hostLoaded!=b.hostLoaded ||
            a.luaLoaded!=b.luaLoaded || a.misplacedLua!=b.misplacedLua || a.startup!=b.startup ||
            a.travelLoaded!=b.travelLoaded || a.worldOff!=b.worldOff || a.snapshotsOff!=b.snapshotsOff ||
            s.readerVersion!=check.found;
        if(!changed)return;
        s.files=b;s.readerVersion=check.found;s.reportPending=true;
        const bool mismatch=check.found!="unknown" && check.found!=KILROY_FILE_VERSION_STRING;
        if(mismatch && !s.readerMismatch)event(Level::Warning,"READER","KDW-W211",
            "Reader on disk "+check.found+" differs from core " KILROY_FILE_VERSION_STRING ". Update both together.");
        s.readerMismatch=mismatch;
    };
    if(auto result=s.fileCheck.poll()){
        if(result->ok)accept(*result);
        else s.nextFileCheck=now+10000;
    }
    if(now>=s.nextFileCheck && !s.fileCheck.busy()){
        s.nextFileCheck=now+(field.status==FieldStatus::Waiting && !w.at?10000:60000);
        ReaderCheck request{s.dir};request.version=binary_version;
        if(s.dispatch==Dispatch::Inline){
            request.execute();
            if(request.ok)accept(request);
        }else if(!s.fileCheck.submit(std::move(request)))s.nextFileCheck=now+10000;
    }else if((w.at && !s.observation.at) || (field.status!=s.display.field.status &&
             (field.status==FieldStatus::Stale || s.display.field.status==FieldStatus::Stale ||
              s.display.field.status==FieldStatus::Waiting))){
        refresh_modules(s.files);
    }
}
void tick_engine(uint64_t now,const WeatherMessage& raw,WindMenu& menu,bool canNotify=true,bool focused=true){
    auto& s=*g_state; auto& c=s.cfg;
    const bool safeWeather=s.ready && c.valid && !s.degraded && s.menuEnabled &&
        !s.monitor.calls.stalled && !s.invalid && !s.monitor.meter.mismatch;
    const bool wasSmart=s.smart.active;
    const bool approved=s.smart.inspect(raw,c.wind,now,safeWeather);
    const auto w=select_weather(raw,c.wind,now,safeWeather,approved);
    if(wasSmart!=approved){
        if(!approved)s.remember(s.smart.lastStop,now,raw.mask);
        s.reportPending=true;
        event(Level::Info,"WEATHER","KDW-I409",std::string(approved?"Smart resumed ":"Smart stopped ")+
            s.smart.reason+" count="+std::to_string(raw.overrides)+" mask="+std::to_string(raw.mask)+
            " controller="+std::to_string(raw.evidence.controller)+" single_ms="+std::to_string(s.smart.oneMs)+
            " age_ms="+std::to_string(s.smart.ageMs)+" gap_ms="+std::to_string(s.smart.gapMs));
    }
    const auto field=observed_field(w,now);
    service_reader_files(s,w,field,now);
    const auto reader=w.conflict && fresh(w,now)?ReaderState::Conflict:reader_state(field,w.unavailable,s.files,s.ready && std::strcmp(s.bsxChecked,"no")==0);
    if(c.valid && observe_weather(c,s.providerSeen,field.kind)){
        s.reportPending=true;
        event(Level::Info,"MODE","KDW-I402","Auto selected Adaptive from a valid field weather mask");
    }
    auto& monitor=s.monitor;
    const bool operational=s.ready && c.valid && !s.degraded && !monitor.calls.stalled && s.menuEnabled;
    const auto previousControl=monitor.controller.state;
    const bool checking=monitor.controller.observe(c.wind,w,now);
    // Keep-scaling still honours the actual field flags, but a controller
    // change must never carry pending cloud or rain gusts into a new regime.
    if((previousControl==OverrideState::Scaling)!=(monitor.controller.state==OverrideState::Scaling))s.front={};
    const bool tracked=s.front.sky.active(),held=s.front.rain.holding;
    const auto requested=s.front.resolve(c.wind,operational && !checking,w,now);
    auto& guard=s.drive.guard;
    const bool guarding=guard.active();
    const bool live=reader==ReaderState::Live && !monitor.previousBypass && !monitor.reader.unstable &&
                    !s.invalid && !checking && c.wind.mode==s.display.mode;
    auto command=guard.follow(c.wind,s.front,w,s.observation,monitor.meter,requested,now,live);
    if(guard.active()!=guarding){
        if(guard.active())++s.drive.episodes;
        s.reportPending=true;
    }
    if(tracked!=s.front.sky.active() || held!=s.front.rain.holding)s.reportPending=true;
    const double dt=s.lastTick && now>=s.lastTick?double(now-s.lastTick)/1000.0:0.0;
    const float previousFactor=g_kilroy_factor.load();
    const bool missedPause=w.history.lastPause!=s.observation.history.lastPause;
    const bool edited=s.drive.edit.requested;
    auto& watch=s.watch;
    const auto oldReturns=watch.returns,oldLoad=watch.loading;
    watch.sample(w,c.wind,now);
    const bool fast=watch.recover(now,w,c.wind,operational,missedPause || edited || checking ||
        dt>1.5 || c.wind.mode!=s.display.mode,command,previousFactor);
    const bool verifiedReturn=s.smart.fasterReturn(now,edited || checking || missedPause ||
        !operational || c.wind.curve.pace!=0 || monitor.reader.unstable || dt>.25 || !w.confirmedPair() ||
        s.front.current!=classify(w.mask),previousFactor,command);
    float applied=s.drive.apply(s.front,previousFactor,command,dt,world_paused(w,now),missedPause,fast,verifiedReturn);
    s.smart.releaseFactor(previousFactor,command,applied,safeWeather && operational && !checking &&
        !missedPause && !edited && !monitor.reader.unstable && dt<=.2 && c.wind.mode==s.display.mode);
    if(watch.loading!=oldLoad || oldReturns!=watch.returns){
        s.reportPending=true;
        if(watch.loading!=oldLoad)event(Level::Info,"TRAVEL","KDW-I407",watch.loading?
            "loading, native wind and quiet HUD":"playable field after "+std::to_string(watch.travelMs)+" ms");
    }
    const auto hits=g_kilroy_hits.load(std::memory_order_relaxed);
    const bool advanced=hits!=s.riseHits;
    s.riseHits=hits;
    const auto pair=advanced?unpack_pair(g_kilroy_sample.load(std::memory_order_relaxed)):std::array<float,2>{};
    const bool continuous=live && !command.bypass && !missedPause && now>=s.lastTick && dt<=.2 &&
        same_weather_stream(s.observation,w) && w.history.fieldBreak==s.observation.history.fieldBreak &&
        !monitor.meter.mismatch && c.wind.mode==Mode::Adaptive;
    const bool dry=w.mask!=0 && !(w.mask & ~(32u|16u|8u));
    const bool dryFront=s.front.current==Weather::Sunny || s.front.current==Weather::Cloudy ||
                        s.front.current==Weather::Fog;
    const auto oldLimit=s.rise.limit;
    // Keep the last pair intact for health checks. The worker's high sample
    // lets a sustained gust pass even when a second caller returns zero.
    const float peak=advanced?g_kilroy_peak_input.exchange(0.f,std::memory_order_relaxed):0.f;
    s.rise.observe(now,continuous && dry && dryFront && c.wind.curve.gustGuard==0,
                   advanced,std::max(pair[0],peak));
    if(g_kilroy_rise_limit.load(std::memory_order_relaxed)!=s.rise.limit)
        g_kilroy_rise_limit.store(s.rise.limit,std::memory_order_release);
    if(previousFactor!=applied)g_kilroy_factor.store(applied,std::memory_order_release);
    // A complete pause can be shorter than a worker tick. Do not carry
    // confirmation across travel, a change of mode or a native handoff.
    if(missedPause || command.bypass!=monitor.previousBypass || c.wind.mode!=s.display.mode){
        monitor.meter.restart();
        if(monitor.recovery.pending)monitor.recovery.arm(now,monitor.meter.serial);
    }
    monitor.previousBypass=command.bypass;
    monitor.meter.command(applied,now);
    auto view=wind_display(c.wind,field,command,applied,operational,c.automatic);
    view.issue=!s.ready?s.startupIssue:!c.valid?WindIssue::Settings:s.degraded?WindIssue::Health:
               !s.menuEnabled?WindIssue::Disabled:monitor.calls.stalled?WindIssue::Stalled:WindIssue::None;
    view.guardActive=guard.active();
    view.notice=s.notice;
    view.yielding=operational && (checking || yielding(c.wind,w,now));
    view.checkingOverride=operational && checking;
    view.smartProbing=operational && s.smart.probing;
    view.smartScaling=operational && w.smartScaling;
    if(operational && (view.mode==Mode::Adaptive || view.automatic) && !world_paused(w,now)){
        if(s.readerMismatch)view.smartHint=L"Core and Reader differ. Update both together.";
        else if(s.smart.releasing && !command.bypass)view.smartHint=L"Late reading. Easing back to game wind.";
        else if(view.smartProbing)view.smartHint=L"Game wind while Smart confirms dry weather.";
        else if(view.yielding && raw.overrides>1)view.smartHint=L"Multiple overrides. Game controls wind.";
        else if(view.yielding && raw.conflict)view.smartHint=L"Weather readings disagree. Game controls wind.";
        else if(view.yielding && raw.mask && !dry_evidence(raw.mask))view.smartHint=L"Weather override. Game controls wind.";
        else if(field.status==FieldStatus::Stale)view.smartHint=L"Reader delayed. Waiting for fresh readings.";
    }
    view.transition=s.front.pending!=s.front.current;
    auto& trace=s.editWindow;
    if(!continuous)trace={};
    else if(s.diag.minimum<=Level::Info){
        if(edited)trace.start_edit(now);
        if(trace.observe(now,advanced && !edited,pair[0],pair[1],pair[0]>oldLimit)){
            std::ostringstream out;
            out<<weather_event(view)<<" calm="<<view.preference<<"% window_ms="<<(now-trace.start)
               <<" paired_samples="<<trace.samples;
            if(trace.samples)out<<" input_range="<<trace.low<<".."<<trace.high
                <<" output_range="<<trace.outLow<<".."<<trace.outHigh<<" softened="<<trace.clipped
                <<" session_softened="<<s.rise.limited;
            event(Level::Info,"WIND","KDW-I405",out.str());
            trace.next(now);
        }
    }
    if(view.mode==Mode::Adaptive || view.automatic)view.weather_hint=reader_advice(reader).brief;
    if(bridged(w.gate) && !command.bypass)view.weather_hint=L"Confirmed backup weather";
    describe_sky(view,c.wind,s.front,w);
    view.full=full_target(view,c.wind,s.front,command);
    const bool waitingBefore=s.adaptiveHistory.waiting;
    s.adaptiveHistory.observe(view,reader,command.bypass);
    if(!waitingBefore && s.adaptiveHistory.waiting)s.remember(reader_advice(reader).code,now,w.mask);
    const auto oldMeasured=watch.measuredMs;
    watch.measure(now,view,command,applied,monitor.meter);
    if(watch.measuredMs!=oldMeasured){
        s.reportPending=true;
        event(Level::Info,"WEATHER","KDW-I408","verified field return, outage_ms="+std::to_string(watch.lastGapMs)+
            " settled_ms="+std::to_string(watch.settledMs)+" measured_ms="+std::to_string(watch.measuredMs));
    }
    s.weatherTrace.observe(s.diag.minimum==Level::Trace,now,w,c.wind,s.front,command,applied,checking);
    const bool gap=!operational || world_paused(w,now) || (view.mode==Mode::Adaptive && reader!=ReaderState::Live);
    const bool silentBefore=monitor.silent.failed;
    monitor.silent.observe(now,s.lastHealthPair,s.menuEnabled && focused && !w.at &&
        (view.automatic || view.mode==Mode::Adaptive) && reader==ReaderState::NoFrames);
    if(silentBefore!=monitor.silent.failed){
        s.reportPending=true;
        if(monitor.silent.failed)event(Level::Warning,"HEALTH","KDW-W209","active wind calls for 12 s without reader frames, awaiting proof of play");
    }
    auto alert=alert_for(monitor,view,reader,w.gate,now,s.reportRetryAt!=0,s.backupFailed,w.at);
    monitor.everPlayed|=monitor.played;
    const auto boot=boot_diagnosis(monitor,view,reader,w,alert,now);
    if(boot)alert=boot;
    const bool inPlay=can_warn(monitor,w,now,missedPause);
    const bool track=inPlay && focused && s.menuEnabled && !missedPause && w.safe && !world_paused(w,now);
    if(monitor.repeats.observe(now,track,view.mode,fault_bits(view,reader,monitor,s.invalid!=0,s.backupFailed,s.reportRetryAt!=0))){
        event(Level::Warning,"HEALTH","KDW-W210",std::string("10 occurrences in 30 s: ")+RepeatWatch::name(monitor.repeats.active));
        s.reportPending=true;
    }
    // Keep a single readable warning through alternating short failures.
    // A real error always has priority over a pattern.
    if(alert.level!=Severity::Error){
        auto pattern=monitor.repeats.alert(now);
        if(pattern)alert=pattern;
    }
    const bool problem=is_problem(alert);
    if(problem)monitor.recovery.arm(now,monitor.meter.serial);
    if(!s.menuEnabled || view.mode!=s.display.mode || view.mode==Mode::Vanilla)
        monitor.recovery={};
    const bool repaired=monitor.recovery.verify(now,monitor.meter,!alert && !gap && !command.bypass &&
        !view.yielding && !view.transition && !monitor.reader.unstable &&
        (view.mode!=Mode::Adaptive || (reader==ReaderState::Live && monitor.reader.clean>=3)));
    const bool bootVisible=bool(boot) && !monitor.everPlayed;
    const bool visible=(inPlay || bootVisible) && canNotify && s.menuEnabled && focused;
    const auto oldCards=monitor.cards;
    monitor.present(alert,now,visible,s.panel,bootVisible,fault_family(view,monitor,bootVisible),
        track && !gap && !view.yielding && !command.bypass && !monitor.recovery.pending &&
        monitor.meter.state==Signal::Match && !monitor.reader.unstable);
    if(oldCards!=monitor.cards){
        s.reportPending=true;
        event(Level::Info,"HUD","KDW-I305",std::string(bootVisible?"startup fault":"confirmed fault")+
            " reader="+reader_advice(reader).code+" issue="+issue_name(view.issue));
    }
    if(repaired){
        ++monitor.recoveries; // Recovery stays in history and the report.
        s.reportPending=true;
    }
    monitor.health=health_view(monitor,view,command.bypass);
    const bool controlled=monitor.controller.count>0;
    const unsigned edges=monitor.edges.observe(view,controlled,w.gate,problem,repaired);
    monitor.timeline.observe(now,view,gap,controlled,(edges&ActorSwap)!=0,w.history.lastPause,edges);
    if(monitor.incident.observe(now,view,w,monitor.meter,command.bypass,edges,alert.title))
        s.reportPending=true;
    if(reader==ReaderState::Conflict)feed.invalidate();
    else feed.update(now,view,w,command,applied);
    if(w.history.conflicts!=s.observation.history.conflicts)s.reportPending=true;
    if(w.gate!=s.observation.gate){
        if(w.gate==Gate::Recovered)++s.switchCount;
        if(w.gate==Gate::ProviderField || bridged(w.gate))++s.fieldRecoveries;
        if(w.gate!=Gate::Normal && w.gate!=Gate::Service)s.lastGate=w.gate;
        // Avoid scheduling disk writes every poll during alternating healthy
        // sources. Surface the first recovery and retain cumulative counts.
        if(!same_weather_stream(s.observation,w) ||
           (w.gate==Gate::ProviderField && s.fieldRecoveries==1) ||
           (w.gate==Gate::Bridge && watch.shortPolls==1) ||
           (w.gate==Gate::Corroborated && watch.confirmedPolls==1))s.reportPending=true;
    }
    const auto joins=travelJoins.load();
    if(s.lastJoined!=joins){
        s.lastJoined=joins;s.reportPending=true;
        event(Level::Info,"TRAVEL","KDW-I411","play rechecked on four fresh pairs, total="+std::to_string(joins));
    }
    const auto wait=s.travelWait.update(world_paused(w,now),now,TravelNote(travelReason.load()));
    if(wait==TravelWait::Change::Long){
        s.remember(travel_name(s.travelWait.recent),now,w.mask);
        s.reportPending=true;
        event(Level::Info,"TRAVEL","KDW-I410",std::string("waiting, source=")+travel_name(s.travelWait.recent)+
              " ready_events="+std::to_string(travelReady.load())+" gate="+gate_name(w.gate));
    }else if(wait==TravelWait::Change::Ended){
        s.reportPending=true;
        event(Level::Info,"TRAVEL","KDW-I412",std::string("pause ended, last_source=")+travel_name(s.travelWait.lastReason)+
              " duration_ms="+std::to_string(s.travelWait.lastDuration)+" gate="+gate_name(w.gate));
    }
    if(w.history.sequence!=s.observation.history.sequence && operational && reader==ReaderState::Live &&
       view.mode==Mode::Adaptive && (field.kind==Weather::Rain || field.kind==Weather::Snow)){
        if(w.overrides)++s.wetOverride;
        else if(w.precip<=0)++s.wetMissing;
        else if(s.front.wet.tracking)++s.wetUsed;
    }
    s.observation=w;
    const bool urgent=!s.lastTick || view.issue!=s.display.issue;
    const bool statusChange=urgent || view.notice!=s.display.notice || reader!=s.reader || view.mode!=s.display.mode ||
        previousControl!=monitor.controller.state || view.automatic!=s.display.automatic || view.yielding!=s.display.yielding ||
        view.smartProbing!=s.display.smartProbing || view.smartScaling!=s.display.smartScaling ||
        view.full!=s.display.full || view.skyState!=s.display.skyState;
    const bool changed=statusChange || !(field==s.display.field) || view.transition!=s.display.transition ||
        (view.actual==view.target && s.display.actual!=view.actual);
    if(statusChange)menu.set_status(menu_status(view,reader).c_str());
    if(s.weatherLog.due(now,changed,urgent)){
        if(s.diag.minimum<=Level::Info)
            event(Level::Info,"WEATHER","KDW-I401",weather_event(view)+" reader="+reader_advice(reader).code+
                ((field.kind==Weather::Rain || field.kind==Weather::Snow)?
                 (w.overrides?" wet=override":s.front.wet.tracking?" wet=tracking":" wet=field"):""));
        s.reportPending=true;
    }
    if(reader!=s.reader && (reader==ReaderState::SafeMode || reader==ReaderState::Configured ||
       reader==ReaderState::BuildPending || reader==ReaderState::WorldOff ||
       reader==ReaderState::SnapshotsOff || reader==ReaderState::HostInactive) &&
       (view.automatic || view.mode==Mode::Adaptive))
        event(Level::Warning,"WEATHER","KDW-W211",std::string(reader_advice(reader).code)+" "+reader_advice(reader).help);
    s.reader=reader;
    s.lastTick=now;
    s.display=view;
}
// Isolate a failed overlay initialization from the wind worker. Time-based
// retries also cover a HUD that is enabled later through a valid INI reload.
template<class Init> void ensure_hud(State& s,uint64_t now,Init init,const HudOptions* view=nullptr){
    if(s.hudOK || !hud_enabled(s.menuEnabled,s.cfg.hud,view?*view:s.cfg.displayOptions) || now<s.hudRetryAt)return;
    const bool retry=s.hudRetryAt!=0;
    s.hudOK=init();
    if(s.hudOK){
        s.hudRetryAt=0;
        if(retry)event(Level::Info,"HUD","KDW-I304","overlay initialization recovered");
        s.reportPending=true;
    }else{
        s.hudRetryAt=now+10000;
        if(!retry)event(Level::Warning,"HUD","KDW-W303","overlay unavailable; retry in 10 seconds");
    }
}
DWORD WINAPI start(LPVOID){
    try{
        g_state=new State(sibling(L"KilroyDynamicWind.ini").parent_path());auto& s=*g_state;
        HMODULE pinned=nullptr;
        if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,reinterpret_cast<LPCWSTR>(&start),&pinned))return 0;
        s.diag.enable_async();
        FILETIME ft{};GetSystemTimeAsFileTime(&ft);s.session=std::to_string((uint64_t(ft.dwHighDateTime)<<32)|ft.dwLowDateTime);
        s.gameVersion=game_version();
        event(Level::Info,"BOOT","KDW-I001",std::string(kOwner)+" " KILROY_VERSION " build " KILROY_BUILD_STRING " session="+s.session+" game="+s.gameVersion);
        // Read the profile after the existing host startup delay, immediately
        // before activation, so the first frame sees the newest on-disk choice.
        Sleep(20000);
        load_config(GetTickCount64());
        // A missing or ABI-incompatible dependency leaves the ASI in UI/diagnostic-only mode.
        // Keep the verified runtime loaded for the full lifetime of the wind filter.
        const auto cdalModule=LoadLibraryExW(sibling(L"cdal.dll").c_str(),nullptr,
            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        const auto runtime=inspect_runtime(cdalModule);
        s.cdalVersion=runtime.version;s.cdalApi=runtime.api;s.startupIssue=runtime.issue;
        s.missingExport=runtime.missingExport;
        if(runtime.issue==WindIssue::None){
            install_wind();
        }else log("OFF: %s. Need CDAL API 10+ with required exports. Found %s, API %u",
            issue_name(runtime.issue),runtime.version.c_str(),runtime.api);
        event(Level::Info,"BOOT","KDW-I004",s.ready?"wind filter ready":"native fallback active");
        WindMenu menu;
        menu.game_directory(s.ini.parent_path());
        menu.sync(s.cfg,s.providerSeen);
        HudPreview preview;
        KeyLatches keys{};
        InputContinuity input;
        uint64_t healthAt=0,reportAt=0;
        HudDemand hudDemand;
        bool statusOpen=false;
        auto previousHud=HudRequest::Hidden;
        // A physical key already down when a new binding takes effect needs a release.
        auto held=sample_primaries(s.cfg.keys,key_is_down);
        for(;;){
            MSG msg{};while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}
            const auto now=GetTickCount64();HWND game=foreground_game();
            if(menu.connect(now))event(Level::Info,"MENU","KDW-I601",menu.icons_ready() ?
                "registered with Crimson Mod Menu; slider icons attached" : "registered with Crimson Mod Menu; using text sliders");
            const bool enabled=menu.enabled(now);
            if(enabled!=s.menuEnabled){
                s.menuEnabled=enabled;
                if(!enabled)native_filter();
                s.panel=false;s.hud.dismiss();s.reportPending=true;
            }
            if(!game && s.panel){s.panel=false;s.hud.dismiss();}
            bool confirmedOpen=false;
            const bool menuOpen=menu.menu_open(&confirmedOpen);
            const auto profile=poll_profile(s,menu,now);
            if(profile.reset){
                keys={};held=sample_primaries(s.cfg.keys,key_is_down);
                if(!s.panel)s.hud.dismiss();
            }
            const bool menuSaved=consume_menu(menu,now);
            if(menu.shortcuts_changed()){
                keys={};held=sample_primaries(s.cfg.keys,key_is_down);
            }
            // Chords with the same primary key are latched until primary release.
            // Releasing Shift before F10 must not open the panel after cycling.
            const auto physical=sample_primaries(s.cfg.keys,key_is_down);
            const auto padEvents=menu.take_pad_events();
            const auto w=mailbox().get();
            const bool inputReady=input.ready(w,GetTickCount64());
            bool shortcuts=game && s.menuEnabled && !menuOpen && s.cfg.keysOn && (s.cfg.bindingsOK||s.keysLoaded);
            GUITHREADINFO gui{sizeof(gui)};
            if(shortcuts && GetGUIThreadInfo(GetWindowThreadProcessId(game,nullptr),&gui)){
                if(gui.flags&(GUI_INMENUMODE|GUI_POPUPMENUMODE|GUI_SYSTEMMENUMODE))shortcuts=false;
                if(gui.hwndFocus){wchar_t cls[64]{};GetClassNameW(gui.hwndFocus,cls,64);
                    if(!_wcsicmp(cls,L"Edit")||!_wcsnicmp(cls,L"RichEdit",8))shortcuts=false;}
            }
            const bool allowed=shortcuts && inputReady;
            const bool inspect=shortcuts && s.cfg.hud && !inputReady && world_paused(w,now) && !profile.reset;
            const auto mods=shortcut_modifiers(s.cfg.keys,physical,allowed || inspect,held_modifiers);
            if(!inspect)statusOpen=false;
            if(paused_panel_press(s.cfg.keys,physical,held,mods,inspect && !padEvents)){
                statusOpen=!statusOpen;
                if(statusOpen)s.reportPending=true;
            }
            const auto pressed=sample_actions(s.cfg.keys,keys,held,physical,mods,padEvents,allowed,now);
            const bool adjusting=manual_adjustment(pressed,keys,allowed && s.cfg.valid && s.ready);
            if(std::any_of(pressed.begin(),pressed.end(),[](bool active){return active;}) &&
               s.controllerHints!=(padEvents!=0)){
                s.controllerHints=padEvents!=0;
                s.hud.bindings(hud_bindings(s.cfg.keys,s.cfg.pads,s.controllerHints),s.cfg.keysOn);
            }
            bool change=false;
            if(pressed[Reload] || backup_confirmed(s,s.hud.visible(),pressed)){
                // A conflict first reported on this tick was not yet visible
                // when the player pressed the shortcut. Require a new, informed press.
                if(reload_profile(menu,now,menuSaved||profile.show))held=sample_primaries(s.cfg.keys,key_is_down);
                keys={};if(!s.panel)s.hud.dismiss();
            }
            else if(pressed[Panel]&&s.cfg.hud){s.panel=!s.panel;if(!s.panel)s.hud.dismiss();}
            else if(s.cfg.valid){
                auto& c=s.cfg;
                if(pressed[Defaults]){c.wind=recommended().wind;c.automatic=true;s.providerSeen=false;change=true;}
                else if(pressed[Cycle]){select_mode(c,next_mode(c.wind.mode));change=true;}
                else if(pressed[Toggle]){compare_native(c,s.providerSeen);change=true;}
                else if(pressed[Less]!=pressed[More] && s.ready){
                    auto prev=c.wind;adjust(c.wind,pressed[More]?1:-1);
                    s.drive.edit.observe(prev,c.wind);
                    change=prev.mode!=c.wind.mode||prev.manual!=c.wind.manual||prev.calm!=c.wind.calm;
                    if(change){++s.adjustments;c.automatic=false;}
                }
            }
            if(change){queue_save(now);
                if(pressed[Cycle]||pressed[Toggle]||pressed[Defaults])event(Level::Info,"MODE","KDW-I403",mode_name(s.cfg.wind.mode));}
            // Explicit profile actions get first use of the channel on a retry tick.
            if(s.readAt && now>=s.readAt && !s.profile.busy() && (!s.cfg.valid || !menuOpen))load_config(now);
            if(now>=healthAt){
            sample_health(now);monitor_calls(s,select_weather(w,s.cfg.wind,now,true,s.smart.active),now,game && !menuOpen && inputReady);
                healthAt=now+500;
            }
            service_save(now,keys[Less].was||keys[More].was);
            if(!inputReady && s.panel){s.panel=false;s.hud.dismiss();}
            const bool eligible=game && s.menuEnabled && s.cfg.valid && s.cfg.hud &&
                !profile.reset && inputReady;
            const auto view=preview.view(s.cfg.displayOptions,s.panel,menu.hud_preview(confirmedOpen,eligible && s.panel));
            if(view.dismiss)s.hud.dismiss();
            ensure_hud(s,now,[&]{return s.hud.init(g_module,[](const char* line){log("%s",line);});},&view.options);
            const auto latest=mailbox().get();
            const auto engineNow=GetTickCount64();
            tick_engine(engineNow,latest,menu,game && !menuOpen && s.hudOK &&
                        hud_enabled(s.menuEnabled,s.cfg.hud,view.options),game && !menuOpen);
            if(latest.gate!=Gate::Loading)menu.refresh(now);
            const bool status=statusOpen && inspect && !menuOpen && world_paused(latest,engineNow);
            if(!status)statusOpen=false;
            const bool displayHud=s.hudOK && hud_enabled(s.menuEnabled,s.cfg.hud,view.options) &&
                (status || !suppress_overlay(latest,engineNow,s.monitor));
            if(adjusting)s.monitor.adjust();
            const auto alert=status?HudAlert{}:s.monitor.banner(engineNow,view.panel);
            const auto demand=hudDemand.choose(engineNow,game && displayHud,view.panel || status,alert,
                s.cfg.welcome && !s.monitor.bootFault,s.monitor.played,menuOpen,adjusting,
                allowed && s.cfg.valid && s.ready && s.hud.slider_active());
            if(demand==HudRequest::Hidden){
                if(previousHud!=HudRequest::Hidden)s.hud.dismiss();
            }else{
                if(demand==HudRequest::Initialize){
                    if(previousHud!=demand){
                        s.hud.presentation(WindDisplay{},false,view.options);
                        s.hud.monitor(s.monitor,{});
                        s.hud.welcome(engineNow);
                    }
                }else{
                    if(status){
                        auto info=s.display;
                        info.field={FieldStatus::Paused,0,Weather::Unknown};
                        info.smartHint=nullptr;info.yielding=info.smartProbing=info.smartScaling=info.checkingOverride=false;
                        info.travel_hint=travel_tip(TravelNote(travelReason.load()));
                        s.hud.presentation(info,true,view.options);
                    }else s.hud.presentation(s.display,view.panel,view.options);
                    s.hud.monitor(s.monitor,alert);
                    if(demand!=HudRequest::FinishSlider)s.hud.show(engineNow);
                }
                s.hud.tick(game,engineNow);
            }
            previousHud=demand;
            if(now>=reportAt){if(s.diag.minimum<=Level::Debug)event(Level::Debug,"HEALTH","KDW-D206",s.healthStatus+" calls="+std::to_string(g_kilroy_hits.load()));
                if(s.diag.minimum<=Level::Trace)event(Level::Trace,"ENGINE","KDW-T404","effective factor="+std::to_string(g_kilroy_factor.load()));
                reportAt=now+60000;s.reportPending=true;}
            service_reports(s,s.reportWriter,GetTickCount64());
            Sleep(game?16:100);
        }
    }catch(...){native_filter();if(g_state){g_state->ready=false;g_state->hud.hide();event(Level::Critical,"BOOT","KDW-C001","worker stopped; native fallback");}}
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
extern "C" __declspec(dllexport) void __cdecl KilroyTravelNoteV1(unsigned note,unsigned ready,unsigned joined,unsigned pairs) noexcept {
    if(note>static_cast<unsigned>(kilroy::TravelNote::Rejoined))return;
    travelReady.store(ready);travelJoins.store(joined);travelHits.store(pairs);travelReason.store(note);
}
extern "C" __declspec(dllexport) void __cdecl KilroyPublishWorldV1(unsigned mask,unsigned state) noexcept {
    try{mailbox().put(weather_message(GetTickCount64(),mask,state));}catch(...){}
}

extern "C" __declspec(dllexport) void __cdecl KilroyPublishWorldV2(unsigned mask,unsigned state,unsigned controller,unsigned overrides) noexcept {
    try{mailbox().put(weather_message(GetTickCount64(),mask,state,controller,overrides));}catch(...){}
}
extern "C" __declspec(dllexport) void __cdecl KilroyPublishWorldV3(unsigned mask,unsigned state,unsigned controller,
        unsigned overrides,float cover,ULONGLONG captured) noexcept {
    try{mailbox().put(sky_message(GetTickCount64(),mask,state,controller,overrides,cover,captured));}catch(...){}
}
// Reader requests this synchronously on the game thread. Only scalar data crosses modules.
extern "C" __declspec(dllexport) kilroy::Gate __cdecl KilroySwitchSampleV1(
        kilroy::SwitchStability* chain,ULONGLONG now,ULONGLONG token,kilroy::SwitchReading* sample) noexcept {
    if(!chain || !sample)return kilroy::Gate::Guarded;
    return kilroy::handoff::probe(*chain,now,token,g_kilroy_hits.load(),*sample);
}
extern "C" __declspec(dllexport) void __cdecl KilroyPublishWorldV4(unsigned mask,unsigned state,unsigned controller,
        unsigned overrides,float cover,ULONGLONG captured,kilroy::Gate gate) noexcept {
    try{
        auto msg=kilroy::sky_message(GetTickCount64(),mask,state,controller,overrides,cover,captured);
        // A timed-out successful read cannot turn into an independent READY.
        msg.gate=msg.unavailable?((state==2 && (gate==kilroy::Gate::ReadyGap || gate==kilroy::Gate::Loading))?
            gate:kilroy::Gate::Service):gate;
        mailbox().put(msg);
    }catch(...){}
}
extern "C" __declspec(dllexport) int __cdecl KilroyReadWindV1(KilroyWindV1* out,uint32_t bytes) noexcept {
    return feed.read(out,bytes,GetTickCount64());
}
// The reader and core may be upgraded separately. V1-V5 remain unchanged.
extern "C" __declspec(dllexport) unsigned __cdecl KilroyPublishWorldV6(unsigned mask,unsigned state,
        unsigned controller,unsigned overrides,float cover,ULONGLONG captured,kilroy::Gate gate,
        unsigned player,unsigned ctl,kilroy::Proof proof,float precip) noexcept {
    try{
        auto msg=kilroy::sky_message(GetTickCount64(),mask,state,controller,overrides,cover,captured);
        msg.gate=msg.unavailable?((state==2 && (gate==kilroy::Gate::ReadyGap || gate==kilroy::Gate::Loading))?
            gate:kilroy::Gate::Service):gate;
        if(msg.captured && state==1){
            msg.evidence={player,ctl,proof};
            if(msg.hasController && gate==kilroy::Gate::Normal && mask && mask==player && mask==ctl &&
               proof==kilroy::Proof::Primary && !overrides && kilroy::valid_factor(precip))
                msg.precip=precip;
        }
        mailbox().put(msg);
    }catch(...){}
    return kilroy::handoff::available.load(std::memory_order_acquire)?0u:1u;
}

extern "C" __declspec(dllexport) unsigned __cdecl KilroyPublishWorldV5(unsigned mask,unsigned state,
        unsigned controller,unsigned overrides,float cover,ULONGLONG captured,kilroy::Gate gate,
        unsigned player,unsigned ctl,kilroy::Proof proof) noexcept {
    return KilroyPublishWorldV6(mask,state,controller,overrides,cover,captured,gate,player,ctl,proof,-1.f);
}
