// Only the worker test's new temporary directory is writable. An optional
// input profile is read as an opaque fixture and never passed to the writer.
namespace defaults054 {
inline void set_policy(int value){
    auto& ui=mixed_session::registration;
    CrimsonSettingValue v{};v.type=CRIMSON_VALUE_INT;v.int_val=value;
    ui.on_setting_changed("Response","Yield",&v,ui.user_data);
}
inline void write_bytes(const fs::path& p,const std::string& data){
    std::ofstream out(p,std::ios::binary|std::ios::trunc);
    out.write(data.data(),data.size());out.close();require_test(out.good(),"054 fixture write");
}
inline std::string encode(const std::string& text,int format){
    if(format==0)return text;
    if(format==1)return "\xef\xbb\xbf"+text;
    std::string wide="\xff\xfe";
    for(auto c:text){wide+=c;wide+='\0';}
    return wide;
}
inline void menu_case(const fs::path& dir,const std::string& bytes,int choice){
    State s(dir,Dispatch::Inline);g_state=&s;
    if(!bytes.empty())write_bytes(s.ini,bytes);
    WindMenu menu;
    require_test(menu.attach(mixed_session::host()),"054 attach");
    require_test(load_config(1000) && s.cfg.wind.curve.cooperate==2,"054 first start Smart");
    require_test(!consume_menu(menu,1001),"054 fresh menu clean");
    if(!bytes.empty()){
        require_test(s.dirty && s.policyOnly && s.cfg.wind.calm==.1f,"054 upgrade queued");
        service_save(1300,false);
        require_test(!s.dirty && !s.policyOnly && !s.backupFailed,"054 policy saved");
        const auto saved=read_report(s.ini);
        require_test(saved.find("SmartDefaultApplied=1")!=std::string::npos &&
            saved.find("SmartYield=1")!=std::string::npos && saved.find("Yield=0")!=std::string::npos,"054 stamp");
        require_test(load_config(1500,true) && !s.dirty && read_report(s.ini)==saved,"054 no repeated upgrade");
    }
    set_policy(choice);
    const char* tab="Response";
    mixed_session::discard(&tab,1,mixed_session::registration.user_data);
    require_test(!consume_menu(menu,1600) && s.cfg.wind.curve.cooperate==2,"054 discard retains Smart");
    set_policy(choice);mixed_session::save();
    require_test(consume_menu(menu,1700) && s.dirty && !s.policyOnly,"054 F5 accepted");
    service_save(2100,false);
    const auto saved=read_report(s.ini);
    require_test(!s.dirty && !s.backupFailed && saved.find("SmartDefaultApplied=1")!=std::string::npos,"054 F5 checkpoint");
    Settings backup;
    require_test(recovery::decode({true,read_report(recovery::file(s.ini))},backup) &&
        !backup.needsSmartDefault && backup.wind.curve.cooperate==choice,"054 saved choice in backup");
    for(int boot=0;boot<3;++boot){
        State restart(dir,Dispatch::Inline);g_state=&restart;
        require_test(load_config(3000) && !restart.dirty && restart.cfg.wind.curve.cooperate==choice &&
            read_report(restart.ini)==saved,"054 choice retained across cold starts");
        require_test(load_config(3200,true) && restart.cfg.wind.curve.cooperate==choice && !restart.dirty,
            "054 choice retained on reload");
    }
    g_state=nullptr;
}
inline void run(const fs::path& folder,const char* copy){
    const auto root=folder/L"054";require_test(fs::create_directory(root),"054 root");
    auto sub=[&](int id){auto dir=root/std::to_wstring(id);require_test(fs::create_directory(dir),"054 case");return dir;};
    const std::string head="[Atmosphere]\r\nSchema=2\r\nMode=Adaptive\r\nCalm=0.1\r\n"
        "[HUD]\r\nOpacity=72\r\n[Response]\r\nPace=0\r\n; retain me\r\n";
    const std::string tail="[Other]\r\nUnknown=preserved\r\n";
    for(int format=0;format<3;++format)for(int prior:{0,1}){
        const auto dir=sub(10*format+prior);
        State s(dir,Dispatch::Inline);g_state=&s;
        const auto before=encode(head+"Yield = '"+std::to_string(prior)+"' ; old\r\n"+tail,format);
        const auto expected=encode(head+"Yield = '0' ; old\r\nSmartYield=1\r\nSmartDefaultApplied=1\r\n"+tail,format);
        write_bytes(s.ini,before);
        require_test(load_config(1000) && s.policyOnly && s.dirty && s.cfg.wind.curve.cooperate==2,
            "054 old user automatically Smart");
        service_save(1200,false);
        require_test(!s.dirty && s.revision.bytes==expected && read_report(s.ini)==expected,"054 policy-only byte diff");
        require_test(load_config(1300,true) && !s.dirty && s.cfg.wind.curve.cooperate==2,"054 one-time migration");
    }
    for(int choice:{0,1}){
        menu_case(sub(30+choice),"",choice);
        menu_case(sub(40+choice),head+"Yield=0\r\nSmartYield=0\r\n"+tail,choice);
    }
    {
        State s(sub(50),Dispatch::Inline);g_state=&s;
        const auto original=head+"Yield=1\r\n"+tail;
        write_bytes(s.ini,original);
        require_test(load_config(1) && s.policyOnly,"054 conflict queued");
        write_bytes(s.ini,original+"; external change");
        service_save(500,false);
        require_test(s.notice==ProfileNotice::Conflict && read_report(s.ini)==original+"; external change",
            "054 external edit wins");
    }
    {
        using namespace disk_fixture;
        entered=CreateEventW(nullptr,TRUE,FALSE,nullptr);release=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        require_test(entered && release,"054 disk events");
        State s(sub(51));g_state=&s;
        WindMenu menu;require_test(menu.attach(mixed_session::host()),"054 async menu");
        write_bytes(s.ini,head+"Yield=0\r\n"+tail);
        require_test(load_config(1) && !consume_menu(menu,10),"054 async initial");
        arm(Fault::Flush);service_save(300,false);wait();
        set_policy(1);mixed_session::save();const auto edited=consume_menu(menu,310);
        resume();complete(s,menu,320);
        require_test(edited && s.dirty && !s.policyOnly && s.cfg.wind.curve.cooperate==1,"054 later edit wins");
        service_save(550,false);complete(s,menu,580);
        require_test(!s.dirty && read_settings(s.ini).wind.curve.cooperate==1,"054 durable while migrating");
        CloseHandle(entered);CloseHandle(release);entered=release=nullptr;
    }
    if(copy){
        const auto input=read_report(fs::path(copy));
        require_test(!input.empty(),"054 read input");
        menu_case(sub(60),input,0);
        require_test(read_report(fs::path(copy))==input,"054 original input unchanged");
        std::cout<<"PASS 054 existing profile copy, automatic Smart, F5 Keep scaling, backup and 3 restarts\n";
    }
    g_state=nullptr;
    std::cout<<"PASS 054 three encodings, single upgrade, new and returning F5 choices, discard, conflict and in-flight edit\n";
}
}
