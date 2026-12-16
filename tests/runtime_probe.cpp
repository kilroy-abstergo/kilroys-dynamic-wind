// Standalone SDK probe. Read public runtime metadata only. No game or CDAL initialization.
#include "runtime_check.hpp"
#include "atmosphere.hpp"
#include <iostream>
#include <filesystem>
using namespace kilroy;
#ifndef _WIN32
using FARPROC=void(*)();
#endif
namespace {
unsigned apiCalls=0,versionCalls=0,apiLevel=requiredApi;
const char* advertised="0.9.2";
uint32_t __cdecl api(){++apiCalls;return apiLevel;}
const char* __cdecl version(){++versionCalls;return advertised;}
bool guard_cases(){
    // Drop each required symbol in turn. Even the version getters must
    // remain untouched when this is an incomplete shared library.
    const auto inspect=[](std::string_view missing){
        return inspect_exports([missing](const char* name)->FARPROC{
            if(missing==name)return nullptr;
            if(std::string_view(name)=="cdal_library_version")return reinterpret_cast<FARPROC>(&version);
            return reinterpret_cast<FARPROC>(&api);
        });
    };
    unsigned rejected=0;
    for(auto symbol:runtimeImports){
        const auto info=inspect(symbol);
        if(info.issue!=WindIssue::Interface || symbol!=std::string_view(info.missingExport) ||
           apiCalls || versionCalls)return false;
        ++rejected;
    }
    apiLevel=9;
    if(inspect("").issue!=WindIssue::Interface || versionCalls)return false;
    apiLevel=requiredApi;advertised=nullptr;
    const auto unnamed=inspect("");
    if(unnamed.issue!=WindIssue::None || unnamed.version!="unavailable")return false;
    advertised="0.9.2";
    if(inspect("").issue!=WindIssue::None)return false;

    constexpr uint32_t required[]={1,2,3};
    unsigned tested=0,accepted=0;
    for(unsigned match=0;match<2;++match)for(unsigned named=0;named<2;++named)
    for(unsigned flags=0;flags<32;++flags)for(unsigned stored=0;stored<8;++stored)
    for(unsigned change=0;change<5;++change){
        unsigned probes=0,reads=0;
        auto read=[&]{
            DatabaseStamp d{match!=0,named?"future-game-revision":"",flags};
            if(++reads==2){
                if(change==1)d.matched=false;
                if(change==2)d.name="newer-revision";
                if(change==3)d.flags&=~1u;
                if(change==4)d.flags|=0x80000000u;
            }
            return d;
        };
        const auto support=check_wind_data(required,read,[&](uint32_t id){
            ++probes;
            return (stored & (1u<<(id-1)))!=0;
        },1u);
        const bool initial=match && named && (flags&1u);
        const bool eligible=initial && stored==7;
        const bool good=eligible && (change==0 || change==4);
        if(support.ready!=good || reads!=(eligible?2u:1u) || (!initial && probes))return false;
        if(initial && !eligible){
            const auto firstMissing=!(stored&1u)?1u:!(stored&2u)?2u:3u;
            if(support.missing!=firstMissing || probes!=firstMissing ||
               std::string_view(support.status)!="missing_wind_data")return false;
        }
        if(eligible && !good && std::string_view(support.status)!="database_changed")return false;
        WindSettings s;s.mode=Mode::Manual;s.manual=.05f;
        const auto result=response(s,support.ready,{100,0,true},100);
        if(result.bypass==good || result.target!=(good?.05f:1.f))return false;
        ++tested;
        if(support.ready)++accepted;
    }
    std::cout<<"PASS "<<rejected<<" omitted CDAL exports and "<<tested<<" database update cases ("
             <<accepted<<" eligible, "<<tested-accepted<<" native).\n";
    return true;
}
}
static int metadata_cases(){
    unsigned cases=0,accepted=0;
    for(auto v:{"0.9.1","0.9.2","0.9.3","0.9.1-dev","0.9.2-beta","0.10.0",""})for(unsigned level:{0u,9u,10u,11u,12u})
    for(auto lost:{"cdal_api_version","cdal_library_version",""}){
        unsigned a=0,b=0;
        apiLevel=level;advertised=v;apiCalls=versionCalls=0;
        auto result=inspect_exports([&](std::string_view name)->FARPROC{
            const bool ver=name=="cdal_library_version";
            // An export which vanishes on its second lookup must not be invoked.
            if(name==lost && ++(ver?b:a)>1)return nullptr;
            if(ver)return reinterpret_cast<FARPROC>(&version);
            return reinterpret_cast<FARPROC>(&api);
        });
        const bool live=!*lost;
        const auto expected=live && level>=10 ? WindIssue::None : WindIssue::Interface;
        if(result.issue!=expected || apiCalls!=unsigned(live) ||
           versionCalls!=unsigned(live && level>=10))return 7;
        if(result.version!=(live && level>=10 && *v ? v : "unavailable"))return 8;
        if(result.issue==WindIssue::None)++accepted;
        ++cases;
    }
    std::cout<<"PASS "<<cases<<" simulated metadata and lookup changes, "<<accepted<<" eligible. No DLL loaded.\n";
    return 0;
}
#ifndef _WIN32
int main(){return guard_cases()?metadata_cases():6;}
#else
int wmain(int argc,wchar_t** argv){
    if(!guard_cases())return 6;
    if(auto result=metadata_cases())return result;
    if(argc==1)return 0;
    if(argc!=3 || !std::filesystem::path(argv[1]).is_absolute())return 2;
    const auto module=LoadLibraryExW(argv[1],nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!module)return 3;
    const auto info=inspect_runtime(module);
    const auto expected=std::filesystem::path(argv[2]).string();
    FreeLibrary(module);
    std::cout<<"CDAL "<<info.version<<" API "<<info.api<<" blocker="<<issue_name(info.issue)<<"\n";
    if(info.issue!=WindIssue::None || info.version!=expected || info.api<requiredApi)return 4;
    WindSettings s;s.mode=Mode::Manual;s.manual=.05f;
    for(bool matched:{false,true}){
        Front front;
        const auto cmd=front.resolve(s,info.issue==WindIssue::None && matched,{100,0,true},100);
        float applied=1;
        for(int i=0;i<800;++i){
            const auto tick=front.resolve(s,info.issue==WindIssue::None && matched,{100,0,true},100+16*i);
            applied=front.apply(applied,tick,.016);
        }
        if(cmd.bypass==matched || cmd.target!=(matched?.05f:1.f) || applied!=cmd.target)return 5;
    }
    std::cout<<"PASS runtime metadata and imports. Simulated ready target 5%, blocked target 100%.\n";
}
#endif
