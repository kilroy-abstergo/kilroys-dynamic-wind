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
        require(reader_state({},false,files)==ReaderState::NotLoaded);
        require(reader_state({},true,files)==ReaderState::NoSnapshot);
        files.readerLoaded=true;
        require(reader_state({},false,files)==ReaderState::NoFrames);
        fs::remove_all(folder);
        std::cout<<"PASS "<<checks<<" reader path and dependency diagnostics\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
