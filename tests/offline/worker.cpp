// Offline executable. No startup routine, game, CDAL initialization, input or window.
#include "disk_fixture.hpp"
#define FlushFileBuffers disk_fixture::flush
#define TrySubmitThreadpoolCallback disk_fixture::schedule
#include "../../src/KilroyDynamicWind.cpp"
#include "../../src/wind_labels.hpp"
#undef TrySubmitThreadpoolCallback
#undef FlushFileBuffers
#include <psapi.h>
#include <iostream>
#include <stdexcept>
#include <fstream>

namespace {
void require_test(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
std::string read_report(const fs::path& file){
    std::ifstream input(file,std::ios::binary);
    return {std::istreambuf_iterator<char>(input),{}};
}
// Synchronous fixtures exercise the exact capture, promotion and completion
// routines. The mixed-session checks below also run the real async scheduler.
void support_report(uint64_t now=GetTickCount64()){
    auto& s=*g_state;
    s.reportPending=false;
    complete_report(s,capture_report().write(),now);
}
struct Metrics{uint64_t cpu;SIZE_T bytes;};
Metrics metrics(){
    FILETIME startTime,endTime,sys,user;
    PROCESS_MEMORY_COUNTERS_EX mem{};
    HANDLE process=GetCurrentProcess();
    require_test(GetProcessTimes(process,&startTime,&endTime,&sys,&user)!=0,"CPU measurement");
    require_test(GetProcessMemoryInfo(process,reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&mem),sizeof(mem))!=0,"Memory measurement");
    auto time=[](FILETIME v){return (uint64_t(v.dwHighDateTime)<<32)+v.dwLowDateTime;};
    return {time(sys)+time(user),mem.PrivateUsage};
}
}
void profile_run(State& s,WindMenu& menu){
    auto write=[&](const char* src){
        std::ofstream file(s.ini,std::ios::binary|std::ios::trunc);
        file<<src;file.close();require_test(file.good(),"write profile fixture");
    };
    auto lock=[&](DWORD share=0){
        auto h=CreateFileW(s.ini.c_str(),GENERIC_READ,share,nullptr,OPEN_EXISTING,0,nullptr);
        require_test(h!=INVALID_HANDLE_VALUE,"lock fixture");return h;
    };
    write("[Wind]\r\nMultiplier=0.35\r\n[Extra]\r\nKeep=hello\r\n");
    HANDLE h=lock();
    require_test(!load_config(100) && !s.cfg.valid && s.readAt==10100 && !s.dirty,"locked boot");
    tick_engine(100,{},menu);
    require_test(s.display.issue==WindIssue::Settings && s.notice==ProfileNotice::StartupRetry &&
                 s.display.actual==100,"locked boot native only");
    CloseHandle(h);
    require_test(load_config(10100) && !s.readAt && s.cfg.wind.manual==.35f,"boot recovery");
    s.cfg.wind.manual=.25f;queue_save(10200);
    require_test(load_config(10201,true) && !s.dirty && read_settings(s.ini).wind.manual==.25f,
                 "immediate reload preserves latest edit");
    const auto saved=read_report(s.ini);
    require_test(saved.find("Keep=hello")!=std::string::npos,"unknown data retained");
    h=lock(FILE_SHARE_READ);
    s.cfg.wind.manual=.20f;queue_save(11000);
    require_test(!service_save(11199,false) && !service_save(11200,true) && !s.saveAttempts,"debounce held slider");
    require_test(service_save(11300,false) && s.notice==ProfileNotice::Retry && s.saveAt==12300 && s.dirty,"locked save retained");
    require_test(!load_config(11301,true) && s.dirty && read_report(s.ini)==saved && s.cfg.wind.manual==.20f,
                 "failed reload keeps edit");
    s.cfg.wind.manual=.10f;queue_save(11500);
    const auto retry=s.saveAt;
    require_test(retry==14301 && !service_save(retry-1,false) && s.saveAttempts==2,"retry throttled during edits");
    tick_engine(11501,{},menu);
    support_report(11501);
    require_test(s.display.notice==ProfileNotice::Retry &&
        read_report(s.dir/L"KilroyDynamicWind-report.json").find("\"settings_status\": \"retrying\"")!=std::string::npos,
        "save retry visible in report and display");
    CloseHandle(h);
    service_save(retry,false);
    require_test(!s.dirty && !s.saveAttempts && read_settings(s.ini).wind.manual==.10f &&
        s.notice==ProfileNotice::None,"retry saved the last edit");
    s.cfg.wind.manual=.05f;queue_save(15000);
    write("[Wind]\nMultiplier=0.45\n[Extra]\nKeep=external\n");
    const auto external=read_report(s.ini);
    require_test(service_save(15200,false) && s.notice==ProfileNotice::Conflict && s.dirty,"external edit blocked");
    s.cfg.wind.manual=.0f;queue_save(16000);
    require_test(!service_save(30000,false) && s.dirty && read_report(s.ini)==external && s.cfg.wind.manual==0,
                 "more edits never clobber external INI");
    require_test(load_config(31000,true) && s.cfg.wind.manual==.45f && !s.dirty && s.notice==ProfileNotice::None,
                 "explicit reload adopts external settings");
    s.cfg.wind.manual=.15f;queue_save(32000);
    write("[Wind]\nMultiplier=0.22\n");
    require_test(!load_config(32001,true) && s.notice==ProfileNotice::Conflict && s.dirty,"edit during quick reload");
    require_test(load_config(32002,true) && !s.dirty && s.cfg.wind.manual==.22f,"confirmed external reload");
    for(const char* invalid:{"","[Wind]\nMultiplier=NaN\n","[Atmosphere]\nSchema=3\n",
                              "[Wind]\nMultiplier=0.5\n[Hotkeys]\nIncrease=F7\n"}){
        write(invalid);
        require_test(!load_config(33000,true) && s.notice==ProfileNotice::ReloadFailed && s.cfg.wind.manual==.22f &&
                     s.cfg.valid && s.cfg.bindingsOK && read_report(s.ini)==invalid,"invalid reload kept known good settings");
    }
    fs::remove(s.ini);
    require_test(!load_config(34000,true) && s.cfg.wind.manual==.22f && !fs::exists(s.ini),"deleted profile held");
    write("[Wind]\nMultiplier=0.05\n");
    require_test(load_config(35000,true) && s.cfg.wind.manual==.05f && s.notice==ProfileNotice::None,"fixed profile accepted");
    tick_engine(35000,{},menu);
    support_report(35000);
    const auto txt=s.dir/L"KilroyDynamicWind-report.txt";
    h=CreateFileW(txt.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    require_test(h!=INVALID_HANDLE_VALUE,"lock support report");
    const auto priorReport=read_report(txt);
    const auto json=s.dir/L"KilroyDynamicWind-report.json";
    support_report(36000);
    require_test(s.reportPending && s.reportRetryAt==46000,"partial report remains queued");
    require_test(read_report(txt)==priorReport &&
        read_report(json).find("\"report_sequence\": \""+std::to_string(s.reportSequence)+"\"")!=std::string::npos &&
        priorReport.find("report_sequence: "+std::to_string(s.reportSequence)+"\n")==std::string::npos,
        "locked report remains intact and partial pair is recognizable");
    CloseHandle(h);
    support_report(46000);
    require_test(!s.reportPending && !s.reportRetryAt && read_report(txt).find("settings_pending: no")!=std::string::npos,
                 "report pair recovered");
    require_test(read_report(json).find("\"report_sequence\": \""+std::to_string(s.reportSequence)+"\"")!=std::string::npos &&
        read_report(txt).find("report_sequence: "+std::to_string(s.reportSequence)+"\n")!=std::string::npos,
        "paired sequence after retry");
    std::cout<<"PASS locked startup, write retry, hot reload, conflict, invalid and absent INI, partial reports\n";
}
void recovery_run(State& s, WindMenu& menu){
    const auto write=[&](const char* text){
        std::ofstream out(s.ini,std::ios::binary|std::ios::trunc);
        out<<text;out.close();require_test(out.good(),"create recovery profile");
    };
    for(const char* chord:{"F9","f9"," F09 ","NONE","OFF"}){
        const auto old=std::string("[Atmosphere]\nSchema=2\nMode=Manual\n[Wind]\nMultiplier=.3\n[Hotkeys]\nReload=")+
            chord+"\nPanel=Alt+F11\n[Gamepad]\nReload=Back,X\n[Extra]\nKeep=original\n";
        write(old.c_str());
        SettingsRevision rev;
        auto parsed=read_settings(s.ini,&rev);
        require_test(parsed.valid && parsed.bindingsOK && !parsed.keys[Reload].key && parsed.keys[Panel].key==VK_F11 &&
                     parsed.pads[Reload]=="Back,X" && read_report(s.ini)==old,"retire factory key in memory only");
        parsed.wind.manual=.35f;
        require_test(persist_settings(s.ini,parsed,&rev),"ordinary save of retired key");
        const auto actual=read_report(s.ini);
        settings_io::Profile check(actual);
        require_test(check.get(L"Hotkeys",L"Reload",L"")==L"NONE" && actual==rev.bytes &&
                     actual.find("Keep=original")!=std::string::npos && read_settings(s.ini).pads[Reload]=="Back,X",
                     "ordinary save migrates old shortcut without data loss");
        if(chord[0]==' ')require_test(actual.find("Reload= NONE ")!=std::string::npos,
                                      "whitespace outside the original chord is retained");
    }
    write("[Wind]\nMultiplier=.30\n[Hotkeys]\nReload=F9\n");
    require_test(!read_settings(s.ini).keys[Reload].key,"retire legacy F9");
    write("[Atmosphere]\nSchema=9\n[Hotkeys]\nEnabled=0\n");
    require_test(!load_config(100) && s.readAt==10100 && !s.cfg.keysOn &&
        s.notice==ProfileNotice::StartupInvalid,"damaged boot schedules recovery without keys");
    tick_engine(500,weather_message(500,32,1),menu);
    require_test(!s.providerSeen && s.display.actual==100 && s.display.issue==WindIssue::Settings &&
        menu_status(s.display,s.reader).find("Invalid INI")!=std::string::npos,"damaged profile stays native");
    const auto priorIssues=s.diag.issues().size();
    require_test(!load_config(10100) && s.readAt==20100 && priorIssues==s.diag.issues().size(),
        "avoid repeated startup warnings");
    fs::remove(s.ini);
    require_test(!load_config(20100) && s.readAt==30100 && !fs::exists(s.ini) && !s.cfg.valid,
        "temporary absence cannot silently restore defaults");
    write("[Atmosphere]\nSchema=2\nMode=Auto\nCalm=.12\n[Wind]\nMultiplier=.3\n");
    require_test(load_config(30100) && s.readAt==0 && s.cfg.keysOn && s.cfg.valid &&
        s.notice==ProfileNotice::None,"valid repair restores profile without F9");
    tick_engine(30101,{},menu);
    require_test(!s.providerSeen && s.display.mode==Mode::Manual && s.display.target==30,
        "not-yet-promoted Auto starts in Manual");
    require_test(load_config(30105,true) && !s.providerSeen && s.cfg.wind.mode==Mode::Manual,"waiting Auto reload");
    auto live=weather_message(30200,32,1);
    tick_engine(30200,live,menu);
    require_test(s.providerSeen && s.display.mode==Mode::Adaptive && s.display.target==12,"first live reading");
    for(const auto w:{live,weather_message(32000,0,0),weather_message(32000,0,2),
                      weather_message(32000,0,1),weather_message(32000,128,1)}){
        tick_engine(32000,w,menu);
        require_test(load_config(32000,true),"reload Auto while reader unavailable");
        tick_engine(32000,w,menu);
        KilroyWindV1 record{};
        require_test(s.cfg.automatic && s.providerSeen && s.display.mode==Mode::Adaptive &&
            s.display.actual==100 && s.display.target==100 && feed.read(&record,sizeof(record),32000) &&
            (record.flags&KDW_AUTO) && (record.flags&KDW_BYPASS),"Reload cannot demote Auto on stale or unusable data");
    }
    write("[Atmosphere]\nSchema=2\nMode=Auto\nCalm=.07\n");
    require_test(load_config(33000,true) && s.providerSeen,"reload changed calm");
    tick_engine(33000,weather_message(33000,32,1),menu);
    require_test(s.display.target==7 && s.display.actual==100,"fresh reader resumes updated calm with easing");
    write("[Wind]\nMultiplier=.25\n");
    require_test(load_config(33001,true) && !s.providerSeen && !s.cfg.automatic &&
                 s.cfg.wind.mode==Mode::Manual && s.cfg.wind.manual==.25f,"explicit Manual still wins");
    write("[Atmosphere]\nSchema=2\nMode=Auto\n[Hotkeys]\nReload=F7\n");
    require_test(load_config(33010) && !s.cfg.bindingsOK && s.readAt==43010 &&
        s.notice==ProfileNotice::Bindings,"duplicate shortcut can block its own reload key");
    tick_engine(33020,weather_message(33020,32,1),menu);
    write("[Wind]\nMultiplier=NaN\n");
    require_test(!load_config(43010) && s.cfg.valid && s.providerSeen && s.readAt==53010,
        "failed shortcut repair preserves active wind");
    write("[Atmosphere]\nSchema=2\nMode=Auto\n[Hotkeys]\nReload=F11\n");
    require_test(load_config(53010) && s.cfg.bindingsOK && s.cfg.keys[Reload].key==VK_F11 &&
        s.cfg.wind.mode==Mode::Adaptive && s.providerSeen && !s.readAt,
        "corrected binding restores input and keeps promoted Auto");
    write("[Wind]\nMultiplier=.25\n[Hotkeys]\nReload=F7\n");
    require_test(load_config(53020) && !s.cfg.bindingsOK && s.readAt,"bad shortcuts at boot");
    s.cfg.wind.manual=.40f;queue_save(53030);
    require_test(s.dirty && !s.readAt && !service_save(63030,false) && s.cfg.wind.manual==.40f &&
        read_settings(s.ini).wind.manual==.25f,"passive repair cannot displace queued menu changes");
    int calls=0;
    auto init=[&]{return ++calls==3;};
    ensure_hud(s,34000,init);
    ensure_hud(s,43999,init);
    require_test(calls==1 && !s.hudOK && s.hudRetryAt==44000,"initial HUD retry throttled");
    s.menuEnabled=false;ensure_hud(s,44000,init);
    s.menuEnabled=true;s.cfg.hud=false;ensure_hud(s,44000,init);
    require_test(calls==1,"disabled overlay cannot initialize");
    s.cfg.hud=true;s.cfg.displayOptions.opacity=0;ensure_hud(s,44001,init);
    require_test(calls==1,"transparent overlay cannot initialize");
    s.cfg.displayOptions.opacity=100;ensure_hud(s,44001,init);
    ensure_hud(s,54000,init);
    require_test(calls==2 && !s.hudOK && s.hudRetryAt==54001,"repeated HUD failures wait");
    ensure_hud(s,54001,init);ensure_hud(s,64002,init);
    require_test(calls==3 && s.hudOK && !s.hudRetryAt && s.reportPending,"HUD recovered once");
    std::cout<<"PASS damaged startup repair, Auto reload through reader dropouts, explicit override and HUD retries\n";
}
#include "monitor_worker.hpp"
#include "health_stress.hpp"
#include "mixed_session.hpp"
#include "slow_profile.hpp"
#include "day_session.hpp"
#include "menu_perf.hpp"
#include "backup_test.hpp"
#include "adaptive_recovery.hpp"
#include "adaptive_052.hpp"
#include "smart_053.hpp"
#include "defaults_054.hpp"
int main(int argc,char** argv){
    try{
        const auto folder=fs::temp_directory_path()/(L"KDW-test-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
        require_test(fs::create_directory(folder),"fresh isolated folder");
        State s(folder,Dispatch::Inline);g_state=&s;
        WindMenu menu;
        {
            auto check=std::make_unique<State>(folder,Dispatch::Inline);
            auto& w=*check;
            g_state=&w;
            w.ready=true;w.cfg.wind.mode=Mode::Adaptive;w.cfg.valid=true;
            w.readerMismatch=true;w.nextFileCheck=90000;
            auto input=sky_message(10000,32,1,1,1,.3f,10000);
            tick_engine(10000,input,menu);
            require_test(w.display.smartHint && wcsstr(wind_detail(w.display),L"Update both"),"mixed build F10 hint");
            w.readerMismatch=false;
            for(unsigned i=1;i<=8;++i)w.remember("test_gap",i,32);
            support_report(10001);
            auto recent=read_report(folder/L"KilroyDynamicWind-report.txt");
            require_test(recent.find("recent_wind_1: test_gap tick_ms=8 ")!=std::string::npos &&
                         recent.find("recent_wind_5: test_gap tick_ms=4 ")!=std::string::npos &&
                         recent.find("recent_wind_6:")==std::string::npos,"bounded newest-first history");
            g_state=&s;
        }
        auto remapped=default_bindings();
        remapped[More]={'W',0,L"W"};
        int samples=0;
        auto held=sample_primaries(remapped,[&](int k){if(k==VK_F10)++samples;return k=='W';});
        require_test(samples==1 && held['W'] && !held[VK_F8],"prime remapped held key and sample shared primary once");
        KeyRepeat repeat;
        require_test(!repeat.press(true && !held['W'],1,true),"no first press after rebind");
        held=sample_primaries(remapped,[](int){return false;});
        require_test(repeat.press(!held['W'],50,true),"new press allowed after release");
        s.ready=true;s.startupIssue=WindIssue::None;
        s.diag.minimum=Level::Warning;
        auto report=[&](const char* code){
            support_report();
            const auto json=read_report(folder/L"KilroyDynamicWind-report.json");
            const auto plain=read_report(folder/L"KilroyDynamicWind-report.txt");
            require_test(json.find(std::string("\"reader_status\": \"")+code+"\"")!=std::string::npos &&
                         plain.find(std::string("reader_status: ")+code+"\n")!=std::string::npos &&
                         json.find(reader_advice(s.reader).help)!=std::string::npos &&
                         plain.find(reader_advice(s.reader).help)!=std::string::npos,code);
            require_test(json.find("KDW-test-")==std::string::npos,"fixture path leaked");
        };
        tick_engine(500,{},menu);
        require_test(s.cfg.automatic && s.display.mode==Mode::Manual && s.display.target==15,"auto startup");
        report("reader_missing");
        auto step=[&](unsigned t,unsigned mask,unsigned state=1){tick_engine(t,weather_message(t,mask,state),menu);};
        step(750,0);
        require_test(s.display.mode==Mode::Manual,"zero cannot select Adaptive");report("zero_mask");
        step(1000,32);
        require_test(s.display.mode==Mode::Adaptive && s.display.target==15,"auto activation");report("live");
        require_test(capture_report().json.find("weather_trace_csv")==std::string::npos,"trace off by default");
        s.diag.minimum=Level::Trace;
        tick_engine(1100,sky_message(1100,32,1,1,0,0.f,1050),menu);
        const auto traced=capture_report();
        require_test(traced.json.find("weather_trace_csv")!=std::string::npos &&
                     traced.json.find("1100,1050,capture,0,live,32,0,0,")!=std::string::npos &&
                     traced.text.find("1100,1050,capture,0,live,32,0,0,")!=std::string::npos,"zero trace and capture clock");
        s.diag.minimum=Level::Warning;
        step(1250,32,2);
        require_test(!s.weatherTrace.size && capture_report().json.find("weather_trace_csv")==std::string::npos,
                     "disable trace and clear ring");
        require_test(s.display.actual==100 && s.display.field.status==FieldStatus::Waiting,"no service");
        KilroyWindV1 record{};
        require_test(feed.read(&record,sizeof(record),1250) && !(record.flags&KDW_FIELD_LIVE) &&
                     (record.flags&KDW_BYPASS),"no false live bit");
        s.files.lua=Presence::Found;
        step(1500,0,2);report("no_snapshot");
        step(1750,0,0);report("world_paused");
        auto switched=sky_message(1800,32,1,1,0,.2f,1800);
        switched.gate=Gate::Recovered;
        tick_engine(1800,switched,menu);report("live");
        require_test(s.switchCount==1 && s.display.target==15 &&
            read_report(folder/L"KilroyDynamicWind-report.txt").find("switched_actor")!=std::string::npos,
            "switched actor restores calm baseline and leaves report evidence");
        step(2000,32);step(2250,1);
        require_test(s.display.transition && s.display.target==15,"one rain event held");
        step(2500,65);
        require_test(!s.display.transition && s.display.target==100,"storm priority");
        tick_engine(4500,weather_message(2500,65,1),menu);report("stale");
        step(4750,129);report("unknown_mask");
        s.cfg.wind.curve.followClouds=1;
        for(unsigned t:{4800u,5050u,5300u})tick_engine(t,sky_message(t,32,1,1,0,.5f,t),menu);
        report("live");
        const auto skyText=read_report(folder/L"KilroyDynamicWind-report.txt");
        const auto skyJson=read_report(folder/L"KilroyDynamicWind-report.json");
        require_test(s.display.weather_hint && std::wstring_view(s.display.weather_hint)==L"Following measured cloud cover" &&
            s.display.observedCover==50 && wind_headline(s.display)==L"Cover 50%" &&
            skyJson.find("hud_cover_percent")!=std::string::npos &&
            skyJson.find("cloud_gust_added_points")!=std::string::npos && s.display.target==20 && skyText.find("cloud_cover_percent: 50\n")!=std::string::npos &&
            skyJson.find("\"cloud_tracking\": \"tracking\"")!=std::string::npos &&
            skyJson.find("\"cloud_filtered_percent\": \"50\"")!=std::string::npos,"cloud worker and reports");
        tick_engine(5350,sky_message(5350,17,1,1,0,.97f,5350),menu);
        report("live");
        const auto rainJson=read_report(folder/L"KilroyDynamicWind-report.json");
        require_test(s.display.target==20 && s.display.transition &&
            rainJson.find("\"cloud_tracking\": \"awaiting rain\"")!=std::string::npos &&
            rainJson.find("\"cloud_filtered_percent\": \"50\"")!=std::string::npos,
            "pending shower must preserve the filtered dry wind in the HUD and report");
        WeatherMailbox collision;
        collision.put(sky_message(5400,32,1,1,0,.8f,5400));
        collision.put(sky_message(5410,32,1,1,0,.2f,5400));
        tick_engine(5410,collision.get(),menu);report("clock_conflict");
        require_test(!feed.read(&record,sizeof(record),5410) && !s.front.sky.samples &&
            s.display.observedCover<0 && s.display.target==100,"conflict retires V1 and cloud display");
        collision.put(weather_message(5550,32,1));
        tick_engine(5550,collision.get(),menu);report("live");
        require_test(read_report(folder/L"KilroyDynamicWind-report.txt").find("weather_clock_conflicts: 1\n")!=std::string::npos,
                     "conflict evidence survives recovery");
        require_test(feed.read(&record,sizeof(record),5550) && (record.flags&KDW_FIELD_LIVE),"V1 resumes after conflict");
        require_test(!s.front.sky.active() && s.display.target==15 &&
            read_report(folder/L"KilroyDynamicWind-report.txt").find("cloud_cover_percent: unavailable")!=std::string::npos,
            "no stale cover after downgrade");
        s.cfg.wind.curve.followClouds=0;
        select_mode(s.cfg,Mode::Manual);s.cfg.wind.manual=.05f;
        for(unsigned i=5800;i<=25000;i+=16)step(i,0);
        require_test(s.display.actual==5 && s.display.target==5 && !s.display.weather_hint,"manual 5");
        s.ready=false;s.startupIssue=WindIssue::Database;
        step(25100,0);report("zero_mask");
        require_test(s.display.actual==100 && s.display.preference==5 &&
              read_report(folder/L"KilroyDynamicWind-report.json").find("cdal_database_or_ids")!=std::string::npos,"blocker and preference");
        s.ready=true;s.startupIssue=WindIssue::None;
        select_mode(s.cfg,Mode::Adaptive);
        for(int i=1;i<=3;++i){
            g_kilroy_sample.store(sample_pair(0.5f,0.75f));++g_kilroy_hits;
            sample_health();sample_health();
            require_test(s.degraded==(i==3),"paused worker cannot count one bad sample twice");
        }
        step(25200,32);
        require_test(s.display.issue==WindIssue::Health && s.display.actual==100,"bad samples suspend scaling");
        for(int i=1;i<=3;++i){
            g_kilroy_sample.store(sample_pair(0.5f,0.5f));++g_kilroy_hits;
            sample_health();sample_health();
            require_test(s.degraded==(i!=3),"three new healthy samples to resume");
        }
        step(25400,32);
        require_test(s.display.issue==WindIssue::None && s.display.target==15,"healthy recovery");
        uint64_t now=25500;
        auto stable=[&](int frames){
            WeatherMessage w{};
            for(int n=0;n<frames;++n,now+=16){
                if(n%16==0)w=weather_message(now,32,1);
                tick_engine(now,w,menu);
                s.hud.presentation(s.display,false);
                s.hud.tick(nullptr,now);
            }
        };
        stable(40000);support_report();
        const auto before=metrics();
        stable(1000000);
        const auto after=metrics();
        require_test(!s.reportPending && s.display.actual==15 && !fs::exists(s.ini),"idle changes");
        {
            State freshState(folder,Dispatch::Inline);
            freshState.ready=true;
            freshState.startupIssue=WindIssue::None;
            g_state=&freshState;
            profile_run(freshState,menu);
        }
        {
            State repaired(folder,Dispatch::Inline);
            repaired.ready=true;repaired.startupIssue=WindIssue::None;
            g_state=&repaired;
            recovery_run(repaired,menu);
        }
        adaptive_recovery::run(folder);
        recovery052::run(folder);
        smart053::run(folder);
        monitor_worker::run(folder);
        health_stress::run(folder);
        mixed_session::run(folder);
        backup_test::run(folder);
        menu_perf::redraw_checks();
        if(argc==2 && std::string(argv[1])=="--perf")menu_perf::run(folder);
        disk_fixture::run(folder);
        defaults054::run(folder,argc==3 && std::string(argv[1])=="--profile-copy"?argv[2]:nullptr);
        if(argc==3 && std::string(argv[1])=="--day")day_session::run(folder,uint32_t(std::stoul(argv[2])));
        g_state=nullptr;
        fs::remove_all(folder);
        std::cout<<"PASS worker, reports, Auto, Manual, disabled CDAL and idle. 1M synthetic ticks, CPU ms "
                 <<(after.cpu-before.cpu)/10000.0<<", private bytes before "<<before.bytes<<", after "<<after.bytes<<"\n";
        return 0;
    }catch(const std::exception& ex){std::cerr<<ex.what()<<"\n";return 1;}
}
