namespace recovery052 {
// Elapsed worker times only, relative to the first trial. These are the
// observed 120 loss / return pairs from 18 December, not sensor contents.
constexpr unsigned offsets[]={
        266,500,766,1000,1250,1500,1750,2016,2250,2500,2766,3000,3250,3516,3750,4000,
        4266,4500,4750,5000,5250,5516,5750,6000,6250,6516,6766,7000,7250,7500,7766,8000,
        8250,8500,8750,9016,9266,9516,9750,10000,10250,10500,10766,11000,11282,11500,11766,12000,
        12266,12500,12766,13000,13250,13516,13766,14000,14250,14500,14766,15000,15266,15500,15750,16000,
        16250,16500,16750,17016,17250,17500,17750,18000,18266,18500,18750,19016,19250,19516,19750,20016,
        20250,20516,20750,21016,21266,21516,21750,22016,22250,22500,22766,23016,23250,23516,23750,24016,
        24250,24516,24750,25000,25250,25500,25766,26000,26266,26500,26750,27000,27266,27516,27750,28000,
        28250,28500,28750,29000,29250,29500,29750,30000,30266,30500,30766,31000,31250,31500,31750,32016,
        32266,32500,32750,33000,33250,33500,33750,34016,34250,34500,34750,35016,35250,35500,35766,36000,
        36250,36500,36766,37000,37250,37500,37750,38016,38250,38500,38750,39016,39250,39516,39766,40000,
        40250,40500,40766,41016,41250,41500,41750,42000,42266,42516,42766,43000,43266,43516,43750,44016,
        44250,44516,44750,45000,45266,45516,45750,46016,46250,46500,46750,47000,47266,47516,47766,48016,
        48266,48516,48750,49016,49250,49500,49766,50000,50250,50516,50750,51000,51250,51500,51750,52016,
        52266,52500,52766,53016,53266,53516,53766,54016,54266,54516,54766,55016,55266,55516,55766,56016,
        56266,56516,56766,57016,57266,57516,57750,58000,58250,58500,58750,59000,59266,59516,59750,60000,
};
static_assert(std::size(offsets)==240);
struct Run {
    State s;
    WindMenu menu;
    WeatherMailbox box;
    uint64_t now=1000,health=1000;
    explicit Run(const fs::path& folder):s(folder,Dispatch::Inline){
        g_state=&s;s.ready=true;s.startupIssue=WindIssue::None;s.nextFileCheck=9999999;
        select_mode(s.cfg,Mode::Adaptive);s.cfg.wind.calm=.10f;s.cfg.wind.curve.cooperate=0;
        s.diag.minimum=Level::Critical;g_kilroy_factor.store(1.f);g_kilroy_rise_limit.store(DryRise::open);
    }
    ~Run(){g_state=nullptr;}
    void tick(bool calls=true,bool visible=true){
        if(now>=health){
            health=now+500;
            if(calls){g_kilroy_sample.store(sample_pair(2.f,2.f*g_kilroy_factor.load()));++g_kilroy_hits;}
            sample_health(now);
            monitor_calls(s,select_weather(box.get(),s.cfg.wind,now,true),now,visible);
        }
        tick_engine(now,box.get(),menu,visible,visible);
    }
    void field(unsigned mask=56,Proof proof=Proof::Agreement,unsigned ctl=56){
        auto msg=sky_message(now,mask,1,1,1,.5f,now);
        msg.evidence={mask,ctl,proof};box.put(msg);
    }
    void warmup(){for(int i=0;i<60;i++){now+=250;field();tick();}}
};
void run(const fs::path& folder){
    for(int pass=0;pass<2;++pass){
        Run r(folder);auto& s=r.s;r.warmup();
        require_test(s.display.actual==24,"10% Calm in fog");
        if(pass)g_kilroy_factor.store(1.f); // test an in-progress return
        const auto origin=r.now;
        size_t i=0;unsigned bypass=0,highest=0;
        while(i<std::size(offsets)){
            const auto next=origin+offsets[i];
            r.now=std::min(next,r.now+16);
            if(r.now==next){
                if(i%2)r.field();else r.field(0,Proof::Brief);
                ++i;
            }
            r.tick();bypass+=s.monitor.previousBypass;highest=std::max(highest,unsigned(s.display.actual));
        }
        require_test(!bypass && !s.monitor.cards && s.watch.shortPolls==120 && s.display.actual==24,
                     "recorded intermittent timings stay covered");
        if(!pass)require_test(highest==24,"no jump to native");
        for(int p=0;p<120;p++){
            r.now+=250;r.field(0,p?Proof::Confirmed:Proof::Brief);r.tick();
            require_test(!s.monitor.previousBypass && s.display.actual==24,"long gap with verified controller");
        }
        require_test(s.watch.confirmedPolls==119 && !s.dirty,"continuous controller");
        r.now+=301;r.tick();
        require_test(s.monitor.previousBypass && s.display.actual==100,"expired controller proof");
        for(int p=0;p<40;p++){r.now+=250;r.field(0,Proof::NoMask,0);r.tick();}
        require_test(s.monitor.cards==1 && s.monitor.previousBypass,"one notice for a real outage");
        const auto report=capture_report();
        require_test(report.text.find("last_field_block: controller_field_absent")!=std::string::npos &&
                     report.json.find("\"confirmed_override_polls\": \"119\"")!=std::string::npos,"source evidence");
        for(int p=0;p<1200;p++){r.now+=16;if(!(p%16))r.field();r.tick();}
        require_test(s.watch.measuredMs && s.watch.measuredMs<8000 && s.display.actual==24 &&
                     s.monitor.cards==1 && !s.monitor.current,"faster verified Classic return");
        std::cout<<"PASS 120 recorded timings, max "<<highest<<"%, no bypass; 30s live controller; outage to target "
                 <<s.watch.settledMs<<" ms, measured "<<s.watch.measuredMs<<" ms\n";
    }
    {
        Run r(folder);auto& s=r.s;s.startupIssue=WindIssue::Missing;s.ready=false;
        HudDemand demand;unsigned init=0,fault=0;
        for(int i=0;i<480;++i){
            r.now+=250;r.tick(false);
            auto d=demand.choose(r.now,true,false,s.monitor.banner(r.now,false),!s.monitor.bootFault,false,false);
            init+=d==HudRequest::Initialize;fault+=d==HudRequest::Fault;
        }
        require_test(!init && fault==26 && s.monitor.cards==1,"one startup fault, no initializing");
    }
    {
        Run r(folder);auto& s=r.s;
        s.files.reader=Presence::Missing;
        for(int i=0;i<200;++i){r.now+=250;r.tick();}
        require_test(s.monitor.cards==1 && s.monitor.bootFault,"missing adaptive reader on startup");
    }
    {
        Run r(folder);auto& s=r.s;r.warmup();
        for(int p=0;p<240;++p){
            r.now+=250;if(!p){auto w=weather_message(r.now,0,0);w.gate=Gate::Loading;r.box.put(w);}
            r.tick(false);
            require_test(!s.monitor.cards && !s.monitor.current && s.monitor.previousBypass &&
                suppress_overlay(r.box.get(),r.now,s.monitor),"stalled load is quiet, still native");
        }
        require_test(s.watch.journeys==1,"single loading barrier");
        r.warmup();
        require_test(!s.watch.loading && s.watch.travelMs==60000 && !s.monitor.cards,"real field ends travel");
        for(int i=0;i<200;++i){r.now+=250;r.field();r.tick(false);}
        require_test(s.monitor.cards==1 && s.display.issue==WindIssue::Stalled,"stopped wind one warning");
        r.warmup();
        require_test(!s.monitor.calls.stalled && !s.monitor.current && s.monitor.cards==1,"quiet wind recovery");
    }
    {
        Run r(folder);auto& s=r.s;r.warmup();
        for(int i=0;i<12;++i){
            for(int j=0;j<36;++j){r.now+=250;r.field(0,Proof::NoMask,0);r.tick();}
            for(int j=0;j<6;++j){r.now+=250;r.field();r.tick();}
        }
        require_test(s.monitor.cards==1,"oscillating weather fault does not spam");
        r.warmup();r.warmup();
        for(int j=0;j<36;++j){r.now+=250;r.field(0,Proof::NoMask,0);r.tick();}
        require_test(s.monitor.cards==2,"verified healthy interval rearms alert");
    }
    std::cout<<"PASS 052 startup errors, 60s frozen load, lost wind, intermittent alert suppression and rearm\n";
}
}
