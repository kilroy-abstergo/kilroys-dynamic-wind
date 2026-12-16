#pragma once
#include <windows.h>
#include <cstdint>
#include <string>
#include <string_view>
#include "wind_status.hpp"

namespace kilroy {
constexpr unsigned requiredApi=10;
// CDAL extends its C ABI by appending functions. Release labels are diagnostic only.
inline WindIssue runtime_check(unsigned api,bool complete) {
    return complete && api>=requiredApi ? WindIssue::None : WindIssue::Interface;
}
struct RuntimeInfo {
    std::string version="unavailable";
    unsigned api=0;
    WindIssue issue=WindIssue::Missing;
    const char* missingExport="";
};
inline constexpr const char* runtimeImports[]={
    "cdal_library_version","cdal_api_version","cdal_init_ex","cdal_address","cdal_lookup",
    "cdal_require","cdal_build_name","cdal_build_matched","cdal_build_supports","cdal_build_flags",
    "cdal_last_error","cdal_hook_function_id","cdal_read_original","cdal_unhook"
};
template<class Lookup> inline RuntimeInfo inspect_exports(Lookup lookup){
    RuntimeInfo r;
    r.issue=WindIssue::Interface;
    // No linked or optional calls until every required symbol is accounted for.
    for(auto name:runtimeImports){
        if(!lookup(name)){r.missingExport=name;return r;}
    }
    const auto api=reinterpret_cast<uint32_t(__cdecl*)()>(lookup("cdal_api_version"));
    const auto version=reinterpret_cast<const char*(__cdecl*)()>(lookup("cdal_library_version"));
    if(!api || !version)return r;
    r.api=api();
    r.issue=runtime_check(r.api,true);
    if(r.issue!=WindIssue::None)return r;
    if(const auto name=version();name && *name)r.version=name;
    return r;
}
inline RuntimeInfo inspect_runtime(HMODULE module) {
    if(!module)return {};
    return inspect_exports([module](const char* name){return GetProcAddress(module,name);});
}

// Public metadata from the shared CDAL instance. An earlier client may have
// initialized it with scanning enabled. A stored requirement must already
// exist before a feature lookup is allowed to do any further work.
struct DatabaseStamp {
    bool matched=false;
    std::string name;
    uint32_t flags=0;
};
struct WindSupport {
    const char* status="not_checked";
    uint32_t missing=0;
    bool ready=false;
};
template<class Entries,class ReadStamp,class Supports>
inline WindSupport check_wind_data(const Entries& ids,ReadStamp read,Supports supports,uint32_t valuesFlag){
    const auto start=read();
    if(!start.matched)return {"no_exact_match"};
    if(start.name.empty())return {"missing_build_name"};
    if(!(start.flags & valuesFlag))return {"no_stored_values"};
    for(const auto id:ids){
        if(!supports(id))return {"missing_wind_data",id};
    }
    const auto end=read();
    if(!end.matched || end.name!=start.name || !(end.flags & valuesFlag))return {"database_changed"};
    return {"stored_wind_data",0,true};
}
}
