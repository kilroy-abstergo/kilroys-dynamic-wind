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
}
int main(){
    try{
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
        check(persist_settings(file,cfg),"write");
        const auto reload=read_settings(file);
        check(reload.valid && reload.wind.curve.rain==70 && reload.wind.curve.fog==100 &&
          reload.wind.curve.snow==35 && reload.wind.curve.cloud==0 && reload.wind.curve.cooperate==1 &&
          reload.wind.curve.pace==2,"round trip");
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
        check(read && !read(&v,sizeof v) && GetProcAddress(mod,"KilroyPublishWorldV2"),"real exports in dormant host");
        FreeLibrary(mod);
        std::cout<<"PASS "<<count<<" response and API checks including concurrent snapshots\n";
    }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}
}
