// Opt-in long run for the Windows fixture. The wall clock is deliberately
// decoupled from the simulated session, except when awaiting actual disk I/O.
namespace day_session {
void run(const fs::path& folder,uint32_t seed){
    using disk_fixture::complete;
    State s(folder);g_state=&s;s.ready=true;s.startupIssue=WindIssue::None;
    WindMenu menu;
    s.diag.enable_async();
    const uint64_t start=(uint64_t(1)<<32)-3600000;
    uint64_t now=start;
    mixed_session::file(s.ini,"[Wind]\nMultiplier=.12\n[Other]\nKeep=day\n");
    require_test(load_config(now),"day startup");
    WeatherMessage w;
    const auto next=[&](){seed=1664525u*seed+1013904223u;return seed;};
    const unsigned masks[]={1,2,4,8,16,32,64,65,0,128,3,16,32};
    unsigned tracking=0,native=0,scaled=0,writes=0,conflicts=0,retries=0,reloads=0;
    uint64_t lastPositive=0;
    std::array<uint64_t,3> clear{};
    auto tick=[&](unsigned i){
        now+=16;
        if(i%16==0 && i%9000>400){
            const auto randomMask=masks[(next()>>10)%std::size(masks)];
            const auto mask=i%2400<1000?(i%160<80?16u:32u):randomMask;
            const unsigned eventId=next()>>9;
            const unsigned status=eventId%23==0?0:eventId%31==0?2:1;
            const float cover=eventId%29==0?-1.f:(eventId%101)/100.f;
            w=sky_message(now,mask,status,1,eventId%9==0?1:0,cover,now-32);
        }
        s.menuEnabled=(i%919>30);
        if(i%32==0){
            const float rawWind=.1f+(i%200)/100.f;
            g_kilroy_sample.store(sample_pair(rawWind,rawWind*g_kilroy_factor.load()));
            ++g_kilroy_hits;sample_health(now);monitor_calls(s,w,now,true);
        }
        tick_engine(now,w,menu);
        require_test(!s.monitor.meter.mismatch && !s.monitor.calls.stalled,"no false idle or output failure in day stress");
        KilroyWindV1 v{};
        require_test(feed.read(&v,sizeof(v),now) && valid_factor(v.applied) && valid_factor(v.target),
                     "day valid snapshot");
        // Independent oracle for both legacy choices plus Smart after an
        // external profile reload. This generator publishes every 256 ms.
        const bool smart=s.cfg.wind.curve.cooperate==2 && s.cfg.wind.mode==Mode::Adaptive;
        const bool positive=fresh(w,now) && w.safe && w.hasController && w.overrides;
        if(!smart || !w.safe || !fresh(w,now) || now-lastPositive>1500){clear={};lastPositive=0;}
        if(smart && positive){lastPositive=w.at;clear={};}
        if(lastPositive && !positive){
            if(!w.hasController || !w.mask || w.mask>127)clear={};
            else if(w.at>clear[2]){
                clear={clear[1],clear[2],w.at};
                if(clear[0] && clear[2]-clear[0]>=500)lastPositive=0;
            }
        }
        const bool bypass=!s.menuEnabled || s.cfg.wind.mode==Mode::Vanilla || (fresh(w,now)&&!w.safe) ||
            (s.cfg.wind.mode==Mode::Adaptive && (!fresh(w,now)||!w.mask||w.mask>127)) ||
            (s.cfg.wind.curve.cooperate==1 && positive) || lastPositive;
        require_test(bool(v.flags&KDW_BYPASS)==bypass && (!bypass||(v.target==1 && v.applied==1))
            && whole_percent(v.applied)==s.display.actual,"day bypass and HUD");
        if(s.front.rain.holding){
            require_test(!bypass && s.cfg.wind.mode==Mode::Adaptive && s.cfg.wind.curve.followClouds &&
                s.front.pending==Weather::Rain && classify(w.mask)==Weather::Rain &&
                w.hasController && !w.overrides && valid_factor(w.cover) &&
                w.at==s.front.rain.stamp && now-w.at<=1500 &&
                v.target==s.front.rain.target,"day pending rain boundaries");
        }
        if(s.front.sky.active()){
            ++tracking;
            require_test(!bypass && s.cfg.wind.mode==Mode::Adaptive && s.cfg.wind.curve.followClouds &&
                w.hasController && !w.overrides && valid_factor(w.cover) && (w.mask==16 || w.mask==32) &&
                v.target>=s.cfg.wind.calm && v.target<=adaptive_target(Weather::Cloudy,s.cfg.wind.calm,s.cfg.wind.curve),
                "day cloud exclusion and cap");
        }
        if(bypass)++native;else ++scaled;
    };
    // 288 five-minute windows cover 24 virtual hours and cross the 32-bit
    // boundary. Race queued writes with a newer edit before polling them.
    for(unsigned window=0;window<288;window++){
        const auto mode=static_cast<Mode>((next()>>8)%4);
        select_mode(s.cfg,mode);
        s.cfg.wind.curve.cooperate=(next()>>16)%3;
        s.cfg.wind.curve.followClouds=window%3!=0;
        s.cfg.wind.curve.pace=int((next()>>12)%3);
        s.cfg.wind.manual=float(1+(next()>>10)%96)/100;
        s.cfg.wind.calm=float(1+(next()>>10)%90)/100;
        const bool external=window%12==0,locked=window%12==1;
        queue_save(now);
        HANDLE h=INVALID_HANDLE_VALUE;
        if(external){
            const std::string source="[Wind]\nMultiplier=.46\n[Other]\nKeep=day\nWindow="+std::to_string(window)+"\n";
            mixed_session::file(s.ini,source.c_str());
        }else if(locked){
            h=CreateFileW(s.ini.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
            require_test(h!=INVALID_HANDLE_VALUE,"day lock");
        }
        for(unsigned i=0;i<18750;++i){
            tick(i);
            if(i==16)service_save(now,false);
            if(i==20){
                s.cfg.wind.manual=float(1+(next()>>8)%98)/100;
                queue_save(now);
            }
            if(i==80){
                complete(s,menu,now);
                require_test(s.dirty,"day in-flight generation");
                if(external){
                    require_test(s.notice==ProfileNotice::Conflict,"day refused external overwrite");
                    ++conflicts;
                    reload_profile(menu,now,false);complete(s,menu,now);++reloads;
                    require_test(!s.dirty && s.cfg.wind.manual==.46f,"day accept external value");
                }else if(locked){
                    CloseHandle(h);
                    require_test(s.notice==ProfileNotice::Retry && s.saveAttempts==1,"day retry");
                    ++retries;
                }else ++writes;
            }
            if(i==200 && !external){
                service_save(now,false);complete(s,menu,now);++writes;
                require_test(!s.dirty && !s.saveAttempts,"day latest edit acknowledged");
            }
        }
        const auto disk=read_settings(s.ini);
        require_test((external?disk.valid && disk.wind.manual==.46f:settings_io::matches(s.cfg,disk)) &&
            read_report(s.ini).find("Keep=day")!=std::string::npos,"day file round trip");
        if(window%12==5){
            reload_profile(menu,now,false);complete(s,menu,now);++reloads;
            require_test(!s.dirty && settings_io::matches(s.cfg,disk),"day explicit reload");
        }
    }
    require_test(now-start==86400000 && native>100000 && scaled>100000,"full synthetic day");
    auto end=GetTickCount64()+6000;
    while(s.fileCheck.busy() || !s.diag.idle()){
        require_test(GetTickCount64()<end,"day diagnostics drain");
        s.fileCheck.poll();Sleep(1);
    }
    for(const auto& f:fs::directory_iterator(folder))
        require_test(f.path().extension()!=L".tmp","day temporary file left behind");
    require_test(tracking>1000,"cloud tracking exercised");
    std::cout<<"PASS "<<tracking<<" cloud tracking ticks with interleaved adverse weather and sensor losses\n";
    std::cout<<"PASS virtual 24 h, "<<native+scaled<<" ticks, "<<native<<" native, "<<scaled<<" scaled, "
             <<writes<<" save completions, "<<conflicts<<" conflicts, "<<retries<<" retries, "<<reloads<<" reloads\n";
    g_state=nullptr;
}
}
