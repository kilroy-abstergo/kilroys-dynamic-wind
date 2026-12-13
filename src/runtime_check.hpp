#pragma once
#include <windows.h>
#include <cstdint>
#include <string>
#include <string_view>
#include "wind_status.hpp"

namespace kilroy {
constexpr unsigned requiredApi=10;
inline WindIssue runtime_check(std::string_view version,unsigned api,bool complete) {
    if(version!="0.9.1" && version!="0.9.2")return WindIssue::Version;
    if(api!=requiredApi || !complete)return WindIssue::Interface;
    return WindIssue::None;
}
struct RuntimeInfo {
    std::string version="unavailable";
    unsigned api=0;
    WindIssue issue=WindIssue::Missing;
};
inline RuntimeInfo inspect_runtime(HMODULE module) {
    RuntimeInfo r;
    if(!module)return r;
    auto version=reinterpret_cast<const char*(__cdecl*)()>(GetProcAddress(module,"cdal_library_version"));
    auto api=reinterpret_cast<uint32_t(__cdecl*)()>(GetProcAddress(module,"cdal_api_version"));
    if(!version || !api){r.issue=WindIssue::Interface;return r;}
    if(auto name=version())r.version=name;
    r.api=api();
    // Check all delay imports before the first SDK call, including cleanup.
    for(auto name:{"cdal_init_ex","cdal_address","cdal_lookup","cdal_require",
            "cdal_build_name","cdal_build_matched","cdal_last_error","cdal_hook_function_id",
            "cdal_read_original","cdal_unhook"}){
        if(!GetProcAddress(module,name)){r.issue=WindIssue::Interface;return r;}
    }
    r.issue=runtime_check(r.version,r.api,true);
    return r;
}
}
