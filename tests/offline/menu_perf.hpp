// Optional --perf profile. Uses fixed synthetic times and no live menu, input or game.
namespace menu_perf {
struct Counters { Metrics process; DWORD handles; };
Counters counters(){
    DWORD n=0;
    require_test(GetProcessHandleCount(GetCurrentProcess(),&n)!=FALSE,"process handle count");
    return {metrics(),n};
}
void redraw_checks(){
    WindDisplay a;
    a.field={FieldStatus::Live,32,Weather::Sunny};
    for(const auto mode:{Mode::Manual,Mode::Serenity,Mode::Vanilla}){
        a.mode=mode;
        auto changed=a;
        changed.field={FieldStatus::Live,1,Weather::Rain};
        require_test(same_hud_content(a,changed) && !(a==changed),"invisible field change retained for diagnostics");
        changed.field.status=FieldStatus::Paused;
        require_test(!same_hud_content(a,changed),"pause must repaint");
        changed=a;changed.field.mask=17;changed.actual++;
        require_test(!same_hud_content(a,changed),"visible number must repaint");
        changed=a;changed.field.mask=17;changed.notice=ProfileNotice::Conflict;
        require_test(!same_hud_content(a,changed),"notice must repaint");
    }
    a.mode=Mode::Adaptive;
    a.field={FieldStatus::Live,65,Weather::Storm};
    auto b=a;
    b.field.mask=64;
    require_test(same_hud_content(a,b) && !(a==b),"equivalent storm masks share pixels");
    b.field.kind=Weather::Rain;
    require_test(!same_hud_content(a,b),"new weather artwork");
    b=a;b.transition=true;
    require_test(!same_hud_content(a,b),"transition text must repaint");
    a.field={FieldStatus::Live,0,Weather::Unknown};
    b=a;b.field.mask=128;
    require_test(!same_hud_content(a,b),"unknown flags and zero masks have separate hints");
}
void run(const fs::path& folder){
    State s(folder,Dispatch::Inline);g_state=&s;
    s.ready=true;s.startupIssue=WindIssue::None;s.diag.minimum=Level::Critical;
    s.nextFileCheck=UINT64_MAX;
    WindMenu menu;
    mixed_session::enabled=1;
    require_test(menu.attach(mixed_session::host()),"performance menu");
    select_mode(s.cfg,Mode::Manual);
    s.cfg.wind.manual=.15f;
    s.cfg.pads[Panel]="Back,RightShoulder";
    require_test(!menu.sync(s.cfg,s.providerSeen),"performance initial sync");
    LARGE_INTEGER frequency{};
    require_test(QueryPerformanceFrequency(&frequency)!=FALSE,"profile timer");
    uint64_t now=10000;
    constexpr int samples=1000000;
    for(int mode=0;mode<3;++mode){
        const bool full=mode!=0,active=mode==2;
        unsigned edits=0;
        int expected=15;
        auto exercise=[&](int count){
            for(int n=0;n<count;++n,now+=16){
                const bool change=active && n%128==0;
                if(change){
                    expected=expected==15?72:15;
                    mixed_session::edit("ManualWind",expected);
                    mixed_session::save();
                    ++edits;
                }
                require_test(menu.sync(s.cfg,s.providerSeen)==change && !menu.shortcuts_changed(),"no ghost changes");
                if(full){
                    const auto frame=weather_message(now,active && (n&1024)?1u:32u,1);
                    tick_engine(now,frame,menu);
                    require_test(s.display.target==expected && whole_percent(s.cfg.wind.manual)==expected,
                        "menu and worker agree");
                    s.hud.presentation(s.display,false);
                    s.hud.tick(nullptr,now);
                    menu.refresh(now);
                }
            }
        };
        exercise(32768);
        edits=0;
        const auto before=counters();
        LARGE_INTEGER begin{},end{};
        QueryPerformanceCounter(&begin);
        exercise(samples);
        QueryPerformanceCounter(&end);
        const auto after=counters();
        require_test(edits==(active?7813u:0u),"expected accepted changes");
        require_test(s.cfg.pads[Panel]=="Back,RightShoulder","preserved controls");
        std::cout<<"PROFILE "<<(active?"active":full?"idle":"menu")<<" ticks="<<samples<<" edits="<<edits
                 <<" CPU_ms="<<(after.process.cpu-before.process.cpu)/10000.0
                 <<" ns_per_tick="<<double(end.QuadPart-begin.QuadPart)/double(frequency.QuadPart)*(1e9/samples)
                 <<" private="<<before.process.bytes<<"/"<<after.process.bytes
                 <<" handles="<<before.handles<<"/"<<after.handles<<"\n";
    }
    g_state=nullptr;
}
}
