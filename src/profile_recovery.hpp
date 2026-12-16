#pragma once
#include "settings.hpp"
#include <cstdio>

namespace kilroy::recovery {
// A companion stores exact, independently parsed INI bytes behind a fixed
// length checksum. It is only consumed by Wind, never promoted over the INI.
inline fs::path file(const fs::path& profile){return profile.wstring()+L".lastgood";}
constexpr size_t prefix=sizeof("KDW-RECOVERY-1 0000000000000000\n")-1;
// Reserve the checksum header separately. The primary keeps its 1 MiB limit.
constexpr size_t maxCopy=settings_io::maxBytes+prefix;
inline std::string header(std::string_view payload){
    uint64_t hash=14695981039346656037ull;
    for(unsigned char ch:payload){hash^=ch;hash*=1099511628211ull;}
    char line[64]{};
    std::snprintf(line,sizeof(line),"KDW-RECOVERY-1 %016llx\n",static_cast<unsigned long long>(hash));
    return line;
}
inline bool validated_payload(const std::string& payload,Settings& result){
    settings_io::Profile ini(payload);
    auto candidate=parse_settings(ini);
    if(!candidate.valid || !candidate.bindingsOK || candidate.legacy)return false;
    result=std::move(candidate);
    return true;
}
inline bool decode(const SettingsRevision& copy,Settings& result){
    if(!copy.exists || copy.bytes.size()<=prefix || copy.bytes.size()>maxCopy)return false;
    const auto payload=copy.bytes.substr(prefix);
    if(copy.bytes.compare(0,prefix,header(payload))!=0)return false;
    return validated_payload(payload,result);
}
inline bool checkpoint(const fs::path& profile,const SettingsRevision& saved) noexcept {
    try{
        if(!saved.exists || saved.bytes.size()>settings_io::maxBytes)return false;
        // Do not displace a working backup with bytes we could not recover.
        Settings verified;
        if(!validated_payload(saved.bytes,verified))return false;
        const auto dest=file(profile);
        SettingsRevision old;
        if(!settings_io::snapshot(dest,old,maxCopy))return false;
        // Never claim a pre-existing foreign file at this name.
        if(old.exists && old.bytes.compare(0,15,"KDW-RECOVERY-1 ")!=0)return false;
        const std::string bytes=header(saved.bytes)+saved.bytes;
        settings_io::SourceRevision primary{profile,saved};
        if(old.exists && old.bytes==bytes)return primary.current();
        static std::atomic<unsigned long> seq{0};
        const auto tmp=dest.wstring()+L"."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(++seq)+L".tmp";
        return settings_io::replace_file(dest,tmp,old,bytes,maxCopy,&primary)==SaveIssue::None;
    }catch(...){return false;}
}
inline bool available(const fs::path& profile,Settings& result) noexcept {
    try{
        SettingsRevision damaged,copy;
        if(!settings_io::snapshot(profile,damaged) || !damaged.exists)return false;
        settings_io::Profile ini(damaged.bytes);
        // Only unversioned and unambiguously schema-2 files can recover.
        if(!ini.compatible_recovery_schema() || parse_settings(ini).valid)return false;
        Settings candidate;
        if(!settings_io::snapshot(file(profile),copy,maxCopy) || !decode(copy,candidate))return false;
        // A repaired or replaced primary takes priority over an offer made
        // from an earlier snapshot, even if the companion is still valid.
        settings_io::SourceRevision source{profile,damaged};
        if(!source.current())return false;
        result=std::move(candidate);
        return true;
    }catch(...){return false;}
}
}
