#pragma once
#include <windows.h>
#include "atmosphere.hpp"
#include "hotkeys.hpp"
#include <filesystem>
#include <fstream>
namespace kilroy {
namespace fs=std::filesystem;
enum class Level {Trace,Debug,Info,Warning,Error,Critical};
inline constexpr const char* levels[]={"TRACE","DEBUG","INFO","WARNING","ERROR","CRITICAL"};
struct Settings {
    WindSettings wind;
    Bindings keys=default_bindings();
    PadBindings pads{};
    bool automatic=true, hud=true, welcome=true, keysOn=true, legacy=false;
    bool valid=true, bindingsOK=true;
    Level level=Level::Info;
};
inline Settings recommended(){Settings c;c.wind.mode=Mode::Manual;c.wind.manual=.15f;return c;}
// An explicit selection leaves Auto. Comparing against Vanilla must be reversible.
inline void select_mode(Settings& c,Mode next){
    if(next==Mode::Vanilla && c.wind.mode!=Mode::Vanilla)c.wind.resumeAuto=c.automatic;
    switch_mode(c.wind,next);
    c.automatic=false;
}
inline void compare_native(Settings& c,bool& providerSeen){
    if(c.wind.mode!=Mode::Vanilla){select_mode(c,Mode::Vanilla);return;}
    const bool restoreAuto=c.wind.resumeAuto;
    toggle_native(c.wind);
    c.automatic=restoreAuto;
    providerSeen=restoreAuto && c.wind.mode==Mode::Adaptive;
}
inline bool observe_weather(Settings& c,bool& providerSeen,Weather kind){
    if(!c.automatic || providerSeen || kind==Weather::Unknown)return false;
    providerSeen=true;c.wind.mode=Mode::Adaptive;return true;
}
inline std::wstring field(const fs::path& file,const wchar_t* section,const wchar_t* key,const wchar_t* fallback){
    wchar_t value[256]{};
    auto n=GetPrivateProfileStringW(section,key,fallback,value,256,file.c_str());
    return n>=255?L"<invalid>":value;
}
inline const wchar_t* binding_key(size_t i){
    static constexpr const wchar_t* names[]={L"Decrease",L"Increase",L"Reload",L"Toggle",L"Panel",L"Cycle",L"Defaults"};
    return names[i];
}
inline bool chord_equal(const Hotkey& a,const Hotkey& b){return a.key && a.key==b.key && a.modifiers==b.modifiers;}
inline Settings read_settings(const fs::path& file){
    auto c=recommended();
    if(GetFileAttributesW(file.c_str())==INVALID_FILE_ATTRIBUTES){
        if(GetLastError()!=ERROR_FILE_NOT_FOUND && GetLastError()!=ERROR_PATH_NOT_FOUND)c.valid=false;
        return c;
    }
    auto version=field(file,L"Atmosphere",L"Schema",L"");
    c.legacy=version.empty();
    if((!c.legacy && version!=L"2") || (c.legacy && field(file,L"Wind",L"Multiplier",L"").empty()))c.valid=false;
    const auto boolean=[&](const wchar_t* group,const wchar_t* key,bool fallback){
        auto s=field(file,group,key,fallback?L"1":L"0");
        if(s!=L"0" && s!=L"1")c.valid=false;
        return s==L"1";
    };
    const auto factor=[&](const wchar_t* group,const wchar_t* key,const wchar_t* fallback,float& dest){
        const auto v=field(file,group,key,fallback);
        std::string ascii;
        for(auto ch:v){if(ch>127){c.valid=false;return;}ascii+=static_cast<char>(ch);}
        if(!parse_factor(ascii.c_str(),dest))c.valid=false;
    };
    factor(L"Wind",L"Multiplier",c.legacy?L"0.10":L"0.15",c.wind.manual);
    factor(L"Atmosphere",L"Calm",L"0.15",c.wind.calm);
    auto percent=[&](const wchar_t* key,int& target,int maximum=100){
        auto v=field(file,L"Response",key,std::to_wstring(target).c_str());
        if(v.empty()||v.size()>3||v.find_first_not_of(L"0123456789")!=std::wstring::npos){c.valid=false;return;}
        const auto value=std::stoi(v);
        if(value>maximum)c.valid=false;else target=value;
    };
    auto& curve=c.wind.curve;
    percent(L"Cloud",curve.cloud);percent(L"Fog",curve.fog);percent(L"Rain",curve.rain);percent(L"Snow",curve.snow);
    percent(L"Pace",curve.pace,2);percent(L"Yield",curve.cooperate,1);
    const auto mode=field(file,L"Atmosphere",L"Mode",c.legacy?L"Manual":L"Auto");
    c.automatic=_wcsicmp(mode.c_str(),L"Auto")==0;
    if(!c.automatic && !parse_mode(mode,c.wind.mode))c.valid=false;
    if(!parse_mode(field(file,L"Atmosphere",L"Resume",L"Manual"),c.wind.resume)||c.wind.resume==Mode::Vanilla)c.valid=false;
    if(c.wind.mode==Mode::Vanilla && !c.legacy){
        c.wind.resumeAuto=boolean(L"Atmosphere",L"ResumeAuto",false);
        if(c.wind.resumeAuto && c.wind.resume==Mode::Serenity)c.valid=false;
    }
    if(!boolean(L"Wind",L"Enabled",true))select_mode(c,Mode::Vanilla);
    c.hud=boolean(L"HUD",L"Enabled",true);c.welcome=boolean(L"HUD",L"StartupBanner",true);
    c.keysOn=boolean(L"Hotkeys",L"Enabled",true);
    auto level=field(file,L"Diagnostics",L"Level",L"INFO");bool found=false;
    for(int i=0;i<6;++i){std::string n=levels[i];if(!_wcsicmp(level.c_str(),std::wstring(n.begin(),n.end()).c_str())){c.level=static_cast<Level>(i);found=true;}}
    if(!found)c.valid=false;
    for(size_t i=0;i<c.keys.size();++i){
        auto v=field(file,L"Hotkeys",binding_key(i),c.keys[i].label.c_str());
        if(c.legacy && i==Toggle && !_wcsicmp(v.c_str(),L"F10"))v=L"Ctrl+F10";
        if(!parse_hotkey(v,c.keys[i]))c.bindingsOK=false;
        const auto pad=field(file,L"Gamepad",binding_key(i),L"");
        if(!normalize_pad(binding_text(pad),c.pads[i]))c.bindingsOK=false;
        for(size_t j=0;j<i;++j)
            if(!c.pads[i].empty() && c.pads[i]==c.pads[j])c.bindingsOK=false;
    }
    // A legacy custom key wins over a newly introduced default.
    if(c.legacy)for(size_t i=Panel;i<c.keys.size();++i)for(size_t j=0;j<i;++j)
        if(chord_equal(c.keys[i],c.keys[j]))c.keys[i]={};
    c.bindingsOK=c.bindingsOK&&unique_bindings(c.keys);
    return c;
}
inline bool persist_settings(const fs::path& path,const Settings& c){
    if(!c.valid || !c.bindingsOK)return false;
    const fs::path tmp=path.wstring()+L"."+std::to_wstring(GetCurrentProcessId())+L".tmp";
    std::error_code ec;
    if(fs::exists(path,ec)){if(!CopyFileW(path.c_str(),tmp.c_str(),FALSE))return false;}
    else {if(ec)return false;std::ofstream out(tmp,std::ios::binary|std::ios::trunc);if(!out)return false;}
    const auto put=[&](const wchar_t* group,const wchar_t* key,std::wstring value){
        return WritePrivateProfileStringW(group,key,value.c_str(),tmp.c_str())!=FALSE;};
    const auto number=[](float f){wchar_t buf[12];int n=static_cast<int>(std::lround(f*100));swprintf_s(buf,L"%d.%02d",n/100,n%100);return std::wstring(buf);};
    const auto wide=[](const char* s){return std::wstring(s,s+strlen(s));};
    bool ok=put(L"Wind",L"Multiplier",number(c.wind.manual)) && put(L"Wind",L"Enabled",c.wind.mode==Mode::Vanilla?L"0":L"1") &&
        put(L"Atmosphere",L"Schema",L"2") && put(L"Atmosphere",L"Mode",c.automatic?L"Auto":wide(mode_name(c.wind.mode))) &&
        put(L"Atmosphere",L"Calm",number(c.wind.calm)) && put(L"Atmosphere",L"Resume",wide(mode_name(c.wind.resume))) &&
        put(L"Atmosphere",L"ResumeAuto",c.wind.mode==Mode::Vanilla && c.wind.resumeAuto?L"1":L"0");
    const auto& curve=c.wind.curve;
    auto saveResponse=[&](const wchar_t* key,int value){return put(L"Response",key,std::to_wstring(value));};
    ok=ok && saveResponse(L"Cloud",curve.cloud) && saveResponse(L"Fog",curve.fog) && saveResponse(L"Rain",curve.rain)
        && saveResponse(L"Snow",curve.snow) && saveResponse(L"Pace",curve.pace) && saveResponse(L"Yield",curve.cooperate);
    for(size_t i=0;ok&&i<c.keys.size();++i)ok=put(L"Hotkeys",binding_key(i),c.keys[i].label);
    for(size_t i=0;ok&&i<c.pads.size();++i){
        const auto value=wide(c.pads[i].c_str());
        if(field(tmp,L"Gamepad",binding_key(i),L"")!=value)
            ok=put(L"Gamepad",binding_key(i),value);
    }
    WritePrivateProfileStringW(nullptr,nullptr,nullptr,tmp.c_str());
    if(ok)ok=MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
    if(!ok)DeleteFileW(tmp.c_str());
    return ok;
}
}
