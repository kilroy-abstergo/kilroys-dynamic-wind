namespace monitor_worker {
void run(const fs::path& folder){
    {
        State boot(folder,Dispatch::Inline);g_state=&boot;WindMenu prefs;
        boot.ready=true;boot.startupIssue=WindIssue::None;
        boot.files.reader=boot.files.host=boot.files.lua=Presence::Found;
        boot.files.readerLoaded=boot.files.hostLoaded=boot.files.luaLoaded=true;
        boot.nextFileCheck=999999;select_mode(boot.cfg,Mode::Adaptive);
        WeatherMailbox mailbox;
        for(uint64_t now=1000;now<121000;now+=250){
            const bool world=now>=68000;
            auto msg=weather_message(now,world?(now%2000?32:48):0,world?1:2,1,world?(now/1000)%2:0);
            msg.gate=world?Gate::Normal:Gate::Service;
            mailbox.put(msg);tick_engine(now,mailbox.get(),prefs);
            require_test(!boot.monitor.banner(now,false) && !boot.monitor.incident.number &&
                         !boot.monitor.recovery.pending && !boot.monitor.recoveries,"no false alarm on joining world");
        }
        require_test(boot.monitor.played,"world observed");g_state=nullptr;
        std::cout<<"PASS boot replay, zero false incidents or popups on service wait, field entry and overrides\n";
    }
    {
        State w(folder,Dispatch::Inline);g_state=&w;
        WeatherMailbox box;WindMenu menu;
        w.ready=false;w.startupIssue=WindIssue::Missing;
        auto step=[&](uint64_t t,Gate gate,unsigned state){
            auto msg=weather_message(t,32,state);msg.gate=gate;box.put(msg);
            tick_engine(t,box.get(),menu);
            return w.monitor.banner(t,false);
        };
        for(uint64_t t=1000;t<91000;t+=250){
            require_test(!step(t,t<31000?Gate::Service:t<61000?Gate::Loading:Gate::NotReady,t<31000?2:0),
                         "setup fault cannot appear during load");
            require_test(is_problem(w.monitor.current),"diagnostics available while suspended");
        }
        for(uint64_t t=91000;t<99000;t+=250)
            require_test(!step(t,Gate::Normal,1),"no first-frame popup");
        require_test(is_problem(step(99000,Gate::Normal,1)),"persistent setup error reaches player");
        require_test(!step(99250,Gate::Loading,0),"loading interrupts notice");
        for(uint64_t t=99500;t<110000;t+=250){
            tick_engine(t,box.get(),menu);
            require_test(!w.monitor.banner(t,false),"stale loading signal never authorizes alert");
        }
        w.ready=true;w.startupIssue=WindIssue::None;
        for(uint64_t t=110000;t<119000;t+=250)step(t,Gate::Normal,1);
        w.backupFailed=true;
        for(uint64_t t=119000;t<121500;t+=250)require_test(!step(t,Gate::Normal,1),"backup problem pending");
        box.put(weather_message(121600,0,0));
        for(uint64_t t=121750;t<129750;t+=250)require_test(!step(t,Gate::Normal,1),"missed pause restarts both clocks");
        require_test(is_problem(step(129750,Gate::Normal,1)),"persistent backup warning");
        g_state=nullptr;
        std::cout<<"PASS loading replay, 90 s setup fault, stale loading, hidden pause, field grace and backup failure\n";
    }
    State s(folder,Dispatch::Inline);g_state=&s;
    WindMenu menu;
    s.ready=true;s.startupIssue=WindIssue::None;
    select_mode(s.cfg,Mode::Adaptive);
    WeatherMailbox box;
    auto step=[&](uint64_t now,unsigned count,unsigned known=1){
        box.put(sky_message(now,32,1,known,count,.4f,now));
        tick_engine(now,box.get(),menu);
    };
    step(1000,0);step(1250,1);
    require_test(s.display.yielding && s.display.actual==100 && s.display.target==100,"smart yield");
    require_test(!s.monitor.banner(1250,false),"handoff silent with F10 closed");
    step(1500,0);
    for(unsigned i=0;i<240;++i)tick_engine(1500+i,box.get(),menu);
    require_test(s.monitor.controller.zeros==1 && s.display.checkingOverride,"one publication cannot confirm return");
    step(1750,0);step(2000,2);
    require_test(s.display.yielding && s.monitor.controller.count==2,"chattering controller");
    step(2250,0);step(2500,0,0);
    require_test(s.display.checkingOverride && !s.monitor.controller.zeros,"unknown is not explicit zero");
    step(2750,0);step(3000,0);step(3250,0);
    require_test(!s.display.yielding && s.display.target==15 && !s.monitor.current,"three clean polls");
    step(3500,1);step(3750,0,0);step(5250,0,0);
    require_test(!s.display.yielding && s.display.target==15,"controller lease expires without invented counts");
    select_mode(s.cfg,Mode::Manual);
    step(5500,1);require_test(s.display.target==15 && !s.display.yielding,"smart preserves Manual");
    s.cfg.wind.curve.cooperate=1;step(5750,1);require_test(s.display.yielding,"explicit all modes");
    s.cfg.wind.curve.cooperate=0;step(6000,1);require_test(!s.display.yielding,"explicit keep scaling");
    select_mode(s.cfg,Mode::Adaptive);s.cfg.wind.curve.cooperate=2;
    box.put(weather_message(6250,0,0));tick_engine(6250,box.get(),menu);
    require_test(s.display.actual==100 && !s.monitor.current,"real load suppressed");
    step(6500,0);tick_engine(8200,box.get(),menu);tick_engine(12000,box.get(),menu);
    require_test(s.monitor.current && s.display.actual==100,"stale warning");
    step(12250,0);
    require_test(s.monitor.current && s.monitor.recovery.pending && s.display.target==15,"one frame cannot prove recovery");
    step(12500,0);step(12750,0);
    require_test(!s.monitor.current && s.monitor.recovery.pending,"field restored, waiting for native evidence");
    auto poll=[&](uint64_t now,bool focus){
        const auto w=weather_message(now,32,1);
        sample_health(now);monitor_calls(s,w,now,focus);tick_engine(now,w,menu);
    };
    for(int i=0;i<30;++i)poll(13000+i*500,false);
    require_test(!s.monitor.calls.stalled,"unfocused clock excluded");
    for(int i=0;i<24;++i)poll(28000+i*500,true);
    require_test(!s.monitor.calls.stalled,"no early alert");
    poll(40000,true);
    require_test(s.display.issue==WindIssue::Stalled && s.display.actual==100 &&
        s.monitor.current.level==Severity::Error,"no callbacks under active field");
    require_test(!s.monitor.banner(40000,false),"immediate fallback, popup pending");
    for(uint64_t t=40500;t<=43000;t+=500)poll(t,true);
    require_test(s.monitor.banner(43000,false)==core_alert(WindIssue::Stalled),"stopped calls warning");
    const auto recoveries=s.monitor.recoveries;
    for(int i=1;i<=3;++i){
        g_kilroy_sample.store(sample_pair(.6f,.6f));++g_kilroy_hits;poll(43000+500*i,true);
        require_test(s.monitor.calls.stalled==(i<3),"stall recovery threshold");
    }
    require_test(s.monitor.recoveries==recoveries && s.monitor.recovery.pending,"bypass matches cannot clear a fault");
    require_test(s.monitor.banner(44500,false).level==Severity::Recent,"recovered readings do not flash away");
    for(uint64_t t=45000;t<=61000;t+=500){
        float factor=g_kilroy_factor.load();
        g_kilroy_sample.store(sample_pair(.6f,.6f*factor));++g_kilroy_hits;poll(t,true);
    }
    require_test(s.monitor.recoveries==recoveries+1 && s.monitor.health.status==Health::Verified &&
        s.display.target==15 && !s.monitor.current,"healthy active recovery");
    require_test(capture_report().text.find("wind_calls_stalled: no")!=std::string::npos,"recovery report");
    g_state=nullptr;
    std::cout<<"PASS Smart, legacy, re-entry, missing reader, 12 s wind stall, three valid checks and recovery HUD\n";
}
}
