#pragma once
#include <windows.h>
#include <filesystem>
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
struct ReaderFiles {
    Presence reader=Presence::Unknown,host=Presence::Unknown,lua=Presence::Unknown;
    bool misplaced=false,readerLoaded=false,hostLoaded=false,luaLoaded=false,misplacedLua=false;
};
inline void refresh_modules(ReaderFiles& f) {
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
    return result;
}
inline FieldState observed_field(const WeatherMessage& w,uint64_t now){
    if((w.unavailable || w.conflict) && fresh(w,now) && !world_paused(w,now))return {};
    return field_state(w,now);
}
enum class ReaderState { Live, Paused, Stale, Empty, UnknownFlags, Missing, Misplaced, HostMissing,
                         LuaMissing, NotLoaded, NoFrames, NoSnapshot, Unverified, Duplicate, LuaMisplaced, Conflict };
struct ReaderAdvice { const char* code;const wchar_t* brief;const char* help; };
inline ReaderState reader_state(FieldState f,bool unavailable,const ReaderFiles& files) {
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
    if(!unavailable && !files.readerLoaded)return ReaderState::NotLoaded;
    if(!files.luaLoaded && files.lua==Presence::Missing)return ReaderState::LuaMissing;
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
    case ReaderState::NotLoaded:return {"reader_not_loaded",L"Reader on disk. Check the BSX log.","Reader found but not loaded. Check BSX startup and plugin loading in its log."};
    case ReaderState::NoFrames:return {"awaiting_frames",L"Reader loaded. Waiting for BSX.","Reader loaded. If this persists during play, check BSX frame events."};
    case ReaderState::NoSnapshot:return {"no_snapshot",L"Waiting for BSX world data.","Load a save after BSX starts. If this persists, check WorldReady and BSX.Lua SnapshotProvider."};
    default:return {"unverified",L"Check access to BSX/plugins.","Unable to verify the weather reader file. Check the BSX plugins folder."};
    }
}
inline std::string menu_status(const WindDisplay& v,ReaderState state) {
    if(v.issue==WindIssue::Settings && startup_notice(v.notice))return profile_advice(v.notice).detail;
    if(v.issue!=WindIssue::None){
        std::string status="Native wind. ";
        for(auto p=issue_hint(v.issue);*p;++p)status+=static_cast<char>(*p);
        return status;
    }
    if(v.notice!=ProfileNotice::None)return profile_advice(v.notice).detail;
    if(v.checkingOverride)return "Native wind. Confirming the weather override has ended.";
    if(v.yielding)return "Native wind while a weather override is active.";
    if(v.field.status==FieldStatus::Paused)return "Native wind until gameplay resumes.";
    if(v.mode==Mode::Vanilla)return "Vanilla comparison. Native wind.";
    if(v.mode==Mode::Serenity)return "Serenity. Fixed wind target of 8%.";
    if(v.mode==Mode::Manual && !v.automatic)return "Manual wind. The weather reader is optional.";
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
