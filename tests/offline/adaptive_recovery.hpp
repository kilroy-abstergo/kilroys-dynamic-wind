namespace adaptive_recovery {
void run(const fs::path& folder){
    {
        const auto now=GetTickCount64();
        KilroyPublishWorldV6(17,1,1,0,.7f,now-100,Gate::Normal,17,17,Proof::Primary,.25f);
        require_test(mailbox().get().precip==.25f,"V6 direct rain sample");
        KilroyPublishWorldV6(17,1,1,0,.7f,now-90,Gate::Normal,17,16,Proof::Primary,.5f);
        require_test(mailbox().get().precip<0,"reject inconsistent precipitation");
        KilroyPublishWorldV6(17,1,1,1,.7f,now-80,Gate::Normal,17,17,Proof::NotDry,.5f);
        require_test(mailbox().get().precip<0,"respect wet override");
        KilroyPublishWorldV5(17,1,1,0,.7f,now-70,Gate::Normal,17,17,Proof::Primary);
        require_test(mailbox().get().precip<0,"legacy field fallback");
        AdaptiveHistory history;WindDisplay view{};
        view.operational=true;view.mode=Mode::Adaptive;
        history.observe(view,ReaderState::NoSnapshot,true);
        require_test(history.gaps==0,"startup is not a field loss");
        history.observe(view,ReaderState::Live,false);
        history.observe(view,ReaderState::NoSnapshot,true);
        history.observe(view,ReaderState::Live,false);
        require_test(history.gaps==1 && history.returns==1,"real field loss counted");
    }
    for(unsigned scenario:{0u,1u,2u,3u}){
        State replay(folder,Dispatch::Inline);g_state=&replay;
        WindMenu panel;WeatherMailbox feedBox;
        replay.ready=true;replay.startupIssue=WindIssue::None;
        replay.nextFileCheck=999999;
        select_mode(replay.cfg,Mode::Adaptive);
        replay.cfg.wind.calm=.10f;replay.cfg.wind.curve.cooperate=2;
        const bool travel=scenario<3;
        const unsigned mask=scenario==0?32:scenario==1?56:52;
        int first=-1,settled=-1;
        for(int t=-20000;t<=6500;t+=10){
            const uint64_t stamp=40000+t;
            const bool loading=travel && t>=-8500 && t<0;
            if(t%250==0 && (travel || t<=-1000 || t>=0)){
                unsigned flags=t<0?48:mask;
                auto raw=sky_message(stamp,flags,1,1,1,.4f,stamp);
                raw.evidence={flags,flags,t==0?Proof::Start:t==250?Proof::Training:Proof::Agreement};
                if(loading){raw=weather_message(stamp,0,0);raw.gate=Gate::Loading;}
                feedBox.put(raw);
            }
            tick_engine(stamp,feedBox.get(),panel);
            if(loading)require_test(replay.display.actual==100,"native throughout load");
            if(t>=0 && replay.display.target<100){
                if(first<0)first=t;
                if(settled<0 && replay.display.actual==replay.display.target)settled=t;
            }
        }
        std::cout<<"Replay "<<scenario<<" target_ms="<<first<<" display_settled_ms="<<settled<<"\n";
        require_test(first==1000 && settled>=3000 && settled<=5000,"verified Classic recovery timing");
        require_test(replay.smart.loadReturns==unsigned(travel) && replay.smart.gapReturns==unsigned(!travel),"recovery source");
    }
    State s(folder,Dispatch::Inline);g_state=&s;
    WindMenu menu;
    s.ready=true;s.startupIssue=WindIssue::None;
    s.nextFileCheck=999999;
    select_mode(s.cfg,Mode::Adaptive);
    auto& wind=s.cfg.wind;
    wind.curve.cooperate=2;
    WeatherMailbox box;
    uint64_t now=500;
    auto poll=[&](unsigned mask,unsigned overrides=0,Gate gate=Gate::Normal){
        now+=250;
        auto msg=sky_message(now,mask,1,1,overrides,.3f,now);
        msg.gate=gate;
        box.put(msg);
        tick_engine(now,box.get(),menu);
    };
    auto reason=[&](const char* code){
        const auto r=capture_report();
        require_test(r.text.find(std::string("adaptive_reason: ")+code+"\n")!=std::string::npos &&
            r.json.find(std::string("\"adaptive_reason\": \"")+code+"\"")!=std::string::npos,code);
    };
    wind.calm=1;wind.curve.followClouds=1;
    for(int i=0;i<8;++i)poll(32);
    reason("calm_100");
    require_test(wind_detail_line(s.display).find(L"Calm is 100%")!=std::wstring::npos &&
        menu_status(s.display,s.reader).find("Calm is 100%")!=std::string::npos,"explain Calm over tracking");
    poll(2);poll(2);reason("weather_response_100");
    poll(4);poll(4);reason("wind_only_100");
    poll(65);reason("storm");
    wind.calm=.15f;wind.curve.followClouds=0;
    poll(32);reason("storm_exit_check");
    for(int i=0;i<60;++i)poll(32);
    require_test(s.display.actual==15 && s.display.target==15,"return after storm");
    reason("tracking");
    poll(4);poll(4);reason("wind_only_100");
    poll(2);poll(2);reason("weather_response_100");
    poll(32,1);reason("override_active");
    poll(32);reason("checking_override_exit");
    poll(32);poll(32);
    require_test(!s.display.yielding && s.display.target==15,"smart handoff");
    poll(0);reason("zero_mask");
    poll(128);reason("unknown_mask");
    require_test(s.display.actual==100 && s.monitor.previousBypass,"invalid field must stay native");
    poll(32);reason("returning_to_target");
    for(int n=0;n<64;++n)poll(32);
    require_test(s.display.actual==15 && s.adaptiveHistory.gaps==1 && s.adaptiveHistory.returns==1 &&
        capture_report().text.find("adaptive_last_gap: unknown_mask")!=std::string::npos,"remember recovered gap");
    now+=1501;tick_engine(now,box.get(),menu);reason("stale");
    require_test(s.monitor.previousBypass,"no reuse of expired data");
    poll(32);poll(32);poll(32);
    require_test(s.adaptiveHistory.returns==2,"fresh data after silence");
    wind.calm=.999f;poll(32);reason("rounded_target");
    wind.calm=.15f;
    for(int i=0;i<100;++i)poll(32);
    poll(32,0,Gate::ProviderField);
    s.reportPending=false;
    for(int i=0;i<240;++i){
        auto prev=box.get();
        poll(32,0,i%2?Gate::ProviderField:Gate::Normal);
        require_test(same_weather_stream(prev,box.get()) && !s.monitor.previousBypass &&
            s.display.actual==15 && s.display.target==15,"stable stream on alternating sources");
    }
    require_test(!s.reportPending && s.fieldRecoveries==121,"no source-change write loop");
    auto prior=box.get();
    poll(16);require_test(!same_weather_stream(prior,box.get()),"different mask");
    poll(32,0,Gate::ProviderField);prior=box.get();
    poll(32,1);require_test(!same_weather_stream(prior,box.get()),"override boundary");
    poll(32);poll(32);poll(32);
    prior=box.get();
    box.put(weather_message(now+100,0,0));
    poll(32,0,Gate::ProviderField);
    require_test(!same_weather_stream(prior,box.get()),"collapsed pause prevents continuity");
    prior=box.get();
    now+=501;poll(32);
    require_test(!same_weather_stream(prior,box.get()),"late source change cannot bridge a gap");
    poll(0);select_mode(s.cfg,Mode::Manual);poll(32);reason("not_adaptive");
    require_test(!s.adaptiveHistory.waiting && !s.dirty,"no preference changes");
    std::cout<<"PASS Adaptive full targets, stale/unknown masks, weather recovery, handoff and source continuity\n";
}
}
