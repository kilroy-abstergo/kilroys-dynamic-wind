// Included by worker.cpp. Exercise the real menu callbacks, file revision
// checks, weather mailbox and writer without starting the game or the HUD.
namespace mixed_session {
CrimsonModRegistration registration{};
CrimsonModDiscardChangesFn discard=nullptr;
int enabled=1;
CrimsonModMenuApiV1 host(){
    CrimsonModMenuApiV1 api{};api.struct_size=sizeof(api);
    api.register_mod=[](const CrimsonModRegistration* r){registration=*r;return 1;};
    api.unregister_mod=[](const char*){return 1;};
    api.is_mod_enabled=[](const char*){return enabled;};
    api.set_discard_callback=[](const char*,CrimsonModDiscardChangesFn fn,void*){discard=fn;return 1;};
    return api;
}
void edit(const char* name,int n){
    CrimsonSettingValue v{};v.type=CRIMSON_VALUE_INT;v.int_val=n;
    registration.on_setting_changed("Wind",name,&v,registration.user_data);
}
void save(){registration.on_save_config(nullptr,0,registration.user_data);}
void file(const fs::path& path,const char* text){
    std::ofstream out(path,std::ios::binary|std::ios::trunc);out<<text;out.close();
    require_test(out.good(),"create mixed fixture");
}

void input(){
    const auto bindings=default_bindings();
    KeyLatches keys{};HeldKeys held{},physical{};
    auto step=[&](uint64_t now,unsigned mods=0,unsigned pads=0,bool allowed=true){
        return sample_actions(bindings,keys,held,physical,mods,pads,allowed,now);
    };
    auto quiet=[](const Actions& v){return std::none_of(v.begin(),v.end(),[](bool b){return b;});};
    physical[VK_F8]=true;
    require_test(step(100)[More] && quiet(step(200)),"begin repeat");
    physical[VK_F7]=true;
    require_test(quiet(step(300)) && quiet(step(450)) && quiet(step(650)),"opposing repeats cancelled");
    physical[VK_F8]=false;
    require_test(quiet(step(750)) && quiet(step(1200)),"no surprise change after overlap");
    physical={};step(1210);
    physical[VK_F7]=true;
    require_test(step(1220)[Less] && step(1570)[Less],"release re-arms ordinary repeats");
    require_test(quiet(step(1580,0,1u<<More)) && quiet(step(1680)),"pad vs keyboard collision");
    physical={};step(1690);
    physical[VK_F10]=true;
    require_test(step(1700,Control)[Toggle] && quiet(step(1710)) && quiet(step(1720,Shift)),
                 "modifier release cannot open or cycle");
    physical={};step(1730);
    physical[VK_F10]=true;
    require_test(quiet(step(1740,0,1u<<Defaults,false)) && quiet(step(1750)),
        "focus loss or open menu rejects controller and latches keyboard until release");
    physical={};step(1760);physical[VK_F10]=true;
    require_test(step(1770)[Panel] && quiet(step(3000)),"distinct panel press after focus recovery");
    physical={};step(3010);
    physical[VK_F9]=true;
    require_test(!bindings[Reload].key && quiet(step(3020)) && quiet(step(5000)),"retired key always idle");
    int f9Reads=0;
    sample_primaries(bindings,[&](int key){if(key==VK_F9)++f9Reads;return false;});
    require_test(f9Reads==0,"do not even poll the retired key");
    for(unsigned bits=0;bits<(1u<<ActionCount);++bits){
        physical={};step(5100+bits*3);
        const auto buttons=step(5101+bits*3,0,bits);
        if((bits&(bits-1))!=0)require_test(quiet(buttons),"ambiguous controller actions cancelled as one batch");
        else for(unsigned j=0;j<ActionCount;++j)
            require_test(buttons[j]==bool(bits&(1u<<j)),"single controller action preserved");
        physical[VK_F10]=true;
        auto result=step(5102+bits*3,Control|Shift,bits);
        if((bits&~(1u<<Defaults))!=0)require_test(quiet(result),"simultaneous controller input cannot reset wind");
        else require_test(result[Defaults],"single reset chord works");
    }
    physical={};step(6000);
    physical[VK_F8]=true;physical[VK_F10]=true;
    require_test(quiet(step(6010)) && quiet(step(6700)),"panel and change cannot start a delayed repeat");
    physical[VK_F10]=false;
    require_test(quiet(step(7300)),"cancelled repeat needs fresh press");
    physical={};step(7310);physical[VK_F8]=true;
    require_test(step(7320)[More],"release re-arms after ambiguous chord");
    std::cout<<"PASS overlapping repeats, controller collisions, modifiers and focus changes\n";
}
void controls(State& s,WindMenu& menu){
    file(s.ini,"[Atmosphere]\nSchema=2\nMode=Auto\n[Wind]\nMultiplier=.3\n[Other]\nKeep=yes\n");
    require_test(load_config(100) && !consume_menu(menu,100),"mixed boot");
    edit("ManualWind",65);save();
    const bool applied=consume_menu(menu,110);
    require_test(applied && reload_profile(menu,110,applied) && !s.dirty &&
        read_settings(s.ini).wind.manual==.65f && s.cfg.wind.manual==.65f,"F5 save beats immediate reload");
    edit("ManualWind",12);
    require_test(reload_profile(menu,111,false),"reload with draft");
    save();
    require_test(!consume_menu(menu,112) && s.cfg.wind.manual==.65f,"stale draft discarded");
    auto h=CreateFileW(s.ini.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    require_test(h!=INVALID_HANDLE_VALUE,"lock mixed fixture");
    edit("CalmWind",20);save();
    require_test(consume_menu(menu,200),"committed calm");
    tick_engine(250,weather_message(250,32,1),menu);
    require_test(s.providerSeen && s.display.target==20,"Auto promoted before fault");
    require_test(service_save(400,false) && s.saveAt==1400,"busy INI");
    tick_engine(500,weather_message(500,0,2),menu);
    require_test(s.display.actual==100 && s.notice==ProfileNotice::Retry,"reader lost during save");
    edit("CalmWind",11);save();
    require_test(consume_menu(menu,600) && s.saveAt==1400,"latest accepted save keeps retry deadline");
    edit("CalmWind",95);
    require_test(discard(nullptr,0,registration.user_data) && !consume_menu(menu,650),"discard later draft");
    enabled=0;s.menuEnabled=menu.enabled(900);
    tick_engine(900,weather_message(900,32,1),menu);
    require_test(s.display.actual==100 && s.display.issue==WindIssue::Disabled,"disabled while locked");
    CloseHandle(h);
    service_save(1400,true);
    require_test(!s.dirty && read_settings(s.ini).wind.calm==.11f,"retry can save during hold");
    enabled=1;s.menuEnabled=menu.enabled(1600);
    tick_engine(1600,weather_message(1600,32,1),menu);
    require_test(s.display.target==11 && s.display.actual==100,"ease back to last committed calm");
    file(s.ini,"[Wind]\nMultiplier=.55\n[Other]\nKeep=external\n");
    edit("CalmWind",22);save();
    require_test(consume_menu(menu,1610) && !reload_profile(menu,1610,true) &&
                 s.notice==ProfileNotice::Conflict,"external edit wins disk lock");
    edit("CalmWind",33);save();
    require_test(consume_menu(menu,1620) && !reload_profile(menu,1620,true) &&
                 s.cfg.wind.calm==.33f && s.dirty,"new commit cannot confirm old conflict");
    require_test(reload_profile(menu,1630,false) && s.cfg.wind.manual==.55f && !s.dirty,
        "separate reload accepts verified file");
    consume_menu(menu,1640);
    for(unsigned t=2000;t<=12000;t+=100){
        if(s.cfg.wind.manual<1){adjust(s.cfg.wind,1);queue_save(t);}
        service_save(t,true);
        if(t==3900)require_test(s.dirty && read_settings(s.ini).wind.manual==.55f,"no early checkpoint");
        if(t>=4000)require_test(!s.dirty,"held end stop cannot prevent checkpoint");
    }
    require_test(read_settings(s.ini).wind.manual==1,"held slider persisted");
    for(unsigned i=0;i<60;i++){
        const auto t=12500+i*100;
        edit("ManualWind",int(i+1));save();
        require_test(consume_menu(menu,t),"continuous menu changes");
        service_save(t,false);
        if(i==20 || i==41)require_test(!s.dirty && whole_percent(read_settings(s.ini).wind.manual)==int(i+1),
            "rapid edits bounded by deadline");
    }
    service_save(18700,false);
    require_test(!s.dirty && read_settings(s.ini).wind.manual==.60f &&
        read_report(s.ini).find("Keep=external")!=std::string::npos,"last change persisted and extra keys preserved");
    std::cout<<"PASS F5 and optional reload ordering, reader loss, locked profile, disable, discard, conflict, held and continuous edits\n";
}

struct DelayedWriter {
    ReportProgress status=ReportProgress::Idle;
    int calls=0;
    bool accept=true;
    ReportPair latest;
    ReportProgress poll(){
        auto value=status;
        if(value!=ReportProgress::Busy)status=ReportProgress::Idle;
        return value;
    }
    bool submit(ReportPair pair){
        ++calls;
        if(!accept)return false;
        latest=std::move(pair);status=ReportProgress::Busy;return true;
    }
};
void overlapping(State& s,WindMenu& menu){
    s.diag.minimum=Level::Critical;
    auto& cfg=s.cfg;
    uint64_t now=(uint64_t(1)<<32)-50000;
    DelayedWriter blocked;
    WeatherMailbox messages;
    unsigned bypass=0,live=0,settling=0,heldPauses=0;
    uint64_t lastPause=0;
    s.reportPending=true;
    service_reports(s,blocked,now);
    auto initial=blocked.latest.text;
    const unsigned masks[]={32,1,16,2,8,64,65,0,128,4,9,17};
    for(int i=0;i<250000;++i){
        now+=i%1093==0?1700:16;
        if(i%16==0){
            const auto n=i/16;
            auto frame=weather_message(now,masks[n%12],n%23==0?0:n%19==0?2:1,1,n%13==0?2:0);
            // A missing service cannot confirm that the player resumed after a pause.
            if(n%23==0)lastPause=now;
            else if(n%19!=0)lastPause=0;
            messages.put(frame);
            messages.put(weather_message(now-1,32,1));
        }
        if(i%119==0)select_mode(cfg,Mode((i/119)%4));
        cfg.wind.curve.pace=(i/203)%3;cfg.wind.curve.cooperate=(i/257)%2;
        s.menuEnabled=(i%421)>8;
        if(i%59==0)compare_native(cfg,s.providerSeen);
        const auto w=messages.get();
        tick_engine(now,w,menu);
        service_reports(s,blocked,now);
        KilroyWindV1 value{};
        require_test(feed.read(&value,sizeof(value),now) && valid_factor(value.applied) && valid_factor(value.target)
            && value.mode==unsigned(s.display.mode) && whole_percent(value.target)==s.display.target &&
            whole_percent(value.applied)==s.display.actual,"worker vs public snapshot consistency");
        const bool paused=lastPause && now-lastPause<=1500;
        if(paused && w.unavailable && s.menuEnabled && cfg.wind.mode==Mode::Serenity)++heldPauses;
        const bool native=paused || !s.menuEnabled || cfg.wind.mode==Mode::Vanilla ||
            (fresh(w,now) && !w.safe) ||
            (cfg.wind.mode==Mode::Adaptive && (!fresh(w,now) || !w.mask || w.mask>127)) ||
            (cfg.wind.curve.cooperate && fresh(w,now) && w.hasController && w.overrides>0);
        require_test(native==bool(value.flags&KDW_BYPASS) &&
            (!native || (value.applied==1 && value.target==1)),"immediate bypass through mixed faults");
        if(native)++bypass;else ++live;
        if(value.flags&KDW_SETTLING)++settling;
    }
    require_test(heldPauses>0,"paused Serenity followed by service loss was exercised");
    require_test(bypass>1000 && live>1000 && settling>1000 && blocked.calls==1 &&
        blocked.latest.text==initial && s.reportPending,"bounded reporting under load");
    blocked.status=ReportProgress::Saved;
    s.menuEnabled=true;
    select_mode(cfg,Mode::Manual);cfg.wind.manual=.70f;
    tick_engine(now+1,weather_message(now+1,32,1),menu);
    service_reports(s,blocked,now+1);
    require_test(blocked.calls==2 && blocked.latest.text.find("manual_percent: 70\n")!=std::string::npos,
                 "deliver newest update after blocked write");
    blocked.status=ReportProgress::Failed;service_reports(s,blocked,now+2);
    service_reports(s,blocked,now+10001);
    require_test(s.reportPending && blocked.calls==2,"report failure waits");
    blocked.accept=false;service_reports(s,blocked,now+10002);
    require_test(s.reportPending && blocked.calls==3 && s.reportRetryAt==now+20002,"queue rejection retry");
    now+=20002;
    const auto txt=s.dir/L"KilroyDynamicWind-report.txt",json=s.dir/L"KilroyDynamicWind-report.json";
    file(txt,"locked");file(json,"old");
    auto h=CreateFileW(txt.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    require_test(h!=INVALID_HANDLE_VALUE,"hold one report");
    const auto pump=[&](uint64_t t){
        service_reports(s,s.reportWriter,t);
        require_test(!s.reportPending,"async submission accepted");
        // Poll completions at one synthetic time to avoid independent periodic triggers.
        const auto end=GetTickCount64()+5000;
        for(;;){
            auto result=s.reportWriter.poll();
            if(result!=ReportProgress::Busy){
                require_test(result!=ReportProgress::Idle,"submitted callback produced a result");
                complete_report(s,result==ReportProgress::Saved,t);
                return;
            }
            require_test(GetTickCount64()<end,"report callback timeout");Sleep(1);
        }
    };
    pump(now);
    require_test(s.reportPending && read_report(txt)=="locked" && read_report(json)!="old","independent report promotion");
    CloseHandle(h);
    pump(now+10000);
    require_test(!s.reportPending && !s.reportRetryAt && read_report(txt).find("manual_percent: 70\n")!=std::string::npos &&
        read_report(json).find("\"report_sequence\": \""+std::to_string(s.reportSequence)+"\"")!=std::string::npos,
        "asynchronous report retry");
    std::cout<<"PASS 250000 mixed worker ticks under blocked reports, "<<live<<" active, "<<bypass
             <<" native, "<<settling<<" settling. Real async locked-report retry passed\n";
}
void run(const fs::path& folder){
    State session(folder,Dispatch::Inline);
    WindMenu menu;
    g_state=&session;session.ready=true;session.startupIssue=WindIssue::None;
    require_test(menu.attach(host()),"mixed host");
    input();
    controls(session,menu);
    overlapping(session,menu);
    g_state=nullptr;
}
}
