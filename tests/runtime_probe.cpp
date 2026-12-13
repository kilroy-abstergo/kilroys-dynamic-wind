// Standalone SDK probe. Read public runtime metadata only. No game or CDAL initialization.
#include "runtime_check.hpp"
#include "atmosphere.hpp"
#include <iostream>
#include <filesystem>
using namespace kilroy;
int wmain(int argc,wchar_t** argv){
    if(argc!=3 || !std::filesystem::path(argv[1]).is_absolute())return 2;
    const auto module=LoadLibraryExW(argv[1],nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!module)return 3;
    const auto info=inspect_runtime(module);
    const auto expected=std::filesystem::path(argv[2]).string();
    FreeLibrary(module);
    std::cout<<"CDAL "<<info.version<<" API "<<info.api<<" blocker="<<issue_name(info.issue)<<"\n";
    if(info.issue!=WindIssue::None || info.version!=expected || info.api!=10)return 4;
    WindSettings s;s.mode=Mode::Manual;s.manual=.05f;
    for(bool matched:{false,true}){
        Front front;
        const auto cmd=front.resolve(s,info.issue==WindIssue::None && matched,{100,0,true},100);
        float applied=1;
        for(int i=0;i<800;++i)applied=advance(applied,cmd,.016);
        if(cmd.bypass==matched || cmd.target!=(matched?.05f:1.f) || applied!=cmd.target)return 5;
    }
    std::cout<<"PASS runtime metadata and imports. Simulated ready target 5%, blocked target 100%.\n";
}
