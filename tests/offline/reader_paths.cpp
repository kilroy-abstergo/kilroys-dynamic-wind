// Windows offline fixture. No process attachment, module loading or game files.
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include "../../src/weather_diagnostics.hpp"

int main(){
    using namespace kilroy;
    namespace fs=std::filesystem;
    try{
        const auto folder=fs::temp_directory_path()/(L"KDW-paths-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
        unsigned checks=0;
        auto require=[&](bool ok){if(!ok)throw std::runtime_error("failed path assertion "+std::to_string(checks+1));++checks;};
        require(fs::create_directory(folder));
        auto plugins=folder/L"BSX"/L"plugins";
        require(fs::create_directories(plugins));
        const auto reader=L"KilroyWindWeather.dll",lua=L"BSX.Lua.dll";
        std::ofstream(folder/L"BSX.asi")<<"inert fixture";
        std::ofstream(folder/reader)<<"old";
        std::ofstream(plugins/reader)<<"current";
        std::ofstream(folder/lua)<<"flattened";
        auto files=reader_files(folder);
        require(files.misplaced && files.misplacedLua);
        auto state=reader_state({},false,files);
        require(state==ReaderState::Duplicate && std::string(reader_advice(state).code)=="reader_duplicate");
        WindDisplay view;view.mode=Mode::Adaptive;
        require(menu_status(view,state).find("bin64/BSX/plugins")!=std::string::npos);
        for(const auto unavailable : {false,true}){
            require(reader_state(field_state(weather_message(100,32,1),100),unavailable,files)==ReaderState::Live);
            require(reader_state(field_state(weather_message(100,0,0),100),unavailable,files)==ReaderState::Paused);
            require(reader_state(field_state(weather_message(100,32,1),2000),unavailable,files)==ReaderState::Stale);
        }
        fs::rename(folder/reader,folder/L"KilroyWindWeather.dll.disabled");
        files=reader_files(folder);
        state=reader_state({},false,files);
        require(state==ReaderState::LuaMisplaced && std::string(reader_advice(state).code)=="lua_misplaced");
        require(menu_status(view,state).find("BSX.Lua.dll")!=std::string::npos);
        files.readerLoaded=true;
        require(reader_state({},true,files)==ReaderState::LuaMisplaced);
        files.luaLoaded=true;
        require(reader_state({},true,files)==ReaderState::NoSnapshot);
        fs::rename(folder/lua,plugins/lua);
        files=reader_files(folder);
        require(!files.misplacedLua && !files.misplaced);
        require(reader_state({},false,files)==ReaderState::HostInactive);
        files.hostLoaded=true;
        require(reader_state({},false,files)==ReaderState::NotLoaded);
        require(reader_state({},false,files,true)==ReaderState::BuildPending);
        const auto bsx=folder/L"BSX";
        const auto log=bsx/L"bsx.log";
        const auto marker=bsx/L"loading-plugin.txt";
        const char* stopped="error SafeMode: interrupted plugin load: BSX.Lua (BSX.Lua.dll, load); no plugins loaded.\n";
        std::ofstream(log)<<stopped;
        require(startup_evidence(bsx)==StartupEvidence::None);
        std::ofstream(marker)<<"BSX.Lua";
        files=reader_files(folder);files.hostLoaded=true;
        require(reader_state({},false,files)==ReaderState::SafeMode);
        require(reader_state(field_state(weather_message(100,32,1),100),false,files)==ReaderState::Live);
        require(reader_state(field_state(weather_message(100,0,0),100),false,files)==ReaderState::Paused);
        files.readerLoaded=true;
        require(reader_state({},false,files)==ReaderState::NoFrames);
        require(fs::exists(marker));
        HANDLE old=CreateFileW(log.c_str(),FILE_WRITE_ATTRIBUTES,0,nullptr,OPEN_EXISTING,0,nullptr);
        FILETIME epoch{0,1};
        require(old!=INVALID_HANDLE_VALUE && SetFileTime(old,nullptr,nullptr,&epoch));
        CloseHandle(old);
        require(startup_evidence(bsx)==StartupEvidence::Marker);
        std::ofstream(log)<<"SafeMode: interrupted plugin load: old\nno plugins loaded";
        require(startup_evidence(bsx)==StartupEvidence::Marker);
        std::ofstream(log)<<std::string(17000,'x')<<stopped;
        require(startup_evidence(bsx)==StartupEvidence::Marker);
        fs::remove(marker);
        std::ofstream(bsx/L"bsx.ini")<<"[BSX]\nSafeMode=1\n";
        files=reader_files(folder);files.hostLoaded=true;
        require(reader_state({},false,files)==ReaderState::Configured);
        require(reader_state({},true,files)==ReaderState::NoSnapshot);
        files.readerLoaded=true;
        require(reader_state({},false,files)==ReaderState::NoFrames);
        std::ofstream(bsx/L"bsx.ini")<<"[BSX]\nWorldReady=0\n";
        std::ofstream(plugins/L"BSX.Lua.dll.ini")<<"[Lua]\nSnapshotProvider=0\n";
        files=reader_files(folder);
        files.hostLoaded=files.luaLoaded=files.readerLoaded=true;
        require(reader_state({},false,files)==ReaderState::WorldOff);
        files.worldOff=false;
        require(reader_state({},true,files)==ReaderState::SnapshotsOff);
        require(reader_state(field_state(weather_message(200,16,1),200),true,files,true)==ReaderState::Live);
        require(classify_startup(true,false,"SafeMode: interrupted plugin load: ignore\nno plugins loaded")==StartupEvidence::Marker);
        require(classify_startup(false,false,stopped)==StartupEvidence::None);
        fs::remove_all(folder);
        std::cout<<"PASS "<<checks<<" reader path and dependency diagnostics\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
