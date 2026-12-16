// Included by worker.cpp. Use real background dispatch, a timer-controlled
// checkpoint and deterministic gates instead of scheduling by wall-clock luck.
namespace disk_fixture {
ProfileUpdate complete(State& s,WindMenu& menu,uint64_t now){
    require_test(s.profile.busy(),"expected queued profile operation");
    const auto end=GetTickCount64()+6000;
    for(;;){
        auto change=poll_profile(s,menu,now);
        if(!s.profile.busy())return change;
        require_test(GetTickCount64()<end,"profile completion timeout");
        Sleep(1);
    }
}
void run(const fs::path& folder){
    using mixed_session::file;
    using mixed_session::edit;
    using mixed_session::save;
    entered=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    release=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    require_test(entered && release,"disk fixture events");
    State s(folder);g_state=&s;s.ready=true;s.startupIssue=WindIssue::None;
    s.diag.enable_async();
    WindMenu menu;
    require_test(menu.attach(mixed_session::host()),"disk fixture menu");
    file(s.ini,"[Atmosphere]\nSchema=2\nMode=Adaptive\nCalm=.15\n[Wind]\nMultiplier=.30\n");
    uint64_t now=10000;
    require_test(load_config(now) && !consume_menu(menu,now),"disk fixture boot");
    s.diag.minimum=Level::Critical;
    s.nextFileCheck=UINT64_MAX;
    auto step=[&](unsigned status=1){
        now+=16;
        tick_engine(now,weather_message(now,32,status),menu);
    };
    for(int i=0;i<800;++i)step();
    require_test(s.display.actual==15,"Adaptive settled");
    edit("ManualWind",45);save();
    require_test(consume_menu(menu,now),"first async change");
    arm(Fault::Flush);
    now+=200;
    service_save(now,false);wait();
    const auto first=now;
    require_test(s.profile.busy() && s.dirty,"stalled flush remains unacknowledged");
    step(2);
    require_test(s.display.actual==100 && g_kilroy_factor.load()==1,"reader lost during flush");
    for(int i=0;i<800;++i)step();
    s.menuEnabled=false;step();
    require_test(s.display.actual==100 && s.display.issue==WindIssue::Disabled,"disable during flush");
    s.menuEnabled=true;
    require_test(poll_profile(s,menu,now).show && s.notice==ProfileNotice::Saving &&
                 capture_report().text.find("settings_status: saving")!=std::string::npos,"slow save visible");
    // Rapid commits during a stalled real write must not form a backlog.
    for(int i=0;i<4096;++i){
        edit("ManualWind",1+i%97);save();
        require_test(consume_menu(menu,now),"inflight menu changes");
        step(i%5==0?2:1);
        if(i%5==0)require_test(s.display.actual==100,"loss immediately bypasses while writing");
        service_save(now,false);
        require_test(s.profile.busy() && s.dirty && !s.saveAttempts,"bounded profile channel");
    }
    require_test(now-first>2000 && read_settings(s.ini).wind.manual==.30f,"blocked write never replaced early");
    edit("ManualWind",88);save();
    require_test(consume_menu(menu,now),"final in-flight edit");
    reload_profile(menu,now,true);
    resume();
    complete(s,menu,now);
    require_test(s.dirty && s.cfg.wind.manual==.88f && read_settings(s.ini).wind.manual==.45f,
                 "old success cannot acknowledge new settings");
    service_save(now,true);
    complete(s,menu,now);
    require_test(!s.dirty && s.notice==ProfileNotice::None && read_settings(s.ini).wind.manual==.88f,
                 "newest save uses new disk revision");

    // A newer editor wins disk even if Reload and many edits arrive while the
    // previous checkpoint is blocked between staging and its final check.
    edit("ManualWind",55);save();consume_menu(menu,now);
    arm(Fault::Flush);
    reload_profile(menu,now,true);wait();
    file(s.ini,"[Wind]\nMultiplier=.73\n[Unknown]\nKeep=external\n");
    edit("ManualWind",75);save();consume_menu(menu,now);
    reload_profile(menu,now,true);reload_profile(menu,now,false);
    resume();complete(s,menu,now);
    require_test(s.notice==ProfileNotice::Conflict && s.dirty && s.cfg.wind.manual==.75f &&
        read_settings(s.ini).wind.manual==.73f,"late external edit survives repeated Reload");
    require_test(!reload_profile(menu,now,true) && !s.profile.busy() && s.dirty,
                 "unseen conflict cannot be accepted in the same frame");
    reload_profile(menu,now,false);
    require_test(complete(s,menu,now).reset && !s.dirty && s.cfg.wind.manual==.73f,
                 "explicit conflict reload adopts external file");
    consume_menu(menu,now);

    // Stale reads must not overwrite a newer accepted change. A pending draft
    // made after Reload belongs to the next menu session, even with repeated Reload.
    arm(Fault::Callback);reload_profile(menu,now,false);wait();
    edit("ManualWind",62);save();consume_menu(menu,now);
    resume();complete(s,menu,now);
    require_test(s.dirty && s.cfg.wind.manual==.62f,"new edits supersede reload");
    service_save(now+=200,false);complete(s,menu,now);
    require_test(!s.dirty && read_settings(s.ini).wind.manual==.62f &&
        read_report(s.ini).find("Keep=external")!=std::string::npos,"save after stale reload");
    edit("ManualWind",31);
    arm(Fault::Callback);reload_profile(menu,now,false);wait();
    edit("CalmWind",24);reload_profile(menu,now,false);
    resume();complete(s,menu,now);
    save();
    require_test(consume_menu(menu,now) && s.cfg.wind.manual==.62f && s.cfg.wind.calm==.24f,
        "pre-reload draft retired, post-reload draft kept");
    arm(Fault::Reject);service_save(now+=200,false);
    require_test(s.dirty && s.notice==ProfileNotice::Retry && !s.profile.busy() &&
        s.saveAt==now+1000,"rejected submission retains latest edit");
    auto h=CreateFileW(s.ini.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    require_test(h!=INVALID_HANDLE_VALUE,"hold original against rename");
    service_save(now+=1000,false);complete(s,menu,now);
    require_test(s.saveAttempts==2 && s.saveAt==now+3000 && s.dirty,"retry timed from completion");
    CloseHandle(h);
    service_save(now+=3000,false);complete(s,menu,now);
    require_test(!s.dirty && read_settings(s.ini).wind.calm==.24f,"async retry after real lock");
    arm(Fault::Reject);reload_profile(menu,now,false);
    require_test(s.notice==ProfileNotice::ReloadFailed && s.cfg.wind.calm==.24f,"rejected read retains valid state");

    s.nextFileCheck=0;arm(Fault::Callback);step();wait();
    s.menuEnabled=false;step();
    require_test(s.fileCheck.busy() && s.display.actual==100,"blocked inventory cannot delay bypass");
    resume();
    auto end=GetTickCount64()+6000;
    while(s.fileCheck.busy() || !s.diag.idle()){
        require_test(GetTickCount64()<end,"inventory and log recovery");Sleep(1);step();
    }
    require_test(s.files.reader==Presence::Missing,"background inventory delivered");
    // Recovery reads use the same channel. Delayed failures never demote
    // the session or erase an edit made while shortcuts are being repaired.
    {
        State recovery(folder);g_state=&recovery;recovery.ready=true;
        file(recovery.ini,"[Wind]\nMultiplier=broken\n");
        require_test(!load_config(now) && recovery.readAt==now+10000,"async damaged startup");
        file(recovery.ini,"[Wind]\nMultiplier=.27\n");
        now+=10000;arm(Fault::Callback);load_config(now);wait();
        recovery.nextFileCheck=UINT64_MAX;
        tick_engine(now,weather_message(now,32,1),menu);
        require_test(recovery.display.actual==100 && !recovery.cfg.valid,"pending repair stays native");
        resume();
        require_test(complete(recovery,menu,now).reset && !recovery.readAt &&
            recovery.cfg.wind.manual==.27f,"auto recovery is asynchronous");
        file(recovery.ini,"[Wind]\nMultiplier=.26\n[Hotkeys]\nReload=F7\n");
        require_test(load_config(now) && !recovery.cfg.bindingsOK && recovery.readAt,"bad binding fixture");
        file(recovery.ini,"[Wind]\nMultiplier=.44\n[Hotkeys]\nReload=F3\n");
        now+=10000;arm(Fault::Callback);load_config(now);wait();
        recovery.cfg.wind.manual=.68f;queue_save(now);
        resume();complete(recovery,menu,now);
        require_test(recovery.cfg.wind.manual==.68f && recovery.dirty &&
            read_settings(recovery.ini).wind.manual==.44f,"late automatic repair respects newer edit");
    }
    CloseHandle(entered);CloseHandle(release);
    g_state=nullptr;
    std::cout<<"PASS background INI, stalled flush, 4096 commits, external replacement, stale reads, draft lifetime, rejected jobs, locked retry and inventory\n";
}
}
