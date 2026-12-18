namespace adaptive_recovery {
void run(const fs::path& folder){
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
