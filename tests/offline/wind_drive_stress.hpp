// Included in the isolated worker process with a synthetic native callback.
// Read the returned float after the real worker + x64 filter, independent of HUD.
void wind_drive(const fs::path& folder){
    auto warm=[](Scenario& r,int setting){
        r.s.cfg.wind.curve.gustGuard=setting;
        for(int i=0;i<33;i++)r.step(Gate::Normal,1,32,0,1);
        if(setting)require_test(r.s.drive.guard.count==9 && r.s.drive.guard.baseline==1,"native dry reference");
        require_test(!r.s.display.guardActive && r.s.display.target==15,"steady dry input unchanged");
    };
    auto high=[](Scenario& r,int ticks){
        for(int i=0;i<ticks;++i)r.step(Gate::Normal,1,32,0,3);
    };
    auto actual=[](float native){return KilroyWindThunk(&native);};
    for(auto gate:{Gate::Loading,Gate::Changing}){
        Scenario r(folder);r.s.cfg.wind.calm=.10f;
        for(int i=0;i<40;i++)r.step(Gate::Normal,1);
        r.step(gate,0);
        require_test(actual(1)==1,"native during travel");
        if(gate==Gate::Loading){
            for(int i=0;i<10;++i)r.step(Gate::Service,2);
            require_test(actual(1)==1,"slow provider keeps native through loading");
        }
        auto back=gate==Gate::Loading?Gate::Normal:Gate::Recovered;
        r.step(back,1);require_test(actual(1)==1,"no backdated drop");
        r.step(back,1);r.step(back,1);
        const auto half=actual(1);
        require_test(half>.93f && half<.94f && r.s.drive.softReturns==1,"real x64 softened return");
        for(int i=0;i<68;i++)r.step(back,1);
        require_test(std::abs(actual(1)-.10f)<.0001f,"travel reaches original target");
        std::cout<<"PASS "<<gate_name(gate)<<" x64 return after 500 ms "<<half<<" final "<<actual(1)<<"\n";
    }
    for(int pace=0;pace<3;++pace){
        for(unsigned dt:{4u,8u,10u,16u,33u,42u,50u,100u}){
            Front f;WindDrive d;WindSettings cfg;cfg.curve.pace=pace;cfg.calm=.10f;
            auto step=[&](uint64_t t,unsigned mask,double seconds,float value){
                auto cmd=f.resolve(cfg,true,{t,mask},t);
                return d.apply(f,value,cmd,seconds);
            };
            step(1000,65,.016,1);
            const uint64_t wait=pace==2?1250:pace==1?500:250;
            step(1250,32,.016,1);
            const uint64_t start=1250+wait;
            float current=step(start,32,.016,1);
            require_test(current==1 && d.softReturns==1,"confirmed storm exit");
            unsigned elapsed=0;
            for(auto end:{500u,1000u,2000u}){
                while(elapsed<end){
                    auto delta=std::min(dt,end-elapsed);
                    elapsed+=delta;
                    auto next=step(start+elapsed,32,delta/1000.,current);
                    require_test(next<=current && next>=cfg.calm,"monotonic, no overshoot");
                    current=next;
                }
                const auto integrated=end==500?.09375:end/1000.-.5;
                require_test(std::abs(current-advance(1,{.1f,false},integrated,pace))<.00001,"time-based return");
                if(pace==0 && dt==16 && end==500)
                    std::cout<<"PASS storm to 10% at 500 ms, 042 curve "<<advance(1,{.1f,false},.25)<<" vs 043 "<<current<<"\n";
            }
            require_test(step(start+2016,64,.016,current)==advance(current,{1,false},.016,pace),"renewed storm remains immediate");
            require_test(step(start+2032,0,.016,current)==1,"missing data bypass");
        }
    }
    std::cout<<"PASS soft returns, 3 paces and 8 worker cadences, unimpeded storms, native bypass and target\n";
    float reference=0;
    for(int strength:{0,65,100}){
        Scenario r(folder);
        warm(r,strength);
        high(r,2);
        require_test(!r.s.display.guardActive && r.s.display.target==15,"one sample cannot cut");
        high(r,14);
        float out=actual(3.f);
        if(!strength)reference=out;
        require_test(std::abs(reference-.45f)<.0001f && (strength==0 || out<reference*.77f) &&
                     (strength==0 || out>reference*(1.f-.40f*strength/100.f)) &&
                     r.s.display.guardActive==(strength!=0) && r.s.drive.episodes==unsigned(strength!=0),
                     "sustained guard affects injected result");
        std::cout<<"PASS dry 1 to 3, calm 15%, Gust Guard "<<strength<<"% after 4s, x64 result "
                 <<out<<" vs "<<reference<<" target "<<r.s.display.target<<"%\n";
        high(r,66);
        require_test(!r.s.display.guardActive && r.s.display.target==15 && actual(3.f)>.449f &&
                     (!strength || (r.s.drive.guard.baseline==3 && r.s.drive.episodes==1)),
                     "persistent change becomes new normal");
    }
    for(unsigned i=0;i<16;i++){
        Scenario r(folder);
        warm(r,100);high(r,8);
        require_test(r.s.drive.guard.active(),"active prior to interrupt");
        const auto before=actual(1);
        switch(i){
        case 0:r.step(Gate::Normal,1,65);require_test(r.s.display.target==100 && actual(1)>before,"storm wins");break;
        case 1:r.step(Gate::Loading,0);require_test(actual(1)==1.f,"load bypass");break;
        case 2:r.step(Gate::Changing,0);require_test(actual(1)==1.f,"switch bypass");break;
        case 3:r.step(Gate::Normal,1,32,1);break;
        case 4:r.step(Gate::Normal,1,1);break;
        case 5:r.step(Gate::Normal,1,4);break;
        case 6:r.step(Gate::Normal,1,128);require_test(actual(1)==1.f,"unknown bypass");break;
        case 7:select_mode(r.s.cfg,Mode::Manual);high(r,1);break;
        case 8:r.s.cfg.wind.curve.gustGuard=0;high(r,1);break;
        case 9:r.step(Gate::Service,2);break;
        case 10:r.now+=1000;high(r,1);break;
        case 11:r.s.cfg.wind.calm=.2f;high(r,1);break;
        case 12:for(int k=0;k<2;++k)r.step(Gate::Normal,1,32,0,0);break;
        case 13:r.box.put(weather_message(r.now+10,32,0));high(r,1);break;
        case 14:r.box.put(weather_message(r.now+10,32,1,1,1));high(r,1);break;
        default:for(int k=0;k<2;++k)r.step(Gate::Normal,1,32,0,3,true);break;
        }
        require_test(!r.s.display.guardActive && !r.s.drive.guard.count,"guard reset on interruption");
    }
    {
        Scenario r(folder);
        warm(r,0);
        r.s.cfg.wind.curve.windOnly=25;
        for(int i=0;i<48;i++)r.step(Gate::Normal,1,4);
        require_test(std::abs(actual(1)-.3625f)<.0002f,"wind-only applied via thunk");
        r.step(Gate::Normal,1,68);
        require_test(r.s.display.target==100 && actual(1)>.3625f,"mixed storm unaffected");
    }
    {
        Scenario r(folder);
        warm(r,0);
        r.now+=950;r.step(Gate::Normal,1,65);
        require_test(r.s.display.target==100 && actual(1)<.251f && actual(1)>.24f,"hitch limited through thunk");
        std::cout<<"PASS storm after 1200 ms hitch x64 factor "<<actual(1)<<" requested 100%\n";
        r.now+=1900;r.step(Gate::Normal,1,32);
        require_test(actual(1)==1,"long gap bypass");
    }
    std::cout<<"PASS 16 guard interruptions, transient rejection, time limit, wind-only, mixed storm and worker hitch\n";
}
