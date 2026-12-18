namespace smart053 {
using recovery052::Run;
void run(const fs::path& folder){
    // Worker timing from the previous intermittent run, including 0x3c.
    // The two current masks are simulated because older reports lack both.
    for(int policy:{0,2}){
        Run r(folder);auto& s=r.s;s.cfg.wind.curve.cooperate=policy;
        for(int i=0;i<76;++i){r.now+=250;r.field(60,Proof::Agreement,60);r.tick();}
        const auto at=r.now;
        unsigned skipped=0,highest=0;
        for(size_t i=0;i<std::size(recovery052::offsets);++i){
            const auto next=at+recovery052::offsets[i];
            while(r.now<next){
                r.now=std::min(next,r.now+16);
                if(r.now==next)r.field(i%2?60:0,i%2?Proof::Agreement:Proof::Brief,60);
                r.tick();skipped+=s.monitor.previousBypass;
                highest=std::max(highest,unsigned(s.display.actual));
            }
        }
        require_test(!skipped && highest==24 && s.watch.shortPolls==120 && !s.monitor.cards,"0x3C cadence");
        std::cout<<"PASS 0x3C recorded timings, 10% Calm, policy "<<policy<<", max 24%, 120 covered, zero bypass\n";
    }
    for(unsigned flags:{0x34u,0x3cu,0x30u,0x20u}){
        Run r(folder);auto& s=r.s;
        auto& cfg=s.cfg.wind;cfg.calm=.15f;cfg.curve.cooperate=2;
        const int expected=flags==0x34 || flags==0x30?25:flags==0x3c?29:15;
        auto poll=[&](Proof state=Proof::Agreement){
            r.now+=250;r.field(flags,state,flags);r.tick();
        };
        for(int i=0;i<12;++i){
            poll(i==0?Proof::Start:i==1?Proof::Training:Proof::Agreement);
            require_test(s.smart.probing && s.display.yielding && s.display.target==100,"Smart initial yield");
        }
        poll();
        require_test(s.smart.active && s.display.smartScaling && !s.display.yielding &&
                     !s.monitor.previousBypass && s.display.target==expected,"Smart resumes only after 3 seconds");
        for(int i=0;i<60;++i)poll();
        require_test(s.display.actual==expected && s.smart.resumes==1 && !s.monitor.cards &&
            s.monitor.meter.state==Signal::Match && !s.dirty,"stable measured dry scaling with no profile mutation");
        auto report=capture_report();
        require_test(report.text.find("smart_override_state: scaling_confirmed_dry")!=std::string::npos &&
            report.text.find("override_bypass: inactive")!=std::string::npos &&
            report.text.find("override_owner: not_exposed_by_bsx")!=std::string::npos,"honest override diagnostic");
        for(int i=0;i<240;++i){
            r.now+=250;
            if(i%2)r.field(flags,Proof::Agreement,flags);else r.field(0,Proof::Brief,flags);
            r.tick();require_test(s.display.actual==expected && s.smart.active,"no pulse during short gaps");
        }
        for(int i=0;i<120;++i){
            r.now+=250;r.field(0,i?Proof::Confirmed:Proof::Brief,flags);r.tick();
            require_test(!s.monitor.previousBypass && s.display.actual==expected,"continued current controller evidence");
        }
        r.now+=301;r.tick();
        require_test(!s.smart.active && s.display.yielding && s.smart.withdrawals==1,"expired at 301 ms");
        for(int i=0;i<30;++i){r.now+=250;r.field(0,Proof::Confirmed,flags);r.tick();}
        require_test(!s.smart.active && s.display.yielding,"no takeover on backup alone");
        for(int i=0;i<58;++i)poll();
        require_test(s.smart.active && s.smart.resumes==2 && s.display.actual==expected,"reacquire after real return");
        r.now+=250;r.box.put(sky_message(r.now,flags,1,1,0,.5f,r.now));r.tick();
        require_test(!s.smart.active && !s.monitor.previousBypass && s.display.actual==expected,
            "dropping from approved to zero overrides never pulses native");
        std::cout<<"PASS Smart 053 mask "<<flags<<" at 15% Calm -> "<<expected
                 <<"%, 3s check, 120 intermittent + 120 consecutive, expiry, resume, zero handoff\n";
    }
    // Conditions after a genuine takeover. Never carry evidence across barriers.
    for(int scenario=0;scenario<19;scenario++){
        Run r(folder);auto& s=r.s;auto& cfg=s.cfg.wind;cfg.curve.cooperate=2;
        r.warmup();require_test(s.smart.active,"trained for barrier");
        r.now+=250;auto w=sky_message(r.now,56,1,1,1,0.f,r.now);
        w.evidence={56,56,Proof::Agreement};
        if(scenario<6){unsigned mask[]={4,64,65,2,0,128};
            w.mask=mask[scenario];w.evidence={w.mask,w.mask,Proof::Agreement};}
        if(scenario==6)w.evidence.controller=32;
        if(scenario==7)w.overrides=2;
        if(scenario==8)w.gate=Gate::Loading,w.safe=false;
        if(scenario==9)w.evidence.state=Proof::Start;
        if(scenario==10)w.evidence.state=Proof::Legacy;
        if(scenario==11)w.captured=false;
        if(scenario==12)w.conflict=true;
        if(scenario==13)w.unavailable=true;
        if(scenario==14)cfg.curve.cooperate=1;
        if(scenario==15)cfg.mode=Mode::Manual;
        if(scenario==16)cfg.curve.cooperate=0;
        if(scenario==17){auto intermediate=weather_message(r.now-125,0,0);r.box.put(intermediate);}
        if(scenario==18)w.gate=Gate::Movie,w.safe=false;
        r.box.put(w);r.tick();
        require_test(!s.smart.active && !s.display.smartScaling,"Smart stops on barrier");
        if(scenario==15 || scenario==16)require_test(!s.display.yielding,"Manual and Keep scaling unchanged");
        else require_test(s.monitor.previousBypass,"native on unsafe Smart or user yield");
        cfg.mode=Mode::Adaptive;cfg.curve.cooperate=2;
        r.now+=250;r.field();r.tick();require_test(!s.smart.active,"fresh qualification after interruption");
    }
    std::cout<<"PASS 19 Smart policy and lifecycle barriers\n";
}
}
