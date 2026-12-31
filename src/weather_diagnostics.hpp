#pragma once
#include <windows.h>
#include <filesystem>
#include <string_view>
#include "weather_mailbox.hpp"
#include "wind_display.hpp"

namespace kilroy {
// Observe the normal installation paths without loading anything. A real
// publication takes precedence even when a loader uses a different path.
enum class Presence { Missing, Found, Unknown };
inline Presence file_presence(const std::filesystem::path& p) {
    const DWORD a=GetFileAttributesW(p.c_str());
    if(a!=INVALID_FILE_ATTRIBUTES)return a&FILE_ATTRIBUTE_DIRECTORY ? Presence::Unknown : Presence::Found;
    const auto e=GetLastError();
    return e==ERROR_PATH_NOT_FOUND || e==ERROR_FILE_NOT_FOUND ? Presence::Missing : Presence::Unknown;
}
inline const char* presence_name(Presence p) {
    return p==Presence::Found?"present":p==Presence::Missing?"missing":"unknown";
}
// Evidence only. BSX owns its recovery marker and decides whether to load plugins.
// Do not keep paths, log text or plugin names in the report.
enum class StartupEvidence { None, Marker, Interrupted, Configured };
inline const char* startup_name(StartupEvidence value) noexcept {
    switch(value){
    case StartupEvidence::Interrupted:return "safe_mode_interrupted";
    case StartupEvidence::Configured:return "safe_mode_configured";
    case StartupEvidence::Marker:return "marker_only";
    default:return "no_evidence";
    }
}
inline StartupEvidence classify_startup(bool marker,bool configured,std::string_view log) noexcept {
    // A marker exists briefly during every normal plugin load. Demand BSX's
    // explicit decision on the same line in this run, never an old log.
    while(marker && !log.empty()){
        const auto end=log.find('\n');
        const auto line=log.substr(0,end);
        if(line.find("SafeMode: interrupted plugin load:")!=line.npos &&
           line.find("no plugins loaded")!=line.npos)return StartupEvidence::Interrupted;
        if(end==log.npos)break;
        log.remove_prefix(end+1);
    }
    return configured?StartupEvidence::Configured:marker?StartupEvidence::Marker:StartupEvidence::None;
}
inline StartupEvidence startup_evidence(const std::filesystem::path& bsx) {
    // Called only by the existing inventory task, never from FRAME or the wind filter.
    const auto attrs=GetFileAttributesW(bsx.c_str());
    if(attrs==INVALID_FILE_ATTRIBUTES || (attrs&FILE_ATTRIBUTE_REPARSE_POINT))return StartupEvidence::None;
    const bool marker=file_presence(bsx/L"loading-plugin.txt")==Presence::Found;
    const auto ini=bsx/L"bsx.ini";
    const auto cfg=GetFileAttributesW(ini.c_str());
    const bool configured=cfg!=INVALID_FILE_ATTRIBUTES && !(cfg&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)) &&
        GetPrivateProfileIntW(L"BSX",L"SafeMode",0,ini.c_str())==1;
    if(!marker)return classify_startup(false,configured,{});
    char head[16384];
    DWORD used=0;
    const auto path=bsx/L"bsx.log";
    const auto file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
        nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(file!=INVALID_HANDLE_VALUE){
        BY_HANDLE_FILE_INFORMATION info{};
        FILETIME start{},exitTime{},kernel{},user{};
        if(GetFileInformationByHandle(file,&info) &&
           !(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) &&
           GetProcessTimes(GetCurrentProcess(),&start,&exitTime,&kernel,&user) &&
           CompareFileTime(&info.ftLastWriteTime,&start)>=0 &&
           !ReadFile(file,head,sizeof(head),&used,nullptr))used=0;
        CloseHandle(file);
    }
    return classify_startup(marker,configured,{head,used});
}
struct ReaderFiles {
    Presence reader=Presence::Unknown,host=Presence::Unknown,lua=Presence::Unknown;
    bool misplaced=false,readerLoaded=false,hostLoaded=false,luaLoaded=false,misplacedLua=false;
    StartupEvidence startup=StartupEvidence::None;
    bool travelLoaded=false,worldOff=false,snapshotsOff=false;
};
inline void refresh_modules(ReaderFiles& f) {
    f.travelLoaded=GetModuleHandleW(L"SimpleCinematicTravel.asi")!=nullptr;
    f.readerLoaded=GetModuleHandleW(L"KilroyWindWeather.dll")!=nullptr;
    f.hostLoaded=GetModuleHandleW(L"BSX.asi")!=nullptr;
    f.luaLoaded=GetModuleHandleW(L"BSX.Lua.dll")!=nullptr;
}
inline ReaderFiles reader_files(const std::filesystem::path& bin) {
    const auto plugins=bin/L"BSX"/L"plugins";
    ReaderFiles result{file_presence(plugins/L"KilroyWindWeather.dll"),file_presence(bin/L"BSX.asi"),
            file_presence(plugins/L"BSX.Lua.dll"),file_presence(bin/L"KilroyWindWeather.dll")==Presence::Found};
    if(result.lua==Presence::Missing){
        result.misplacedLua=file_presence(bin/L"BSX.Lua.dll")==Presence::Found;
    }
    refresh_modules(result);
    // Check only explicit off settings. Missing INIs use the provider defaults.
    if(result.reader==Presence::Found){
        auto disabled=[](const std::filesystem::path& path,const wchar_t* section,const wchar_t* key){
            const auto a=GetFileAttributesW(path.c_str());
            if(a==INVALID_FILE_ATTRIBUTES || (a&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)))return false;
            wchar_t value[12]{};
            return GetPrivateProfileStringW(section,key,L"",value,12,path.c_str())==1 && value[0]==L'0';
        };
        result.worldOff=disabled(bin/L"BSX"/L"bsx.ini",L"BSX",L"WorldReady");
        result.snapshotsOff=disabled(plugins/L"BSX.Lua.dll.ini",L"Lua",L"SnapshotProvider");
    }
    if(result.reader==Presence::Found && !result.readerLoaded && !result.luaLoaded)
        result.startup=startup_evidence(bin/L"BSX");
    return result;
}
inline FieldState observed_field(const WeatherMessage& w,uint64_t now){
    if(w.gate==Gate::Loading && w.at && !w.safe)return {FieldStatus::Paused,0,Weather::Unknown};
    if((w.unavailable || w.conflict) && fresh(w,now) && !world_paused(w,now))return {};
    return field_state(w,now);
}
enum class ReaderState { Live, Paused, Stale, Empty, UnknownFlags, Missing, Misplaced, HostMissing,
                         LuaMissing, NotLoaded, NoFrames, NoSnapshot, Unverified, Duplicate, LuaMisplaced, Conflict, SafeMode, Configured, Marker, HostInactive, BuildPending, WorldOff, SnapshotsOff };
struct ReaderAdvice { const char* code;const wchar_t* brief;const char* help; };
inline ReaderState reader_state(FieldState f,bool unavailable,const ReaderFiles& files,bool buildPending=false) {
    if(f.status==FieldStatus::Live)
        return f.kind!=Weather::Unknown?ReaderState::Live:f.mask?ReaderState::UnknownFlags:ReaderState::Empty;
    if(f.status==FieldStatus::Paused)return ReaderState::Paused;
    if(f.status==FieldStatus::Stale)return ReaderState::Stale;
    // Report the path evidence only while waiting. A real frame, pause or
    // expired reading still outranks the inventory. Never guess which copy ran.
    if(files.misplaced && files.reader==Presence::Found)return ReaderState::Duplicate;
    if(!unavailable && !files.readerLoaded){
        if(files.reader==Presence::Missing)return files.misplaced?ReaderState::Misplaced:ReaderState::Missing;
        if(files.reader==Presence::Unknown)return ReaderState::Unverified;
        if(!files.hostLoaded && files.host==Presence::Missing)return ReaderState::HostMissing;
    }
    if(!files.luaLoaded && files.lua==Presence::Missing && files.misplacedLua)return ReaderState::LuaMisplaced;
    if(!unavailable && !files.readerLoaded){
        if(!files.hostLoaded && files.host==Presence::Found)return ReaderState::HostInactive;
        if(files.hostLoaded && !files.luaLoaded){
            if(files.startup==StartupEvidence::Interrupted)return ReaderState::SafeMode;
            if(files.startup==StartupEvidence::Configured)return ReaderState::Configured;
            if(files.startup==StartupEvidence::Marker)return ReaderState::Marker;
        }
    }
    if(buildPending && files.hostLoaded && files.reader==Presence::Found)return ReaderState::BuildPending;
    if(!unavailable && !files.readerLoaded)return ReaderState::NotLoaded;
    if(!files.luaLoaded && files.lua==Presence::Missing)return ReaderState::LuaMissing;
    if(files.hostLoaded && files.readerLoaded){
        if(files.worldOff)return ReaderState::WorldOff;
        if(files.snapshotsOff && files.luaLoaded)return ReaderState::SnapshotsOff;
    }
    return unavailable?ReaderState::NoSnapshot:ReaderState::NoFrames;
}
inline ReaderAdvice reader_advice(ReaderState state) {
    switch(state) {
    case ReaderState::Conflict:return {"clock_conflict",L"Conflicting weather. Waiting for data.","Weather readings disagree at the same time. Waiting for a newer reading."};
    case ReaderState::Live:return {"live",nullptr,"Field weather available."};
    case ReaderState::Paused:return {"world_paused",L"Native wind until play resumes","Wait until gameplay resumes."};
    case ReaderState::Stale:return {"stale",L"Reading expired. Check BSX if it lasts.","Wait for a new reading. If this persists during play, check the BSX log."};
    case ReaderState::Empty:return {"zero_mask",L"Reader active. No weather flags yet.","Reader active. The field returned no weather flags. Check again outdoors."};
    case ReaderState::UnknownFlags:return {"unknown_mask",L"Unknown weather flags. Check versions.","Unsupported weather flags. Check the game, BSX and Wind versions."};
    case ReaderState::Missing:return {"reader_missing",L"Add the weather reader for Adaptive.","Install KilroyWindWeather.dll in bin64/BSX/plugins for Adaptive."};
    case ReaderState::Misplaced:return {"reader_misplaced",L"Move the reader to bin64/BSX/plugins.","With the game closed, move KilroyWindWeather.dll from bin64 to bin64/BSX/plugins."};
    case ReaderState::Duplicate:return {"reader_duplicate",L"Reader found in two locations.","KilroyWindWeather.dll is in bin64 and BSX/plugins. With the game closed, keep the matching reader in bin64/BSX/plugins."};
    case ReaderState::LuaMisplaced:return {"lua_misplaced",L"Check BSX.Lua.dll in BSX/plugins.","BSX.Lua.dll was found in bin64. With the game closed, restore it under bin64/BSX/plugins from the matching BSX package."};
    case ReaderState::HostMissing:return {"bsx_missing",L"Check for BSX.asi in bin64.","Check for bin64/BSX.asi and its matching BSX package."};
    case ReaderState::LuaMissing:return {"lua_missing",L"Check BSX.Lua.dll in BSX/plugins.","Check for bin64/BSX/plugins/BSX.Lua.dll from the matching BSX package."};
    case ReaderState::WorldOff:return {"bsx_world_off",L"WorldReady=0 in BSX/bsx.ini.","Adaptive needs WorldReady=1 in [BSX] in BSX/bsx.ini. Check it with the game closed, then restart."};
    case ReaderState::SnapshotsOff:return {"bsx_snapshots_off",L"SnapshotProvider=0 in BSX.Lua.dll.ini.","Adaptive needs SnapshotProvider=1 in [Lua] in BSX/plugins/BSX.Lua.dll.ini. Check it with the game closed, then restart."};
    case ReaderState::SafeMode:return {"bsx_safe_mode",L"BSX Safe Mode. Check BSX/bsx.log.","BSX stopped plugin loading after an interruption. Close the game, check BSX/bsx.log and back up BSX. Repair the listed plugin before clearing BSX/loading-plugin.txt and restarting. If it returns, keep the logs."};
    case ReaderState::Configured:return {"bsx_safe_mode_setting",L"SafeMode=1 in BSX/bsx.ini.","BSX Safe Mode is configured. When troubleshooting is complete, close the game, check SafeMode in BSX/bsx.ini and restart."};
    case ReaderState::Marker:return {"bsx_marker",L"BSX startup marker. Check bsx.log.","Reader inactive. A startup marker alone cannot confirm Safe Mode. Check BSX/bsx.log before changing anything."};
    case ReaderState::HostInactive:return {"bsx_not_loaded",L"BSX.asi on disk but inactive.","Check the ASI loader and BSX startup log. Restore BSX from the release paired with CDAL."};
    case ReaderState::BuildPending:return {"bsx_build_pending",L"Check BSX support for this patch.","CDAL matched the game but BSX checks are pending. Check CDAL updates and BSX/bsx.log. Keep build checks enabled."};
    case ReaderState::NotLoaded:return {"reader_not_loaded",L"Reader on disk. Check the BSX log.","Reader found but not loaded. Check BSX startup and plugin loading in its log."};
    case ReaderState::NoFrames:return {"awaiting_frames",L"Reader loaded. Waiting for BSX.","Reader loaded. If this persists during play, check BSX frame events."};
    case ReaderState::NoSnapshot:return {"no_snapshot",L"Waiting for BSX world data.","Load a save after BSX starts. If this persists, check WorldReady and BSX.Lua SnapshotProvider."};
    default:return {"unverified",L"Check access to BSX/plugins.","Unable to verify the weather reader file. Check the BSX plugins folder."};
    }
}
// One snapshot drives F10, menu status and the support report. A full
// target can be a deliberate choice, unlike a native safety bypass.
inline const char* adaptive_reason(const WindDisplay& v,ReaderState state,bool bypass) noexcept {
    if(v.mode!=Mode::Adaptive)return "not_adaptive";
    if(!v.operational)return issue_name(v.issue);
    if(v.checkingOverride)return "checking_override_exit";
    if(v.smartProbing)return "smart_checking_dry_field";
    if(v.yielding)return "override_active";
    if(state!=ReaderState::Live)return reader_advice(state).code;
    if(bypass)return "native_bypass";
    switch(v.full){
    case FullTarget::Calm:return "calm_100";
    case FullTarget::Storm:return "storm";
    case FullTarget::StormExit:return "storm_exit_check";
    case FullTarget::Handoff:return "weather_transition";
    case FullTarget::WindOnly:return "wind_only_100";
    case FullTarget::Response:return "weather_response_100";
    case FullTarget::Rounded:return "rounded_target";
    default:return v.actual==100 && v.target<100?"returning_to_target":
                   v.smartScaling?"smart_scaling_confirmed_dry":"tracking";
    }
}
// Remember brief gaps even if the next good sample beats the report writer.
// A restored weather command is not proof of measured output recovery.
struct AdaptiveHistory {
    bool waiting=false,seenLive=false;
    uint64_t gaps=0,returns=0;
    ReaderState lastGap=ReaderState::Unverified;
    void observe(const WindDisplay& v,ReaderState reader,bool bypass) noexcept {
        if(v.mode!=Mode::Adaptive || !v.operational || v.yielding ||
           reader==ReaderState::Paused){waiting=false;return;}
        if(reader==ReaderState::Live)seenLive=true;
        if(!seenLive && (reader==ReaderState::Unverified || reader==ReaderState::NoSnapshot ||
           reader==ReaderState::NoFrames))return;
        if(reader!=ReaderState::Live){
            if(!waiting)++gaps;
            lastGap=reader;waiting=true;
        }else if(waiting && !bypass){
            ++returns;waiting=false;
        }
    }
};
inline std::string menu_status(const WindDisplay& v,ReaderState state) {
    if(v.issue==WindIssue::Settings && startup_notice(v.notice))return profile_advice(v.notice).detail;
    if(v.issue!=WindIssue::None){
        std::string status="Native wind. ";
        for(auto p=issue_hint(v.issue);*p;++p)status+=static_cast<char>(*p);
        return status;
    }
    if(v.notice!=ProfileNotice::None)return profile_advice(v.notice).detail;
    if(v.checkingOverride)return "Native wind. Confirming the weather override has ended.";
    if(v.smartProbing)return "Smart is checking one override for up to 3 seconds of steady dry field weather.";
    if(v.smartScaling)return "Smart has resumed field scaling with one persistent override.";
    if(v.yielding)return "Native wind while a weather override is active.";
    if(v.field.status==FieldStatus::Paused)return "Native wind until gameplay resumes.";
    if(v.mode==Mode::Vanilla)return "Vanilla comparison. Native wind.";
    if(v.mode==Mode::Serenity)return "Serenity. Fixed wind target of 8%.";
    if(v.mode==Mode::Manual && !v.automatic)return "Manual wind. The weather reader is optional.";
    if(state==ReaderState::Live && v.full!=FullTarget::None){
        std::string status;
        for(auto p=full_target_hint(v.full);p && *p;++p)status+=static_cast<char>(*p);
        return status;
    }
    if(state==ReaderState::Live && v.skyState!=SkyState::None){
        std::string status;
        for(auto p=sky_status(v.skyState);*p;++p)status+=static_cast<char>(*p);
        return status;
    }
    if(state==ReaderState::Live)return "Adaptive active. Field weather available.";
    return std::string(v.mode==Mode::Adaptive?"Native wind. ":"Auto using Manual. ")+reader_advice(state).help;
}
// Coalesce noisy field changes. Always emit the last state when the cooldown
// ends, even if the field has stopped changing. Core blockers skip the wait.
struct WeatherLogGate {
    uint64_t next=0;
    bool pending=false;
    bool due(uint64_t now,bool changed,bool urgent){
        pending|=changed;
        if(!urgent && (!pending || now<next))return false;
        pending=false;next=now+1000;return true;
    }
};
// The writer checks busy/completion first. Keep queued work across cooldowns.
inline bool report_due(bool pending,uint64_t last,uint64_t retry,uint64_t now) noexcept {
    return pending && now>=retry && (!last || (now>=last && now-last>=2500));
}
}
