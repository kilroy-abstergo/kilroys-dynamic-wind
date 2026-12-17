#include "diagnostics.hpp"
#include "weather_diagnostics.hpp"
#include "hud.hpp"
#include "runtime_check.hpp"
#include "weather_snapshot.hpp"
#include <thread>
#include <chrono>
#include <iostream>
#include <stdexcept>
using namespace kilroy;
static unsigned checks=0;
static void expect(bool pass,const char* name){++checks;if(!pass)throw std::runtime_error(name);}
static std::string contents(const fs::path& p){std::ifstream in(p,std::ios::binary);return {std::istreambuf_iterator<char>(in),{}};}
namespace log_tests {
// Reject once, then hold one callback until the producer has gone away.
static PTP_SIMPLE_CALLBACK callback=nullptr;
static void* context=nullptr;
static int attempts=0;
static BOOL WINAPI hold(PTP_SIMPLE_CALLBACK fn,void* data,PTP_CALLBACK_ENVIRON){
    if(++attempts!=2)return FALSE;
    callback=fn;context=data;return TRUE;
}
static void wait(const Diagnostics& d){
    const auto until=GetTickCount64()+5000;
    while(!d.idle()&&GetTickCount64()<until)Sleep(1);
    expect(d.idle(),"background log writer finished");
}
static void run(const fs::path& dir){
    const auto held=dir/L"held.log";
    {
        Diagnostics d(held);d.enable_async(hold);
        for(int i=0;i<1024;++i)d.write(Level::Warning,"TEST","W",std::to_string(i));
        expect(attempts==2&&callback&&!d.idle()&&!fs::exists(held),"blocked log uses one writer after rejection");
        expect(d.issues().size()==16,"recent issues available during blocked log");
    }
    callback(nullptr,context);
    const auto backlog=contents(held);
    expect(backlog.find("KDW-W003 dropped=896\n")!=std::string::npos &&
           std::count(backlog.begin(),backlog.end(),'\n')==129,"bounded backlog counts skipped lines");
    auto pos=backlog.find('\n')+1;
    bool ordered=true;
    for(int i=896;i<1024;++i){
        const auto eol=backlog.find('\n',pos);
        const auto message=" W "+std::to_string(i);
        if(eol==std::string::npos||backlog.find(message,pos)+message.size()!=eol){ordered=false;break;}
        pos=eol+1;
    }
    expect(ordered&&pos==backlog.size(),"callback retains newest lines in order after destruction");

    const auto live=dir/L"async.log";
    Diagnostics d(live,1024);d.enable_async();
    auto handle=CreateFileW(live.c_str(),GENERIC_READ,0,nullptr,CREATE_NEW,0,nullptr);
    expect(handle!=INVALID_HANDLE_VALUE,"exclusive log fixture");
    d.write(Level::Warning,"TEST","W1","blocked");
    wait(d);CloseHandle(handle);
    expect(contents(live).empty()&&d.issues().size()==1,"locked log keeps warning history");
    for(int i=0;i<16;++i)d.write(Level::Info,"TEST","I","same",i);
    d.write(Level::Info,"TEST","I","after",20);wait(d);
    const auto text=contents(live);
    expect(text.find(" I same\n")<text.find("suppressed=15\n")&&
           text.find("suppressed=15\n")<text.find(" I after\n")&&text.find(" I after\n")!=std::string::npos,
           "async duplicate summary and recovery after unlock");
    std::thread a([&]{for(int i=0;i<300;++i)d.write(Level::Info,"TEST","A",std::to_string(i));});
    std::thread b([&]{for(int i=0;i<300;++i)d.write(Level::Info,"TEST","B",std::to_string(i));});
    a.join();b.join();d.write(Level::Info,"TEST","I","last");wait(d);
    expect(contents(live).find(" I last\n")!=std::string::npos&&fs::file_size(live)<=1024&&
           fs::file_size(dir/L"async.log.1")<=1024&&fs::file_size(dir/L"async.log.2")<=1024&&
           !fs::exists(dir/L"async.log.3"),"bounded async rotation with concurrent events");
}
}
int wmain(int argc,wchar_t** argv){
    if(argc!=2)return 2;
    auto dir=fs::path(argv[1])/(L"test-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    fs::create_directories(dir);
    try{
        auto path=dir/L"wind.ini";
        bsx_world_service_v1 service{};service.struct_size=sizeof(service);service.api_version=1;
        expect(observe_world(nullptr).state==2 && observe_world(&service).state==2,"absent and incomplete weather service");
        bsx_world_player_state_v1 sample{};sample.struct_size=sizeof(sample);service.context=&sample;
        service.snapshot_player_state=[](void* ctx,bsx_world_player_state_v1* out,char*,size_t)->bsx_result{
            if(!ctx||out->struct_size!=sizeof(*out))return BSX_E_ARGS;
            *out=*static_cast<bsx_world_player_state_v1*>(ctx);return BSX_OK;};
        expect(observe_world(&service).state==0,"loading");
        sample.world_ready=sample.has_weather_mask=1;sample.weather_mask=32|4;
        expect(classify(observe_world(&service).mask)==Weather::Sunny,"dry sunny and windy is still calm");
        sample.weather_mask=64|1;expect(classify(observe_world(&service).mask)==Weather::Storm,"real storm beats rain");
        sample.has_cutscene=sample.in_cutscene=1;expect(observe_world(&service).state==0,"cutscene guard");
        sample.in_cutscene=0;sample.has_weather_mask=0;expect(observe_world(&service).mask==0,"missing field stays unknown");
        // An explicit byte boundary is authoritative even if the fixture
        // wrote nonzero status flags in the part beyond that boundary.
        const auto checkBoundary=[&](size_t offset){
            sample.struct_size=static_cast<uint32_t>(offset);
            expect(observe_world(&service).state==2,"ignore lifecycle flag outside shorter snapshot");
            ++sample.struct_size;
            expect(observe_world(&service).state==0,"retain verified lifecycle flag in shorter snapshot");
        };
        using Player=bsx_world_player_state_v1;
        sample.world_ready=0;checkBoundary(offsetof(Player,world_ready));
        sample.world_ready=1;sample.in_movie=1;checkBoundary(offsetof(Player,in_movie));
        sample.in_movie=0;sample.has_controlled_dead=sample.controlled_dead=1;checkBoundary(offsetof(Player,controlled_dead));
        sample.controlled_dead=0;sample.in_cutscene=1;checkBoundary(offsetof(Player,in_cutscene));
        sample.in_cutscene=0;sample.has_weather_mask=1;sample.struct_size=0;
        expect(observe_world(&service).mask==65,"provider clearing caller size remains compatible");
        service.context=nullptr;expect(observe_world(&service).state==2,"provider failure");
        auto c=read_settings(path);expect(c.automatic && c.wind.mode==Mode::Manual && c.wind.manual==0.15f,"fresh default soft wind");
        std::ofstream(path)<<"[Wind]\nMultiplier=0.35\nEnabled=1\n[Hotkeys]\nToggle=F10\nIncrease=Alt+F8\n[Custom]\nKeep=hello\n";
        c=read_settings(path);
        expect(c.valid&&c.legacy&&!c.automatic&&c.wind.manual==0.35f,"legacy migration");
        expect(c.keys[Toggle].modifiers==Control&&c.keys[Panel].key==VK_F10&&c.keys[More].modifiers==Alt,"legacy key migration");
        expect(persist_settings(path,c),"atomic write");
        expect(!read_settings(path).legacy && read_settings(path).keys[More].modifiers==Alt && field(path,L"Custom",L"Keep",L"")==L"hello","round trip plus unknown settings");
        const auto before=contents(path);HANDLE lock=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        expect(lock!=INVALID_HANDLE_VALUE,"lock test file");
        c.wind.manual=.40f;
        expect(!persist_settings(path,c),"occupied target");
        CloseHandle(lock);
        expect(contents(path)==before,"failed save preserves bytes");
        {std::ofstream(path,std::ios::trunc)<<"[Wind]\nMultiplier=NaN\n";}expect(!read_settings(path).valid,"corruption");
        {std::ofstream(path,std::ios::trunc)<<"[Atmosphere]\nSchema=44\n";}expect(!read_settings(path).valid,"future schema");
        {std::ofstream(path,std::ios::trunc)<<"[Wind]\nMultiplier=.20\n[Hotkeys]\nIncrease=F10\nToggle=HOME\n";}auto custom=read_settings(path);expect(custom.bindingsOK&&custom.keys[Panel].key==0&&custom.keys[Toggle].key==VK_HOME,"custom legacy bindings win");
        WindSettings s;auto target=[&](unsigned m){return response(s,true,{100,m,true},110);};
        expect(target(32).target==s.calm,"sunny preference");
        expect(target(16).target>s.calm&&target(1).target>target(16).target,"cloud->rain");
        for(unsigned m:{64u,65u,2u,4u,3u})expect(target(m).target==1,"storm/snow/wind protected");
        for(unsigned m:{0u,128u,129u})expect(target(m).bypass,"unknown mask fail closed");
        expect(response(s,true,{1,32,true},1600).bypass && response(s,true,{600,32,true},599).bypass,"stale and future clock");
        expect(response(s,false,{100,32,true},120).bypass,"hook unavailable");
        for(auto m:{Mode::Manual,Mode::Serenity,Mode::Vanilla,Mode::Adaptive}){
            s.mode=m;expect(response(s,true,{100,32,false},110).bypass,"verified lifecycle gate");
        }
        s.mode=Mode::Serenity;expect(response(s,true,{},0).target==.08f,"serenity");toggle_native(s);expect(s.mode==Mode::Vanilla,"instant native");toggle_native(s);expect(s.mode==Mode::Serenity,"resume previous");
        s.mode=Mode::Adaptive;float old=s.manual;adjust(s,1);expect(s.manual==old&&s.calm==.20f&&target(64).target==1,"calm preference independent of storm");
        float a=1,b=1;for(int i=0;i<30;++i)a=advance(a,{.15f,false},1./30);for(int i=0;i<144;++i)b=advance(b,{.15f,false},1./144);
        expect(std::abs(a-b)<.00001f&&a>0.15f&&a<1,"FPS independence");
        expect(advance(.1f,{1,true},.001)==1 && advance(.10f,{.2f,false},4)==1,"instant bypass and loading gap");
        log_tests::run(dir);
        Diagnostics d(dir/L"test.log",1024);d.minimum=Level::Trace;
        for(unsigned i=0;i<16;++i)d.write(Level::Warning,"TEST","W1","same",i);
        d.write(Level::Info,"TEST","I1","different",100);expect(contents(dir/L"test.log").find("suppressed=15")!=std::string::npos,"duplicate aggregation");
        std::thread one([&]{for(int i=0;i<110;++i)d.write(Level::Debug,"TEST","D",std::to_string(i));});
        std::thread two([&]{for(int i=0;i<110;++i)d.write(Level::Debug,"TEST","E",std::to_string(i));});one.join();two.join();
        expect(fs::exists(dir/L"test.log.2")&&!fs::exists(dir/L"test.log.3")&&fs::file_size(dir/L"test.log")<=1024,"bounded concurrent rotation");
        for(int i=0;i<25;++i)d.write(Level::Warning,"TEST","W",std::to_string(i));expect(d.issues().size()==16,"bounded error history");
        expect(json_string("a\"\nb")=="\"a\\\"\\nb\"","JSON quoting");
        expect(!atomic_report(dir/L"missing"/L"report","test"),"unwritable report path");
        std::ofstream(dir/L"report.tmp")<<"unrelated";
        expect(atomic_report(dir/L"report","ok") && contents(dir/L"report.tmp")=="unrelated","leave other temporary files alone");
        WeatherMailbox box;std::thread send([&]{for(unsigned i=1;i<5000;++i)box.put({i,i,true});});
        bool consistent=true;for(int i=0;i<5000;++i){auto w=box.get();if(w.at!=w.mask)consistent=false;}send.join();expect(consistent,"coherent weather snapshots");
        const auto sun=field_state({50,32,true},100), mixed=field_state({80,36,true},100);
        expect(sun.kind==mixed.kind && !(sun==mixed),"mixed mask retained at same classification");
        expect(sun==field_state({99,32,true},100),"timestamp-only refresh deduplicates");
        expect(field_state({80,32,true},2000).status==FieldStatus::Stale,"stale reading identified");
        expect(field_state({},0).status==FieldStatus::Waiting,"waiting for first sample");
        expect(field_state({90,0,false},100).status==FieldStatus::Paused,"unsafe world identified");
        const auto storm=field_state({80,65,true},100);
        WindSettings hudWind;hudWind.mode=Mode::Adaptive;
        HudState panel;panel.panel=true;panel.wind=wind_display(hudWind,storm,{1,false},.72f,true,false);
        expect(panel.wind.actual==72 && panel.wind.target==100 && panel.wind.preference==15,"storm output separate from preference");
        const auto line=weather_event(panel.wind);
        expect(line=="field=fresh mask=0x41 weather=storm mode=Adaptive target=100% applied=72%","raw weather event with response");
        expect(mask_text(field_state({99,256,true},100))=="0x100","unsupported flags retained");
        for(auto mode:{Mode::Manual,Mode::Serenity,Mode::Vanilla}){
            auto samplePanel=panel;hudWind.mode=mode;
            const auto cmd=response(hudWind,true,{80,32,true},100);
            samplePanel.wind=wind_display(hudWind,sun,cmd,cmd.target,true,false);
            auto name=std::string("panel-")+mode_name(mode)+".png";
            expect(save_hud_preview((fs::path(argv[1])/name).c_str(),samplePanel),"mode panel render");
        }
        expect(save_hud_preview((fs::path(argv[1])/L"atmosphere-panel.png").c_str(),panel),"F10 panel rendering");
        hudWind.mode=Mode::Adaptive;
        // The same "waiting" headline may have very different remedies.
        const auto bin=dir/L"bin64",plugins=bin/L"BSX"/L"plugins";
        fs::create_directories(plugins);
        const auto waiting=[&]{return reader_state({},false,reader_files(bin));};
        expect(waiting()==ReaderState::Missing,"no reader on disk");
        std::ofstream(bin/L"KilroyWindWeather.dll")<<"fixture";
        expect(waiting()==ReaderState::Misplaced,"reader in bin64");
        fs::rename(bin/L"KilroyWindWeather.dll",plugins/L"KilroyWindWeather.dll");
        expect(waiting()==ReaderState::HostMissing,"missing BSX");
        std::ofstream(bin/L"BSX.asi")<<"fixture";
        expect(waiting()==ReaderState::HostInactive,"BSX present but inactive");
        auto installed=reader_files(bin);installed.hostLoaded=true;
        expect(reader_state({},false,installed)==ReaderState::NotLoaded,"host active but reader not loaded");
        installed.readerLoaded=true;
        expect(reader_state({},false,installed)==ReaderState::LuaMissing,"missing BSX.Lua");
        installed.luaLoaded=true;
        expect(reader_state({},false,installed)==ReaderState::NoFrames,"awaiting frame");
        expect(reader_state({},false,{})==ReaderState::Unverified,"inaccessible is not missing");
        box.put(weather_message(5100,0,0));
        box.put(weather_message(5099,32,1));
        expect(box.get().at==5100 && !box.get().safe,"late weather cannot undo the pause");
        box.put(weather_message(5101,32,1));
        expect(box.get().safe && box.get().mask==32,"fresh weather resumes after pause");
        for(unsigned first:{0u,1u,2u})for(unsigned second:{0u,1u,2u}){
            WeatherMailbox tie;
            tie.put(weather_message(100,32,first,1,5));
            tie.put(weather_message(100,32,second,1,5));
            const auto w=tie.get();
            const bool paused=first==0 || second==0;
            const bool absent=!paused && (first==2 || second==2);
            const bool live=!paused && !absent;
            expect(w.safe==!paused && w.unavailable==absent && w.mask==(live?32u:0u) &&
                   w.hasController==live && w.overrides==(live?5u:0u),"same tick respects pause and unload");
            auto manual=recommended().wind;
            expect(response(manual,true,w,100).bypass==paused,"only confirmed pause stops Manual");
            tie.put(weather_message(101,1,1));
            expect(tie.get().safe && !tie.get().unavailable && tie.get().mask==1,"newer frame recovers after tied events");
        }
        WeatherMailbox serviceBox;
        serviceBox.put(weather_message(99,32,2,1,3));
        auto noService=serviceBox.get();
        const auto noField=observed_field(noService,100);
        expect(noService.unavailable && !noService.mask && !noService.hasController && !noService.overrides &&
               noField.status==FieldStatus::Waiting && reader_state(noField,noService.unavailable,installed)==ReaderState::NoSnapshot,
               "unavailable service is never a fresh zero mask");
        expect(reader_state(observed_field(noService,1600),true,installed)==ReaderState::Stale,"unavailable ages out");
        serviceBox.put(weather_message(100,0,1,1,3));
        auto empty=serviceBox.get();
        const auto zero=observed_field(empty,100);
        expect(!empty.unavailable && empty.hasController && empty.overrides==3 &&
               zero.status==FieldStatus::Live && reader_state(zero,false,{})==ReaderState::Empty,"valid zero mask");
        expect(reader_state(sun,false,{})==ReaderState::Live,"verified sample outranks paths");
        expect(reader_state(observed_field(weather_message(98,1,0),100),false,{})==ReaderState::Paused,"unsafe world");
        expect(reader_state(field_state({98,128,true},100),false,{})==ReaderState::UnknownFlags,"future bits");
        expect(response(hudWind,true,noService,100).bypass && response(hudWind,true,empty,100).bypass,"adaptive bypass");
        auto hintPanel=panel;
        hintPanel.wind=wind_display(hudWind,{},response(hudWind,true,{},100),1,true,false);
        hintPanel.wind.weather_hint=reader_advice(ReaderState::Missing).brief;
        expect(menu_status(hintPanel.wind,ReaderState::Missing).find("bin64/BSX/plugins")!=std::string::npos,"menu repair hint");
        expect(save_hud_preview((fs::path(argv[1])/L"panel-reader.png").c_str(),hintPanel),"reader guidance");
        auto beforeHint=hintPanel.wind;
        hintPanel.wind.weather_hint=reader_advice(ReaderState::NotLoaded).brief;
        expect(!(hintPanel.wind==beforeHint),"different reason must refresh HUD");
        hintPanel.wind.field=zero;hintPanel.wind.weather_hint=reader_advice(ReaderState::Empty).brief;
        expect(save_hud_preview((fs::path(argv[1])/L"panel-zero.png").c_str(),hintPanel),"zero guidance");
        hintPanel.wind.issue=WindIssue::Database;
        expect(menu_status(hintPanel.wind,ReaderState::Empty).find("CDAL")!=std::string::npos,"core issue wins");
        hintPanel.wind.issue=WindIssue::None;hintPanel.wind.mode=Mode::Manual;
        expect(menu_status(hintPanel.wind,ReaderState::Missing).find("optional")!=std::string::npos,"core only");
        hintPanel.wind.automatic=true;
        expect(menu_status(hintPanel.wind,ReaderState::Empty).find("Auto using Manual")!=std::string::npos,"auto does not imply bypass");
        hintPanel.wind=wind_display(recommended().wind,zero,{.15f,false},.15f,true,false);
        hintPanel.wind.notice=ProfileNotice::Conflict;
        expect(menu_status(hintPanel.wind,ReaderState::Empty).find("discard")!=std::string::npos,"conflict advice");
        expect(save_hud_preview((fs::path(argv[1])/L"panel-conflict.png").c_str(),hintPanel),"external change preview");
        auto recovery=hintPanel;
        recovery.panel=false;recovery.startup=true;
        recovery.wind=wind_display(recommended().wind,{}, {1,true},1,false,false);
        recovery.wind.issue=WindIssue::Settings;
        recovery.wind.notice=ProfileNotice::BackupAvailable;
        recovery.keys=default_bindings();recovery.keys_enabled=true;
        expect(backup_action(recovery)==L"F10   View backup" &&
            menu_status(recovery.wind,ReaderState::Missing).find("verified backup")!=std::string::npos,
            "verified backup advice wins over generic settings and reader issues");
        expect(save_hud_preview((fs::path(argv[1])/L"notice-backup.png").c_str(),recovery),"startup backup prompt");
        recovery.panel=true;recovery.startup=false;
        expect(backup_action(recovery)==L"Ctrl+F10   Use backup","compare only inside recovery panel");
        expect(save_hud_preview((fs::path(argv[1])/L"panel-default-backup.png").c_str(),recovery),"default recovery panel");
        expect(parse_hotkey(L"Ctrl+F11",recovery.keys[Reload]) &&
            backup_action(recovery)==L"Ctrl+F11   Use backup","remapped reload prompt");
        recovery.panel=true;recovery.startup=false;
        expect(save_hud_preview((fs::path(argv[1])/L"panel-backup.png").c_str(),recovery),"remapped backup panel");
        recovery.keys_enabled=false;
        expect(backup_action(recovery)==L"Repair INI. Auto retry.","disabled hotkeys offer repair");
        recovery.panel=false;
        expect(save_hud_preview((fs::path(argv[1])/L"notice-backup-off.png").c_str(),recovery),"disabled backup hint");
        recovery.keys_enabled=true;
        recovery.keys[Reload].label=L"RB+Y";
        expect(backup_action(recovery)==L"Repair INI. Auto retry.","stale pad hint suppressed");
        recovery.keys[Reload]={};
        expect(backup_action(recovery)==L"F10   View backup","unbound reload still has recovery path");
        expect(parse_hotkey(L"Ctrl+F12",recovery.keys[Panel]) &&
               parse_hotkey(L"Alt+F2",recovery.keys[Toggle]) &&
               backup_action(recovery)==L"Ctrl+F12   View backup","custom panel hint");
        recovery.panel=true;
        expect(backup_action(recovery)==L"Alt+F2   Use backup","custom compare confirmation");
        recovery.keys[Toggle]={};
        expect(backup_action(recovery)==L"Repair INI. Auto retry.","no false fallback when compare disabled");
        recovery.panel=false;recovery.keys=default_bindings();
        recovery.wind.issue=WindIssue::Database;
        expect(backup_action(recovery).empty() &&
            menu_status(recovery.wind,ReaderState::Empty).find("CDAL")!=std::string::npos,"database issue wins");
        recovery.wind.issue=WindIssue::Settings;recovery.wind.notice=ProfileNotice::StartupInvalid;
        expect(backup_action(recovery).empty() &&
            menu_status(recovery.wind,ReaderState::Empty).find("backup")==std::string::npos,"never invent a backup");
        recovery=hintPanel;recovery.wind.notice=ProfileNotice::Recovered;
        expect(backup_action(recovery).empty() &&
            menu_status(recovery.wind,ReaderState::Missing).find("session")!=std::string::npos,"session only");
        expect(save_hud_preview((fs::path(argv[1])/L"panel-recovered.png").c_str(),recovery),"session-only panel");
        hintPanel.panel=false;hintPanel.wind.notice=ProfileNotice::Retry;
        expect(save_hud_preview((fs::path(argv[1])/L"notice-retry.png").c_str(),hintPanel),"save retry preview");
        WeatherLogGate gate;unsigned lines=0;
        for(unsigned i=1;i<=10000;i+=250)lines+=gate.due(i,true,false);
        expect(lines==10 && gate.due(10001,false,false) && !gate.due(11001,false,false),"coalesce and flush last reading");
        expect(gate.due(11003,true,true) && gate.due(11004,true,true),"core blockers immediate");
        auto policy=recommended();
        bool seenAuto=false;
        observe_weather(policy,seenAuto,Weather::Sunny);
        compare_native(policy,seenAuto);
        const auto vanillaCmd=response(policy.wind,true,{80,32,true},100);
        panel.wind=wind_display(policy.wind,sun,vanillaCmd,1,true,policy.automatic);
        expect(vanillaCmd.bypass && panel.wind.resumeAuto && panel.wind.resume==Mode::Adaptive,"Vanilla remembers Auto");
        expect(save_hud_preview((fs::path(argv[1])/L"panel-resume-auto.png").c_str(),panel),"Auto resume panel");
        auto manual=recommended().wind;
        manual.mode=Mode::Manual;manual.manual=0.05f;
        for(auto api:{0u,9u,10u,11u,12u})for(bool complete:{false,true}){
            const auto issue=runtime_check(api,complete);
            const bool allowed=api>=10 && complete;
            expect((issue==WindIssue::None)==allowed,"API and export matrix");
            for(bool matched:{false,true}){
                auto simulated=response(manual,allowed && matched,{100,0,true},100);
                expect(simulated.bypass==!(allowed && matched) && whole_percent(simulated.target)==(allowed && matched?5:100),"manual 5 / fresh empty mask");
            }
        }
        expect(inspect_runtime(nullptr).issue==WindIssue::Missing,"no CDAL");
        expect(inspect_runtime(GetModuleHandleW(nullptr)).issue==WindIssue::Interface,"not a CDAL module");
        auto native=response(manual,false,{100,0,true},100);
        panel.wind=wind_display(manual,field_state({100,0,true},100),native,1,false,false);
        auto oldView=panel.wind;
        panel.wind.issue=WindIssue::Interface;
        expect(!(oldView==panel.wind) && panel.wind.preference==5 && panel.wind.actual==100,"fallback redraw");
        expect(save_hud_preview((fs::path(argv[1])/L"panel-inactive.png").c_str(),panel),"inactive panel");
        panel.panel=false;panel.startup=true;
        expect(save_hud_preview((fs::path(argv[1])/L"notice-inactive.png").c_str(),panel),"inactive notification");
        panel.startup=false;panel.panel=true;
        panel.wind=wind_display(manual,field_state({100,0,true},100),response(manual,true,{100,0,true},100),.05f,true,false);
        expect(save_hud_preview((fs::path(argv[1])/L"panel-manual-five.png").c_str(),panel),"manual target panel");
        volatile float output=0.8f;auto t=std::chrono::steady_clock::now();
        for(unsigned i=0;i<1000000;++i)output=advance(output,{(i&1)?.25f:.65f,false},.016);
        std::cout<<"Synthetic transition ns/update: "<<std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-t).count()/1000000.0<<"\n";
        std::cout<<"PASS "<<checks<<" atmosphere checks\n";fs::remove_all(dir);return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
