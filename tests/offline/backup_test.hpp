// Independent fixtures for a damaged profile and a checksummed companion.
// Recovery is deliberately session-only. Only a verified primary re-enables writes.
namespace backup_test {
void run(const fs::path& root){
    const auto dir=root/L"recovery";
    fs::create_directory(dir);
    State s(dir,Dispatch::Inline);g_state=&s;
    WindMenu menu;s.ready=true;s.startupIssue=WindIssue::None;
    using mixed_session::file;
    const auto backup=recovery::file(s.ini);
    file(s.ini,"[Wind]\nMultiplier=.39\n");
    require_test(load_config(100),"clean profile");
    s.cfg.wind.manual=.62f;queue_save(200);service_save(401,false);
    const std::string saved=read_report(backup);
    require_test(!s.dirty && !saved.empty(),"save created backup");
    const auto invalid="[Wind]\nMultiplier=NaN\n";
    file(s.ini,invalid);
    State restart(dir,Dispatch::Inline);g_state=&restart;
    restart.ready=true;restart.startupIssue=WindIssue::None;
    require_test(!load_config(500) && restart.notice==ProfileNotice::BackupAvailable,
                 "offer verified backup at damaged startup");
    tick_engine(600,{},menu);
    require_test(restart.display.actual==100 && restart.display.issue==WindIssue::Settings,
                 "native until explicit recovery");
    Actions confirm{};confirm[Toggle]=true;
    require_test(!backup_confirmed(restart,true,confirm),"a blind Compare cannot load a stored backup");
    restart.panel=true;
    require_test(!backup_confirmed(restart,false,confirm) && !backup_confirmed(restart,true,Actions{}),
                 "recovery needs visible panel and fresh confirmation");
    restart.controllerHints=true;
    require_test(!load_config(650) && restart.panel && !restart.controllerHints &&
                 backup_confirmed(restart,true,confirm),"passive recheck retains visible recovery with keyboard hints");
    restart.cfg.keysOn=false;
    require_test(!backup_confirmed(restart,true,confirm),"no hidden fallback when shortcuts off");
    restart.cfg.keysOn=true;
    require_test(reload_profile(menu,700,false) && restart.recoverySession &&
                 restart.cfg.wind.manual==.62f && restart.notice==ProfileNotice::Recovered,
                 "reload selects last known good in memory");
    require_test(!backup_confirmed(restart,true,confirm),"fallback retires after session recovery");
    const auto session=capture_report();
    require_test(session.text.find("profile_source: verified_session_copy")!=std::string::npos &&
                 session.json.find("\"profile_write_policy\": \"repair_before_saving\"")!=std::string::npos &&
                 session.text.find("release_channel: " KILROY_RELEASE_CHANNEL)!=std::string::npos,
                 "support reports distinguish a protected recovery session");
    restart.cfg.wind.manual=.81f;queue_save(800);service_save(3000,false);
    require_test(!reload_profile(menu,3100,false) && restart.recoverySession && restart.dirty &&
                 read_report(s.ini)==invalid && read_report(backup)==saved,"protect damaged source during recovery");
    fs::remove(s.ini);
    require_test(!reload_profile(menu,3200,false) && !fs::exists(s.ini),"missing file never promoted");
    file(s.ini,"[Wind]\nMultiplier=.51\n");
    require_test(reload_profile(menu,3300,false) && !restart.recoverySession && !restart.dirty &&
                 restart.cfg.wind.manual==.51f,"rejoin repaired profile");
    const auto live=capture_report();
    require_test(live.text.find("profile_source: primary_ini")!=std::string::npos &&
                 live.text.find("profile_write_policy: idle")!=std::string::npos,"support report after repair");
    file(s.ini,"[Atmosphere]\nSchema=9\n");
    require_test(!load_config(3400) && restart.notice==ProfileNotice::StartupInvalid,"future schema refused");
    file(s.ini,invalid);
    for(size_t n=0;n<saved.size();++n){
        auto torn=saved;torn[n]^=1;
        Settings result;
        require_test(!recovery::decode({true,torn},result) && !recovery::decode({true,saved.substr(0,n)},result),
                     "backup checksum rejects mutation and truncation");
    }
    file(backup,"foreign companion");
    require_test(!load_config(3500) && restart.notice==ProfileNotice::StartupInvalid,"foreign backup ignored");
    file(s.ini,"[Wind]\nMultiplier=.76\n");
    require_test(load_config(3600),"valid restoration");
    restart.cfg.wind.manual=.44f;queue_save(3700);service_save(3900,false);
    require_test(read_report(backup)=="foreign companion" && !restart.dirty &&
                 read_settings(s.ini).wind.manual==.44f,"unrelated file never replaced");
    g_state=nullptr;
    std::cout<<"PASS protected recovery, repair, unknown schema, foreign file, "<<saved.size()*2<<" damaged copies\n";
}
}
