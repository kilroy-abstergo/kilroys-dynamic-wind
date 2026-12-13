#include "diagnostics.hpp"
#include "weather_mailbox.hpp"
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
int wmain(int argc,wchar_t** argv){
    if(argc!=2)return 2;
    auto dir=fs::path(argv[1])/(L"test-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    fs::create_directories(dir);
    try{
        auto path=dir/L"wind.ini";
        bsx_world_service_v1 service{};service.struct_size=sizeof(service);service.api_version=1;
        expect(observe_world(nullptr).state==2 && observe_world(&service).state==2,"absent and incomplete weather service");
        bsx_world_player_state_v1 sample{};service.context=&sample;
        service.snapshot_player_state=[](void* ctx,bsx_world_player_state_v1* out,char*,size_t)->bsx_result{
            if(!ctx||out->struct_size!=sizeof(*out))return BSX_E_ARGS;
            *out=*static_cast<bsx_world_player_state_v1*>(ctx);return BSX_OK;};
        expect(observe_world(&service).state==0,"loading");
        sample.world_ready=sample.has_weather_mask=1;sample.weather_mask=32|4;
        expect(classify(observe_world(&service).mask)==Weather::Sunny,"dry sunny and windy is still calm");
        sample.weather_mask=64|1;expect(classify(observe_world(&service).mask)==Weather::Storm,"real storm beats rain");
        sample.has_cutscene=sample.in_cutscene=1;expect(observe_world(&service).state==0,"cutscene guard");
        sample.in_cutscene=0;sample.has_weather_mask=0;expect(observe_world(&service).mask==0,"missing field stays unknown");
        service.context=nullptr;expect(observe_world(&service).state==2,"provider failure");
        auto c=read_settings(path);expect(c.automatic && c.wind.mode==Mode::Manual && c.wind.manual==0.15f,"fresh default soft wind");
        std::ofstream(path)<<"[Wind]\nMultiplier=0.35\nEnabled=1\n[Hotkeys]\nToggle=F10\nIncrease=Alt+F8\n[Custom]\nKeep=hello\n";
        c=read_settings(path);
        expect(c.valid&&c.legacy&&!c.automatic&&c.wind.manual==0.35f,"legacy migration");
        expect(c.keys[Toggle].modifiers==Control&&c.keys[Panel].key==VK_F10&&c.keys[More].modifiers==Alt,"legacy key migration");
        expect(persist_settings(path,c),"atomic write");
        expect(!read_settings(path).legacy && read_settings(path).keys[More].modifiers==Alt && field(path,L"Custom",L"Keep",L"")==L"hello","round trip plus unknown settings");
        const auto before=contents(path);HANDLE lock=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        expect(lock!=INVALID_HANDLE_VALUE,"lock test file");expect(!persist_settings(path,c),"occupied target");CloseHandle(lock);expect(contents(path)==before,"failed save preserves bytes");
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
        Diagnostics d(dir/L"test.log",1024);d.minimum=Level::Trace;
        for(unsigned i=0;i<16;++i)d.write(Level::Warning,"TEST","W1","same",i);
        d.write(Level::Info,"TEST","I1","different",100);expect(contents(dir/L"test.log").find("suppressed=15")!=std::string::npos,"duplicate aggregation");
        std::thread one([&]{for(int i=0;i<110;++i)d.write(Level::Debug,"TEST","D",std::to_string(i));});
        std::thread two([&]{for(int i=0;i<110;++i)d.write(Level::Debug,"TEST","E",std::to_string(i));});one.join();two.join();
        expect(fs::exists(dir/L"test.log.2")&&!fs::exists(dir/L"test.log.3")&&fs::file_size(dir/L"test.log")<=1024,"bounded concurrent rotation");
        for(int i=0;i<25;++i)d.write(Level::Warning,"TEST","W",std::to_string(i));expect(d.issues().size()==16,"bounded error history");
        expect(json_string("a\"\nb")=="\"a\\\"\\nb\"","JSON quoting");
        expect(!atomic_report(dir/L"missing"/L"report","test"),"unwritable report path");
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
        for(auto version:{"0.9.1","0.9.2","0.9.20","0.9.2-beta","0.9.3","0.10.0","0.9.0",""}){
            for(auto api:{0u,9u,10u,11u})for(bool complete:{false,true}){
                const auto issue=runtime_check(version,api,complete);
                const bool allowed=(std::string(version)=="0.9.1" || std::string(version)=="0.9.2") && api==10 && complete;
                expect((issue==WindIssue::None)==allowed,"version/API matrix");
                // Model successful database and site checks separately from release acceptance.
                for(bool matched:{false,true}){
                    auto simulated=response(manual,allowed && matched,{100,0,true},100);
                    expect(simulated.bypass==!(allowed && matched) && whole_percent(simulated.target)==(allowed && matched?5:100),"manual 5 / fresh empty mask");
                }
            }
        }
        expect(inspect_runtime(nullptr).issue==WindIssue::Missing,"no CDAL");
        expect(inspect_runtime(GetModuleHandleW(nullptr)).issue==WindIssue::Interface,"not a CDAL module");
        auto native=response(manual,false,{100,0,true},100);
        panel.wind=wind_display(manual,field_state({100,0,true},100),native,1,false,false);
        auto oldView=panel.wind;
        panel.wind.issue=WindIssue::Version;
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
