#include "settings.hpp"
#include "wind_api.hpp"
#include <iostream>
#include <atomic>
#include <thread>
using namespace kilroy;
namespace {
unsigned count=0;
void check(bool b,const char* name){++count;if(!b)throw std::runtime_error(name);}
bool almost_equal(float a,float b){return std::abs(a-b)<0.00001f;}
void check_breeze(){
    WindSettings s;
    const WeatherSample sun{12000,32,true,true,0,0};
    check(!s.curve.breeze && Front{}.resolve(s,true,sun,12000).target==s.calm,"off by default");
    s.curve.breeze=100;
    Front f;
    auto lull=f.resolve(s,true,sun,12000);
    check(lull.target<s.calm && f.resolve(s,true,sun,12900).target==lull.target,"lull and duplicate");
    check(f.resolve(s,true,sun,13501).bypass,"lost reader");
    check(f.resolve(s,true,{14000,64,true,true,0,0},14000).target==1.f,"storm priority");
    for(auto sample:{WeatherSample{12000,32,true,false,0,0},WeatherSample{12000,32,true,true,1,0},
                     WeatherSample{12000,32,true,true,0,-1},WeatherSample{12000,32,true,true,0,.4f},
                     WeatherSample{12000,32,true,true,0,NAN}}){
        check(Front{}.resolve(s,true,sample,12000).target==s.calm,"unavailable or overridden");
    }
    check(Front{}.resolve(s,false,sun,12000).bypass,"disabled");
    check(Front{}.resolve(s,true,{12000,32,false,true,0,0},12000).bypass,"unsafe");
    for(auto mode:{Mode::Manual,Mode::Vanilla,Mode::Serenity,Mode::Adaptive}){
        s.mode=mode;
        auto ref=s;ref.curve.breeze=0;
        for(unsigned m=0;m<256;++m){
            if(m==32 && mode==Mode::Adaptive)continue;
            auto sample=sun;sample.mask=m;
            auto a=Front{}.resolve(s,true,sample,12000),b=Front{}.resolve(ref,true,sample,12000);
            check(a.target==b.target && a.bypass==b.bypass,"other modes and masks unchanged");
        }
    }
    for(int v:{0,1,15,50,100}){
        s.calm=v/100.f;
        for(int depth:{1,50,100}){
            s.curve.breeze=depth;
            Front slow,fast;
            float prev=s.calm;
            for(uint64_t t=100;t<=120000;t+=100){
                auto sample=sun;sample.at=t;
                const float target=slow.resolve(s,true,sample,t).target;
                check(target<=s.calm && target>=s.calm*(1.f-.002f*depth)-1e-6f && valid_factor(target),"bounded lulls");
                check(std::abs(target-prev)<.005f,"smooth lulls");
                prev=target;
                for(uint64_t dt=0;dt<100;dt+=20)
                    check(fast.resolve(s,true,sample,t+dt).target==target,"reader-clock independence");
            }
        }
    }
}
void check_mode_changes(){
    WindSettings s;
    s.curve.pace=2;s.curve.cooperate=1;
    Front front;
    front.resolve(s,true,{100,64},100);
    front.resolve(s,true,{350,1},350);
    switch_mode(s,Mode::Manual);
    s.manual=.5f;
    auto cmd=front.resolve(s,true,{600,64},600);
    check(!cmd.bypass && cmd.target==s.manual && front.current==Weather::Unknown &&
          front.pending==Weather::Unknown && front.apply(.85f,cmd,.25)==.85f,"manual drops pending weather");
    cmd=front.resolve(s,true,{},1100);
    check(almost_equal(front.apply(.85f,cmd,.5),advance(.85f,cmd,.25)),"manual uses classic easing");
    float value=.85f;
    for(int p=0;p<=100;++p){
        s.manual=p/100.f;
        cmd=front.resolve(s,true,{},1200+p*100);
        const float next=front.apply(value,cmd,.1);
        check(!cmd.bypass && cmd.target==s.manual && next==advance(value,cmd,.1),
              "manual adjustments never restart the ramp");
        value=next;
    }
    for(int i=0;i<150;++i){
        cmd=front.resolve(s,true,{},11300+i*100);
        value=front.apply(value,cmd,.1);
    }
    check(value==1,"manual settles to exactly native");
    switch_mode(s,Mode::Serenity);
    cmd=front.resolve(s,true,{},26300);
    check(cmd.target==.08f && front.apply(.6f,cmd,.1)==.6f,"serenity starts at applied factor");
    switch_mode(s,Mode::Adaptive);
    cmd=front.resolve(s,true,{26400,32},26400);
    check(cmd.target==s.calm && front.apply(.5f,cmd,.1)==.5f,"no inherited weather on adaptive handoff");
    toggle_native(s);
    cmd=front.resolve(s,true,{26500,32},26500);
    check(cmd.bypass && front.apply(.5f,cmd,.1)==1,"vanilla interrupts ramp");
    toggle_native(s);
    cmd=front.resolve(s,true,{26600,1},26600);
    check(!cmd.bypass && cmd.target==adaptive_target(Weather::Rain,s.calm) &&
          front.apply(1,cmd,.1)==1,"resume at native with new adaptive target");

    for(auto sample:{WeatherSample{},WeatherSample{350,0},WeatherSample{350,192},
                     WeatherSample{350,64,false},WeatherSample{350,32,true,true,1},
                     WeatherSample{600,32}}){
        Front storm;
        storm.resolve(s,true,{100,64},100);
        storm.resolve(s,true,{200,32},200);
        cmd=storm.resolve(s,true,sample,350);
        check(cmd.bypass && cmd.target==1 && storm.apply(.4f,cmd,.15)==1 &&
              storm.current==Weather::Unknown && storm.pending==Weather::Unknown,"untrusted exit clears storm");
        cmd=storm.resolve(s,true,{600,32},600);
        check(!cmd.bypass && cmd.target==s.calm && storm.apply(1,cmd,.25)==1,"clean return after bypass");
    }
    Front changes;
    changes.resolve(s,true,{100,32},100);
    changes.resolve(s,true,{350,1},350);
    changes.resolve(s,true,{600,1},600);
    s.curve.pace=0;
    check(changes.resolve(s,true,{600,1},650).target==s.calm,"pace change cannot confirm a repeated sample");
    check(changes.resolve(s,true,{850,1},900).target>s.calm,"next reading confirms at new pace");
}
}
int main(){
    try{
        check_breeze();
        check_mode_changes();
        auto cfg=recommended();auto& w=cfg.wind;w.mode=Mode::Adaptive;w.calm=.1f;cfg.automatic=false;
        auto& c=w.curve;c.pace=1;
        Front f;
        auto tick=[&](uint64_t t,unsigned mask){return f.resolve(w,true,{t,mask,true},t);};
        check(almost_equal(tick(500,32).target,.10f),"sun");
        check(almost_equal(tick(750,1).target,.10f),"ignore one frame");
        check(almost_equal(tick(1000,32).target,.10f),"cancel false alarm");
        tick(1250,1);tick(1500,1);
        check(almost_equal(f.resolve(w,true,{1500,1,true},1750).target,.1f),"no advance without confirming sample");
        check(almost_equal(tick(1750,1).target,.55f),"sustained rain");
        check(tick(2000,65).target==1,"storm immediate");
        check(tick(2250,32).target==1,"no flash back");
        check(f.resolve(w,true,{2300,1,false},2310).bypass,"paused");
        check(almost_equal(tick(2500,32).target,.10f),"no old target on resume");
        check(f.resolve(w,true,{2500,32,true},4001).bypass,"stale");
        c.rain=70;c.snow=35;c.cloud=0;c.fog=100;c.cooperate=1;c.pace=2;
        check(almost_equal(tick(4500,1).target,.73f),"custom lift");
        check(tick(4750,2).target>.72f && almost_equal(tick(6000,2).target,.415f),"cinematic");
        check(tick(6250,65).target==1,"storm trumps rain");
        for(unsigned mode=0;mode<4;++mode){
            w.mode=Mode(mode);const auto cmd=f.resolve(w,true,{6500,32,true,true,1},6500);
            check(cmd.bypass && advance(.2f,cmd,.016,2)==1,"instant native during override");
        }
        w.mode=Mode::Adaptive;
        check(!tick(7000,32).bypass,"legacy reader remains supported");
        check(!f.resolve(w,true,{7100,32,true,true,0},7100).bypass,"controller with no overrides");
        check(advance(.1f,{1,false},.25,2)<advance(.1f,{1,false},.25,1),"pace ordering");
        check(advance(.1f,{1,false},.25,1)<advance(.1f,{1,false},.25,0),"classic ordering");
        for(unsigned m=0;m<256;++m)for(int pct=0;pct<=100;++pct){
            w.calm=pct/100.f;
            auto cmd=response(w,true,{101,m,true},102);
            check(cmd.bypass==(m==0||m>127)&&cmd.target>=w.calm && cmd.target<=1.f,"bounded mixed mask");
        }
        const auto file=fs::absolute(fs::path(L"response-test-"+std::to_wstring(GetCurrentProcessId())+L".ini"));
        check(!fs::exists(file),"clean fixture");
        check(!c.followClouds,"cloud response opt-in");
        check(!c.breeze,"profile defaults");
        c.breeze=75;c.cloudGust=63;c.rainGust=35;
        c.followClouds=1;
        check(persist_settings(file,cfg),"write");
        const auto reload=read_settings(file);
        check(reload.valid && reload.wind.curve.rain==70 && reload.wind.curve.fog==100 &&
          reload.wind.curve.snow==35 && reload.wind.curve.cloud==0 && reload.wind.curve.cooperate==1 &&
          reload.wind.curve.pace==2 && reload.wind.curve.followClouds==1 && reload.wind.curve.breeze==75 && reload.wind.curve.cloudGust==63 && reload.wind.curve.rainGust==35,"round trip");
        check(WritePrivateProfileStringW(L"Response",L"Breeze",L"101",file.c_str()) && !read_settings(file).valid,"reject bad depth");
        check(WritePrivateProfileStringW(L"Response",L"Breeze",nullptr,file.c_str()) && read_settings(file).valid && !read_settings(file).wind.curve.breeze,"missing depth");
        check(WritePrivateProfileStringW(L"Response",L"FollowClouds",L"2",file.c_str()) && !read_settings(file).valid,"reject invalid cloud response");
        check(WritePrivateProfileStringW(L"Response",L"FollowClouds",nullptr,file.c_str()) && read_settings(file).valid && !read_settings(file).wind.curve.followClouds,"old profile");
        for(auto val:{L"-1",L"1.5",L"101",L"0012",L"nan",L"5%"}) {
            check(WritePrivateProfileStringW(L"Response",L"Fog",val,file.c_str()) && !read_settings(file).valid,"reject invalid gain");
        }
        fs::remove(file);
        WindFeed feed;KilroyWindV1 v{};WindDisplay display;display.field={FieldStatus::Live,65,Weather::Storm};
        display.yielding=true;display.mode=Mode::Adaptive;
        check(!feed.read(&v,sizeof v,12),"no initial data");
        feed.update(10,display,{10,65,true,true,2},{1,true},1);
        check(!feed.read(nullptr,sizeof v,11)&&!feed.read(&v,47,11)&&!feed.read(&v,sizeof v,511)&&!feed.read(&v,sizeof v,9),"ABI guards");
        check(feed.read(&v,sizeof v,510) && v.size==48 && v.build==KILROY_BUILD && v.api==1 &&
              v.flags==(KDW_READY|KDW_FIELD_LIVE|KDW_CONTROLLER|KDW_YIELDING|KDW_BYPASS) && v.override_count==2 && v.weather_mask==65,"flags and version");
        std::atomic<bool> torn=false;
        std::thread writer([&]{for(int i=0;i<40000;i++) {float a=i%2?.2f:.9f;
            feed.update(10,display,{10,65,true,true,2},{a,false},a);}});
        for(int i=0;i<40000;i++)if(!feed.read(&v,sizeof v,20)||v.target!=v.applied)torn=true;
        writer.join();check(!torn,"atomic publication");
        auto mod=LoadLibraryW(L"KilroyDynamicWind.asi");
        check(mod!=nullptr,"actual ASI loads offline");
        auto read=reinterpret_cast<KilroyReadWindV1Fn>(GetProcAddress(mod,"KilroyReadWindV1"));
        check(read && !read(&v,sizeof v) && GetProcAddress(mod,"KilroyPublishWorldV2") && GetProcAddress(mod,"KilroyPublishWorldV3"),"real exports in dormant host");
        FreeLibrary(mod);
        std::cout<<"PASS "<<count<<" response and API checks including concurrent snapshots\n";
    }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}
}
