// Run from a disposable empty directory. On Windows use only /I src and the real SDK.
#include "settings.hpp"
#include "wind_api.hpp"
#include <iostream>
#include <stdexcept>
using namespace kilroy;
static int checks;
static void check(bool ok,const char* what){
    if(!ok)throw std::runtime_error(what);
    ++checks;
}
int main() try {
#ifdef _WIN32
    const auto dir=fs::temp_directory_path()/(L"Wind-\u96ea-[r\u00e9sum\u00e9]-"+std::to_wstring(GetCurrentProcessId()));
    check(fs::create_directory(dir),"requires fresh test directory");
    const auto path=dir/L"resume-fixture.ini";
#else
    const auto path=fs::absolute("resume-fixture.ini");
#endif
    check(!fs::exists(path),"requires clean directory");
    auto load=[&](const char* ini){
        std::ofstream(path)<<ini;
        return read_settings(path);
    };
    auto roundtrip=[&](Settings& c){
        if(!persist_settings(path,c)){
#ifdef _WIN32
            std::cerr<<"Profile save failed, Windows code "<<GetLastError()<<" at check "<<checks<<"\\n";
#endif
            check(false,"save");
        }
        ++checks;
        c=read_settings(path);
        check(c.valid && c.bindingsOK,"reload");
    };
    for(bool live:{false,true})for(bool restart:{false,true}){
        auto c=recommended();
        bool seen=false;
        if(live)check(observe_weather(c,seen,Weather::Sunny),"first weather");
        compare_native(c,seen);
        check(!c.automatic && c.wind.mode==Mode::Vanilla && c.wind.resumeAuto,"save policy");
        auto cmd=response(c.wind,true,{},42);
        check(cmd.bypass && wind_display(c.wind,{},cmd,1,true,c.automatic).resumeAuto,"comparison HUD");
        if(restart){roundtrip(c);seen=false;}
        check(!observe_weather(c,seen,Weather::Rain),"Vanilla stays native");
        compare_native(c,seen);
        check(c.automatic && seen==live && !c.wind.resumeAuto,"restore policy");
        check(!observe_weather(c,seen,Weather::Unknown),"unknown stays unknown");
        check(response(c.wind,true,{100,32,true},1601).bypass==live,"stale on resume");
        check(observe_weather(c,seen,Weather::Rain)==!live && c.wind.mode==Mode::Adaptive,"late reader");
        roundtrip(c);
        check(c.automatic && !c.wind.resumeAuto,"persist Auto");
    }
    for(Mode m:{Mode::Manual,Mode::Adaptive,Mode::Serenity}){
        auto c=recommended();bool seen=false;
        select_mode(c,m);compare_native(c,seen);roundtrip(c);compare_native(c,seen);
        check(!c.automatic && c.wind.mode==m,"explicit comparison");
    }
    bool seen=false;
    auto c=load("[Wind]\nEnabled=0\nMultiplier=0.35\n[Hotkeys]\nIncrease=Alt+F8\nToggle=HOME\n[Extra]\nKeep=yes\n");
    check(c.valid && c.legacy && !c.automatic && c.wind.mode==Mode::Vanilla,"legacy disabled");
    roundtrip(c);roundtrip(c);compare_native(c,seen);
    check(!c.legacy && !c.automatic && c.wind.mode==Mode::Manual && c.wind.manual==.35f,"manual migration");
    check(c.keys[Toggle].key==VK_HOME && c.keys[More].modifiers==Alt && field(path,L"Extra",L"Keep",L"")==L"yes","preserve");
    c=load("[Atmosphere]\nSchema=2\nMode=Vanilla\nResume=Adaptive\n[Wind]\nEnabled=0\n");
    compare_native(c,seen);
    check(c.valid && !c.automatic && c.wind.mode==Mode::Adaptive,"older schema 2");
    c=load("[Atmosphere]\nSchema=2\nMode=Auto\n[Wind]\nEnabled=0\n");
    compare_native(c,seen);
    check(c.valid && c.automatic && c.wind.mode==Mode::Manual,"disabled Auto");
    check(!load("[Atmosphere]\nSchema=2\nMode=Vanilla\nResume=Serenity\nResumeAuto=1\n").valid,"impossible resume");
    check(!load("[Atmosphere]\nSchema=2\nMode=Vanilla\nResumeAuto=bad\n").valid,"bad flag");
    fs::remove(path);
#ifdef _WIN32
    // A UTF-16 INI carries user text the profile API must preserve exactly.
    const wchar_t initial[]=L"\ufeff[Atmosphere]\r\nSchema=2\r\nMode=Auto\r\n[Extra]\r\nKeep=\u96ea\u00e9\r\n";
    std::ofstream(path,std::ios::binary).write(reinterpret_cast<const char*>(initial),sizeof(initial)-sizeof(wchar_t));
    c=read_settings(path);
    seen=false;
    check(observe_weather(c,seen,Weather::Snow),"UTF-16 Auto selection");
    compare_native(c,seen);
    roundtrip(c);
    check(c.wind.resumeAuto && c.wind.resume==Mode::Adaptive &&
          field(path,L"Extra",L"Keep",L"")==L"\u96ea\u00e9","preserve UTF-16 and Auto");
    auto lock=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    check(lock!=INVALID_HANDLE_VALUE,"lock fixture");
    compare_native(c,seen);
    const bool written=persist_settings(path,c);
    CloseHandle(lock);
    check(!written && read_settings(path).wind.resumeAuto,"failed replacement keeps Vanilla");
    roundtrip(c);
    check(c.automatic && !c.wind.resumeAuto,"retry saves Auto");
    fs::remove(path);
    check(fs::remove(dir),"no temporary INI left");
#endif
    for(int pace:{1,2}){
        WindSettings w;w.curve.pace=pace;Front f;
        f.resolve(w,true,{100,64,true},100);
        f.resolve(w,true,{100,64,true},1599);
        check(f.resolve(w,true,{1601,32,true},1601).target==w.calm,"reader gap despite worker polling");
        check(f.resolve(w,true,{1600,1,true},1602).target==adaptive_target(Weather::Rain,w.calm),"clock regression");
        check(f.resolve(w,true,{3100,32,true},3100).target!=w.calm,"1500 inclusive");
        check(f.resolve(w,true,{3101,65,true},3101).target==1,"storm onset");
        check(f.resolve(w,true,{3102,32,true},3102).target==1,"short sun");
        check(f.resolve(w,true,{3102,32,true},4603).bypass,"stale");
        check(f.resolve(w,true,{4604,32,true},4604).target==w.calm,"fresh restart");
    }
    for(Mode m:{Mode::Adaptive,Mode::Manual,Mode::Serenity,Mode::Vanilla})
    for(int pace:{0,1,2})for(int cooperate:{0,1})for(unsigned mask=0;mask<256;++mask){
        WindSettings w;w.mode=m;w.curve.pace=pace;w.curve.cooperate=cooperate;
        Front f;
        auto a=f.resolve(w,true,{10,mask,true,true,2},10);
        bool native=m==Mode::Vanilla || (m==Mode::Adaptive && (mask==0 || mask>127));
        check(a.bypass==(native||cooperate) && valid_factor(a.target),"handoff");
        if(a.bypass)check(advance(.2f,a,.01,pace)==1,"instant native");
        check(f.resolve(w,true,{11,mask,true,true,0},11).bypass==native,"release");
        check(f.resolve(w,true,{12,mask,true,false,2},12).bypass==native,"V1 ignores count");
        check(f.resolve(w,true,{13,mask,false},13).bypass,"unavailable");
        check(f.resolve(w,false,{14,mask,true},14).bypass,"disabled");
        check(f.resolve(w,true,{15,mask,true,true,2},1516).bypass==(m==Mode::Vanilla||m==Mode::Adaptive),"stale policy");
    }
    std::cout<<"PASS "<<checks<<" resume, settings, front and controller checks\n";
} catch(const std::exception& e) {
    std::cerr<<"FAIL "<<e.what()<<"\n";
    return 1;
}
