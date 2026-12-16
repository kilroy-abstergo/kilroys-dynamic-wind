// Isolated worker replay. The only call target is this deterministic fixture.
namespace health_stress {
float native_value(void* v){return *static_cast<float*>(v);}
struct Scenario {
    State s;
    WindMenu menu;
    WeatherMailbox box;
    InputContinuity keys;
    uint64_t now=1000;
    unsigned denied=0,alerts=0,bypass=0,green=0;
    uint64_t first=0;
    explicit Scenario(const fs::path& folder):s(folder,Dispatch::Inline){
        g_state=&s;s.ready=true;s.startupIssue=WindIssue::None;s.diag.minimum=Level::Critical;
        select_mode(s.cfg,Mode::Adaptive);s.session="fixture044";
        g_kilroy_factor.store(.15f);
        step(Gate::Normal,1);
    }
    ~Scenario(){g_state=nullptr;}
    void step(Gate gate,unsigned state,unsigned mask=32,unsigned overrides=0,float wind=2.f,bool corrupt=false){
        now+=250;
        auto x=weather_message(now,mask,state,1,overrides);x.gate=gate;box.put(x);
        auto w=box.get();
        const bool ready=keys.ready(w,now);
        if(!ready)++denied;
        if(corrupt){g_kilroy_sample.store(sample_pair(wind,wind*.77f));++g_kilroy_hits;}
        else KilroyWindThunk(&wind);
        if(now%500==0){sample_health(now);monitor_calls(s,w,now,ready);}
        tick_engine(now,w,menu);
        auto& m=s.monitor;
        const auto banner=m.banner(now,false);
        if(!suppress_overlay(w,now,m) && is_problem(banner)){++alerts;if(!first)first=now;}
        if(banner.level==Severity::Restored)++green;
        if(s.display.actual==100)++bypass;
    }
};
void recovery_043(const fs::path& folder){
    for(bool automatic:{false,true}){
        State s(folder,Dispatch::Inline);g_state=&s;WindMenu menu;WeatherMailbox box;
        s.ready=true;s.startupIssue=WindIssue::None;
        s.files.reader=s.files.host=s.files.lua=Presence::Found;
        s.files.readerLoaded=s.files.hostLoaded=s.files.luaLoaded=true;
        s.nextFileCheck=999999;
        select_mode(s.cfg,automatic?Mode::Manual:Mode::Adaptive);s.cfg.automatic=automatic;
        auto step=[&](uint64_t t,Gate gate,unsigned state){
            auto w=weather_message(t,state==1?32:0,state);w.gate=gate;box.put(w);
            tick_engine(t,box.get(),menu);
            return s.monitor.banner(t,false);
        };
        for(uint64_t t=1000;t<121000;t+=250)
            require_test(!step(t,Gate::Service,2) && !s.monitor.reader.unstable,"unbounded boot wait");
        for(uint64_t t=121000;t<129000;t+=250)
            require_test(!step(t,Gate::ReadyGap,2),"waiting for independent readiness and confirmation");
        require_test(is_problem(step(129000,Gate::ReadyGap,2)) && !s.providerSeen &&
                     s.display.mode==(automatic?Mode::Manual:Mode::Adaptive),"live BSX, missing provider");
        require_test(!step(129250,Gate::Loading,2) && !s.monitor.entered,"load barrier cancels warning");
        for(uint64_t t=129500;t<142000;t+=250)
            require_test(!step(t,Gate::Loading,2),"no replay during load");
        for(uint64_t t=142000;t<150000;t+=250)
            require_test(!step(t,Gate::Normal,1),"real field returns quietly");
        require_test(s.display.mode==Mode::Adaptive && !s.monitor.current,"live recovery");
        g_state=nullptr;
    }
    {
        State s(folder,Dispatch::Inline);g_state=&s;WindMenu menu;
        s.ready=true;s.startupIssue=WindIssue::None;
        s.files.reader=s.files.host=s.files.lua=Presence::Found;
        s.files.readerLoaded=s.files.hostLoaded=s.files.luaLoaded=true;
        s.nextFileCheck=999999;select_mode(s.cfg,Mode::Adaptive);
        for(uint64_t t=1000;t<=45000;t+=500){
            s.lastHealthPair=t<20000?1000:t;
            tick_engine(t,{},menu);
            require_test(!s.monitor.banner(t,false) && !s.monitor.entered,"wind calls do not prove play");
            require_test(s.monitor.silent.failed==(t>=32000),"independent no-frame diagnosis");
        }
        require_test(is_problem(s.monitor.banner(45000,true)) &&
            capture_report().text.find("reader_frames_missing: yes")!=std::string::npos,"silent reader diagnostic");
        tick_engine(45250,weather_message(45250,32,1),menu);
        require_test(!s.monitor.silent.failed,"first field clears no-frame diagnosis");
        g_state=nullptr;
    }
    std::cout<<"PASS independent readiness, 120 s boot, dead provider in Auto and Adaptive, silent FRAME stream and return\n";
    {
        Scenario r(folder);
        for(unsigned i=0;i<28;++i)r.step(Gate::Normal,1);
        for(unsigned i=1;i<=30;++i){
            r.step(Gate::Service,2);
            for(int j=0;j<3;++j)r.step(Gate::Normal,1);
            require_test(r.s.monitor.repeats.total==unsigned(i>=10),"one warning per repeated fault");
            if(i<13)require_test(!r.alerts,"ten gaps require normal confirmation");
        }
        require_test(r.alerts==26 && !r.green && !r.s.monitor.current &&
            capture_report().text.find("repeat_reason: reader_gap")!=std::string::npos,"one 6.5s burst warning");
    }
    {
        RepeatWatch r;
        const auto bit=1u<<RepeatWatch::Invalid;
        auto step=[&](uint64_t t,unsigned mask,bool focus=true){return r.observe(t,focus,Mode::Adaptive,mask);};
        for(uint64_t t=100;t<60100;t+=1)require_test(!step(t,bit),"long failure counts once");
        for(uint64_t t=60100;t<100100;t+=250)require_test(!step(t,t%3500==100?bit:0),"ten outside 30s");
        step(100100,0,false);
        for(uint64_t t=100350;t<104350;t+=250)require_test(!step(t,(t/250)%2?bit:1u<<RepeatWatch::Mismatch),"do not pool unrelated causes");
        step(104350,0,false);
        for(uint64_t t=104600;t<=109100;t+=250)
            require_test(step(t,(t-104600)%500?0:bit)==(t==109100),"exact tenth edge");
        require_test(!r.observe(109200,true,Mode::Manual,bit) && !r.alert(109200),"mode change discards burst");
        require_test(!step(3000,0),"clock rollback");
    }
    {
        Scenario r(folder);
        for(unsigned i=0;i<30;++i)r.step(Gate::Normal,1);
        for(unsigned i=0;i<18;++i){
            if(i==9)r.step(Gate::Loading,0);
            r.s.backupFailed=true;r.step(Gate::Normal,1);
            r.s.backupFailed=false;r.step(Gate::Normal,1);
        }
        require_test(!r.s.monitor.repeats.total && !r.alerts,"load cannot merge unrelated bursts");
        for(unsigned i=0;i<60;++i){
            r.s.backupFailed=(i%2)==0;r.step(Gate::Normal,1);
        }
        require_test(r.s.monitor.repeats.total==1 && r.alerts==26,"continued backup failures have one stable card");
    }
    std::cout<<"PASS repeated faults, 10 independent gaps in 30 s, 60000 held polls, 6.5 s one-shot, focus, change and expiry\n";
}
void regressions(const fs::path& folder){
    for(auto gate:{Gate::Controls,Gate::Settling,Gate::Guarded,Gate::Changing}){
        Scenario r(folder);
        for(int i=0;i<240;++i)r.step(gate,0);
        require_test(r.denied==240 && r.bypass==240 && r.first==14500 && r.alerts>0 && !r.green,
                     "60s switch watchdog warns, never forces control");
        r.step(Gate::Recovered,1);
        require_test(!r.green && r.s.display.target==15,"first new actor poll cannot verify output");
        for(int i=0;i<72;++i)r.step(Gate::Recovered,1);
        require_test(r.s.monitor.recoveries==1 && !r.green && r.s.monitor.health.status==Health::Verified,
                     "resumption after a stalled switch");
    }
    for(auto gate:{Gate::NotReady,Gate::NoSignals,Gate::Closed,Gate::Movie,Gate::Cutscene,Gate::Dead,Gate::Loading}){
        Scenario r(folder);
        for(int i=0;i<240;++i)r.step(gate,0);
        require_test(!r.alerts && !r.green && r.bypass==240 && r.denied==240,"genuine stop stays silent");
    }
    {
        Scenario r(folder);
        for(int i=0;i<240;++i)r.step(i%2?Gate::Guarded:Gate::Settling,0);
        require_test(r.denied==240 && r.bypass==240 && r.first==14500,"alternating switch watch");
    }
    {
        Scenario r(folder);
        for(int i=0;i<240;++i)r.step(i%12?Gate::Service:Gate::Normal,i%12?2:1);
        require_test(r.alerts && r.first==9250 && r.s.monitor.reader.unstable && !r.green,"repeated short losses");
        std::cout<<"PASS 037 regression, 1 fresh poll per 3s, first warning after "<<r.first-1500<<" ms, no false green\n";
        for(int i=0;i<60;++i)r.step(Gate::Normal,1,32,0,0);
        require_test(!r.green && r.s.monitor.recovery.pending,"zero input cannot prove return");
        for(int i=0;i<20;++i)r.step(Gate::Normal,1);
        require_test(!r.green && r.s.monitor.recoveries==1,"stable input and reader required");
    }
    std::cout<<"PASS 60 s single and alternating switch stalls detected at 10s, displayed at 13s, F10 stays gated. Save, movie, cutscene, death and load stay silent\n";
}
void capture(const fs::path& folder){
    Scenario r(folder);
    for(int i=0;i<60;++i)r.step(Gate::Normal,1);
    require_test(r.s.monitor.health.status==Health::Verified,"steady active sample");
    for(int i=0;i<8;++i)r.step(Gate::Normal,1,32,0,2,true);
    auto& m=r.s.monitor;
    require_test(!r.alerts && m.meter.mismatch && m.incident.active && m.incident.n>=21,"mismatch starts bounded capture");
    for(int i=0;i<12;++i)r.step(Gate::Normal,1,32,0,2,true);
    require_test(r.alerts && m.meter.mismatch,"sustained mismatch becomes visible");
    auto first=capture_report();
    require_test(!first.incident.empty() && first.write(),"incident starts immediately");
    const auto path=folder/L"KilroyDynamicWind-incident.txt";
    auto pre=read_report(path);
    require_test(pre.find("Wind output mismatch")!=std::string::npos &&
        pre.find("Capturing")!=std::string::npos && pre.find("-9")!=std::string::npos &&
        pre.find("mismatch,2,1.54,0.77")!=std::string::npos,"pre-failure observations");
    for(int i=0;i<48;++i)r.step(Gate::Normal,1);
    require_test(!m.incident.active && m.incident.n==41 && m.recoveries==1 && !m.meter.mismatch,
        "20 pre, trigger and 20 post rows");
    auto next=capture_report();
    HANDLE lock=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    require_test(lock!=INVALID_HANDLE_VALUE && !next.write() && read_report(path)==pre,"locked report preserves first capture");
    CloseHandle(lock);
    require_test(next.write() && read_report(path)==next.incident && next.incident.find("10000,")!=std::string::npos &&
        next.incident.find("Capture complete")!=std::string::npos,"complete incident after retry");
    for(int i=0;i<60;++i)r.step(Gate::Normal,1);
    require_test(capture_report().incident==next.incident,"preserved after ordinary polls");
    r.step(Gate::Normal,1,65);r.step(Gate::Normal,1,32,1);r.step(Gate::Recovered,1);
    unsigned bits=0;
    for(unsigned i=0;i<m.timeline.size;++i)bits|=m.timeline.at(i).events;
    require_test(bits==31,"all five timeline events");
    std::cout<<"PASS paired mismatch, recovery, 41 incident rows, locked-file retry, all 5 markers\n";
}
void handoff(const fs::path& folder){
    Scenario r(folder);
    // 100% while yielding and 100% while actively filtering compare equal.
    // The measurements belong to different owners of the wind.
    select_mode(r.s.cfg,Mode::Manual);
    r.s.cfg.wind.manual=1.f;
    r.s.cfg.wind.curve.cooperate=1;
    for(int i=0;i<24;++i)r.step(Gate::Normal,1,32,1);
    auto& m=r.s.monitor;
    require_test(m.health.status==Health::Paused && m.meter.good==3,"bypassed samples available");
    r.step(Gate::Normal,1);
    require_test(m.health.status!=Health::Verified && !m.meter.good && m.health.ratio<0,"no bypass evidence after return");
    for(int i=0;i<16;++i)r.step(Gate::Normal,1);
    require_test(m.health.status==Health::Verified,"manual 100% rechecked");
    r.box.put(weather_message(r.now+50,0,0));
    r.step(Gate::Normal,1);
    require_test(!m.meter.good && m.health.status!=Health::Verified,"pause between worker ticks");
    for(int i=0;i<12;++i)r.step(Gate::Normal,1);
    require_test(m.health.status==Health::Verified,"fresh after travel");
    auto invalid=[&](uint64_t time,float result){
        g_kilroy_sample.store(sample_pair(.5f,result));++g_kilroy_hits;sample_health(time);
    };
    auto time=r.now;
    for(int i=0;i<3;++i)invalid(time+=500,.8f);
    require_test(r.s.degraded,"invalid burst");
    invalid(time+=500,.5f);invalid(time+=500,.5f);invalid(time+=8000,.5f);
    require_test(r.s.degraded && r.s.healthy==1,"cannot revive on pre-gap evidence");
    invalid(time+=500,.5f);invalid(time+=500,.5f);
    require_test(!r.s.degraded,"valid burst after stale evidence");
    std::cout<<"PASS 100% handoff, short hidden travel, invalid sample recovery requires fresh observations\n";
}
#include "wind_drive_stress.hpp"
#include "adaptive_045.hpp"
void run(const fs::path& root){
    adaptive_edits();
    const auto folder=root/"health038";fs::create_directory(folder);
    g_kilroy_next=reinterpret_cast<void*>(native_value);
    FilterMeter meter;
    uint64_t clock=1000;
    for(unsigned i=0;i<1000000;++i){
        const float scale=float(i%101)/100;
        const float in=float((i*7919u)%100003u+1)/71;
        g_kilroy_factor.store(scale);
        meter.command(scale,clock);clock+=500;
        auto src=in;const float value=KilroyWindThunk(&src);
        const auto pair=unpack_pair(g_kilroy_sample.load());
        meter.read(pair[0],pair[1],scale,clock);
        require_test(pair[0]==in && pair[1]==value && value==in*scale &&
            meter.state==Signal::Match && std::abs(meter.ratio-scale)<.00001f,"paired native scale");
    }
    std::cout<<"PASS 1000000 paired in/out readings using the actual filter with synthetic inputs, 0-100%\n";
    adaptive_rise(folder);
    recovery_043(folder);regressions(folder);capture(folder);handoff(folder);wind_drive(folder);
    g_kilroy_next=nullptr;g_kilroy_factor.store(1);
}
}
