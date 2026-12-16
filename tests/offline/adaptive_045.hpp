// Replays the cloudy 65 -> 100 catch-up from the player's session.
void adaptive_edits(){
    double classic=0,accelerated=0;
    for(unsigned mask:{32u,48u,56u})for(int pace=0;pace<=2;++pace)
    for(int direction:{-1,1})for(unsigned ms:{4u,8u,16u,33u,50u,100u}){
        WindSettings s;s.calm=direction>0?.10f:1.f;s.curve.pace=pace;
        Front f;WindDrive d;uint64_t now=4000;
        float current=adaptive_target(classify(mask),s.calm,s.curve);
        auto step=[&](){
            now+=ms;
            auto cmd=f.resolve(s,true,{now,mask,true,true,1},now);
            auto next=d.apply(f,current,cmd,ms/1000.);
            require_test(valid_factor(next) && direction*(next-current)>=-.000001f &&
                direction*(cmd.target-next)>=-.000001f,"monotone adjustment, no overshoot");
            require_test(std::abs(next-current)<=.125001f,"bounded after a delayed tick");
            current=next;
        };
        for(int j=0;j<10;++j)step();
        for(int i=0;i<18;++i){
            const auto before=s;adjust(s,direction);d.edit.observe(before,s);
            for(unsigned t=0;t<100;t+=ms)step();
        }
        const float target=adaptive_target(classify(mask),s.calm,s.curve);
        for(unsigned t=0;t<400 && current!=target;t+=ms)step();
        require_test(current==target && !d.edit.active,"held adjustment settled");
    }
    for(bool edit:{false,true}){
        WindSettings s;s.calm=.6f;Front f;WindDrive d;uint64_t t=1000;
        float p=.65f;
        for(int i=0;i<80;++i){t+=16;auto r=f.resolve(s,true,{t,48},t);d.apply(f,p,r,.016);}
        auto prev=s;s.calm=1;
        if(edit)d.edit.observe(prev,s);
        const auto start=t;
        do{t+=16;auto r=f.resolve(s,true,{t,48},t);p=d.apply(f,p,r,.016);}
        while(whole_percent(p)!=100 && t-start<10000);
        (edit?accelerated:classic)=double(t-start);
    }
    require_test(classic>=3300 && accelerated<=300,"faster direct adjustment than weather smoothing");
    std::cout<<"PASS Adaptive 65 to displayed 100 at 16 ms, weather "<<classic
             <<" ms vs direct "<<accelerated<<" ms. 108 held adjustment replays\n";
    for(unsigned mask:{0u,64u,65u,128u,16u}){
        WindSettings s;WindDrive d;Front f;
        auto r=f.resolve(s,true,{1000,32},1000);
        d.apply(f,.15f,r,.016);
        auto prev=s;s.calm=.95f;d.edit.observe(prev,s);
        r=f.resolve(s,true,{2000,mask},2000);
        auto value=d.apply(f,.15f,r,.016,false,mask==16);
        require_test(!d.edit.active && (r.bypass?value==1:value<.20f),"cancel on safety or handoff");
    }
}

void adaptive_rise(const fs::path& folder){
    g_kilroy_next=reinterpret_cast<void*>(native_value);
    for(unsigned cadence:{4u,8u,16u,33u,50u,100u}){
        State s(folder,Dispatch::Inline);WindMenu menu;WeatherMailbox box;
        s.ready=true;s.startupIssue=WindIssue::None;s.diag.minimum=Level::Critical;
        g_state=&s;select_mode(s.cfg,Mode::Adaptive);s.cfg.wind.calm=.1f;
        s.cfg.wind.curve.cooperate=0;
        native_filter();uint64_t now=10000,health=now;
        auto step=[&](float raw,unsigned mask=48u,unsigned over=1u){
            now+=cadence;
            if(!s.observation.at || now-s.observation.at>=250 || mask!=s.observation.mask || over!=s.observation.overrides)
                box.put(weather_message(now,mask,1,1,over));
            auto out=KilroyWindThunk(&raw);
            if(now>=health){sample_health(now);health=now+500;}
            tick_engine(now,box.get(),menu);
            require_test(!s.monitor.meter.mismatch && !s.degraded,"limiter is not a meter failure");
            require_test(out>=0 && out<=raw,"never amplify native input");
            return out;
        };
        for(unsigned t=0;t<15000;t+=cadence)step(5);
        require_test(std::abs(step(5)-1.04f)<.001f,"cloudy adaptive baseline");
        auto before=s.cfg.wind;
        s.cfg.wind.calm=1.f;
        s.drive.edit.observe(before,s.cfg.wind);
        for(unsigned t=0;t<1500;t+=cadence)step(5);
        require_test(step(5)==5,"full strength when stable");
        const float first=step(25);
        require_test(first>5 && first<6,"first call spike softened");
        float prev=first;
        for(unsigned t=0;t<900;t+=cadence){
            const float out=step(25,56);
            require_test(out>=prev,"no second kick or dip after peak");
            prev=out;
        }
        require_test(prev==25.f && s.rise.limited>0,"sustained input released");
        require_test(step(0)==0 && step(4)==4,"no added wind or delayed calm");
        for(unsigned t=0;t<5000;t+=cadence)step(5);
        float stronger=25;
        for(unsigned t=0;t<1000;t+=cadence){
            const auto strongOut=KilroyWindThunk(&stronger);
            if(t>650)require_test(strongOut==25,"sustained peak remains open");
            step(0);
        }
        require_test(KilroyWindThunk(&stronger)==25,"quiet caller cannot starve other calls");
        step(5,64);require_test(step(25,64)==25,"storm unfiltered");
        for(unsigned t=0;t<4000;t+=cadence)step(5);
        s.cfg.wind.curve.cooperate=2;
        step(5);require_test(step(25)==25 && s.display.yielding,"yield removes cap");
        s.cfg.wind.curve.cooperate=0;
        for(unsigned t=0;t<4000;t+=cadence)step(5);
        const auto previous=s.cfg.wind;
        s.cfg.wind.calm=.1f;s.drive.edit.observe(previous,s.cfg.wind);step(5);
        step(5,0);require_test(step(25,0)==25 && !s.drive.edit.active,"zero mask releases both");
        select_mode(s.cfg,Mode::Vanilla);step(5);require_test(step(25)==25,"Vanilla unchanged");
        select_mode(s.cfg,Mode::Manual);s.cfg.wind.manual=1;step(5);require_test(step(25)==25,"Manual unchanged");
        if(cadence==16)std::cout<<"PASS x64 dry step 5 -> 25, first "<<first<<" stable "<<prev<<", fog, keep scaling, storm, yield, Vanilla, Manual\n";
        native_filter();g_state=nullptr;
    }
    DryRise d;
    for(uint64_t t=1000;t<3000;t+=16)d.observe(t,true,true,2);
    require_test(d.limit<3,"learn baseline");
    d.observe(3250,true,false,2);
    require_test(d.limit==DryRise::open,"stale pair opens ceiling");
    d.observe(3300,true,true,5);
    d.observe(3310,true,true,5);
    d.observe(3320,true,true,5);
    d.observe(3330,true,true,std::numeric_limits<float>::infinity());
    require_test(d.limit==DryRise::open,"invalid input reset");
    EditWindow window;window.start_edit(5000);
    require_test(!window.observe(5100,true,5,5,false) && !window.observe(5400,false,1,1,false) &&
        window.observe(6000,true,25,6,true) && window.low==5 && window.high==25 &&
        window.outHigh==6 && window.clipped==1 && window.samples==2,"paired trace after edit");
    window.next(6000);require_test(!window.observe(65001,true,4,4,false) && !window.start,"trace expires");
    std::cout<<"PASS six sample cadences, stale, invalid and paired trace expiry\n";
}