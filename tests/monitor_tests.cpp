// Offline only. Render the same retained panel/notice code used in play.
#include "hud.hpp"
#include "wind_alerts.hpp"
#include "wind_input.hpp"
#include "runtime_check.hpp"
#include <filesystem>
#include <iostream>
using namespace kilroy;
static void check(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
static void patch_checks(){
    Monitor m{};WindDisplay d{};d.mode=Mode::Adaptive;
    const auto bindings=default_bindings();
    HeldKeys keys{};unsigned reads=0;
    auto mods=[&](){++reads;return 4u;};
    for(unsigned t=1000;t<=20000;t+=10){
        auto a=alert_for(m,d,ReaderState::SafeMode,Gate::Service,t,false,false);
        m.update(a,t,can_warn(m,{},t,false),false);
        check(!m.banner(t,false),"no safe mode splash without proof of play");
        check(!shortcut_modifiers(bindings,keys,true,mods),"idle modifiers");
    }
    auto panel=m.banner(20000,true);
    check(panel && std::wstring(panel.title)==L"BSX Safe Mode","F10 explains BSX lock");
    keys[VK_F10]=true;
    check(!shortcut_modifiers(bindings,keys,false,mods) && !reads,"no modifier polling under menu");
    check(shortcut_modifiers(bindings,keys,true,mods)==4 && reads==1,"one modifier query per chord");
    Monitor pending{};WindDisplay initial{};initial.mode=Mode::Manual;initial.automatic=true;
    for(auto reason:{ReaderState::WorldOff,ReaderState::SnapshotsOff,ReaderState::Configured,ReaderState::BuildPending}){
        pending={};
        alert_for(pending,initial,reason,Gate::Service,1000,false,false);
        auto message=alert_for(pending,initial,reason,Gate::Service,5000,false,false);
        check(message && message.level==Severity::Warning,"disabled BSX explains Auto");
        WindDisplay manual=initial;manual.automatic=false;
        check(!alert_for(pending,manual,reason,Gate::Service,5010,false,false),"manual stays independent of BSX");
    }
    check(std::string(patch_status(WindIssue::Database,{"missing_wind_data",143,false},"unknown"))=="missing_wind_data","missing wind ID");
    check(std::string(patch_status(WindIssue::None,{"stored_wind_data",0,true},"no"))=="wind_ready_bsx_pending","BSX pending");
    check(std::string(patch_action(WindIssue::Database,{},"unknown")).find("Update CDAL.cmd")!=std::string::npos,"update hint");
    std::cout<<"PASS safe mode panel, quiet loading, idle shortcuts, patch diagnostics\n";
}
static void adjustment_ui(){
    auto bindings=default_bindings();
    HeldKeys held{};
    KeyLatches keys{};
    HudDemand demand;
    using Q=HudRequest;
    auto sample=[&](uint64_t t,int vk,unsigned pads=0,bool allowed=true,bool panel=false,
                    bool fading=false,HudAlert alert={},bool menu=false){
        auto physical=sample_primaries(bindings,[&](int code){return code==vk;});
        const auto actions=sample_actions(bindings,keys,held,physical,0,pads,allowed && !menu,t);
        const bool manual=manual_adjustment(actions,keys,allowed && !menu);
        return demand.choose(t,allowed,panel,alert,true,true,menu,manual,fading);
    };
    check(sample(1000,0)==Q::Hidden,"no startup slider");
    check(sample(1100,VK_F7)==Q::Adjust,"F7 tap");
    check(sample(1116,0,0,true,false,true)==Q::FinishSlider,"tap survives key release");
    check(sample(1120,VK_F8)==Q::Adjust,"F8 during slider");
    for(unsigned n=1;n<5000;++n)check(sample(1120+n,VK_F8)==Q::Adjust,"continuous display between repeats");
    check(sample(6120,0,0,true,false,true)==Q::FinishSlider,"release starts normal hold");
    check(hud_motion(1800,1500,false).alpha==1 && !hud_motion(2100,1800,false).finished &&
          hud_motion(2250,1950,false).finished,"hold then fade");
    check(sample(7800,VK_F7,0,true,false,true)==Q::Adjust,"new hold reverses fade");
    check(sample(7816,VK_F7,0,false)==Q::Hidden,"focus loss");
    check(sample(8000,VK_F7)==Q::Hidden,"no held-key replay across focus");
    sample(8016,0);
    check(sample(8050,VK_F8,0,true,true)==Q::Panel,"F10 has its own gauge");
    check(sample(8070,0)==Q::Hidden,"no slider after panel closes");
    check(sample(8100,0,1u<<More)==Q::Adjust,"gamepad pulse");
    check(sample(8120,VK_F7,1u<<More)==Q::Hidden,"blocked overlapping inputs");
    sample(8130,0);
    check(sample(8200,VK_F8,0,true,false,true,core_alert(WindIssue::Health))==Q::Fault,"fault priority");
    check(sample(8300,0,0,true,false,true,{},true)==Q::Hidden,"menu dismisses slider");
    bindings[More].key=VK_F6;
    check(sample(8500,VK_F8)==Q::Hidden && sample(8600,VK_F6)==Q::Adjust,"remapped shortcut");
    check(sample(8700,0)==Q::Hidden,"no delayed reappearance");
    HudDemand early;
    check(early.choose(1000,true,false,{},true,false,false,true)==Q::Adjust &&
          early.choose(2000,true,false,{},true,false,false)==Q::Hidden,"no welcome after early tap");
    Hud separate;
    separate.show(100);check(separate.slider_active(),"compact surface active");
    separate.dismiss();check(!separate.slider_active(),"dismiss clears slider");
    separate.welcome(200);check(!separate.slider_active(),"card excluded");
    separate.presentation({},true);separate.show(300);check(!separate.slider_active(),"panel excluded");
    separate.presentation({},false);separate.monitor(Monitor{},core_alert(WindIssue::Stalled));
    separate.show(400);check(!separate.slider_active(),"alert cannot turn into slider");
    std::cout<<"PASS manual slider taps, 4999 held steps, fade, focus, remap, pad, menu and fault priority\n";
}
static void warning_timing(){
    auto fault=core_alert(WindIssue::Stalled);
    auto other=core_alert(WindIssue::Health);
    for(auto level:{Severity::Warning,Severity::Error}){
        fault.level=level;
        for(auto duration:{16u,250u,1000u,2000u,2999u}){
            Monitor m;
            for(uint64_t t=0;t<duration;t+=16){
                m.update(fault,1000+t,true);
                check(!m.banner(1000+t,false) && m.banner(1000+t,true)==fault,"short problem is diagnostic only");
            }
            m.update({},1000+duration,true);
            check(!m.banner(1000+duration,false),"no tail from short problem");
        }
        Monitor m;
        for(uint64_t t=1000;t<4000;t+=250)m.update(other,t,true);
        for(uint64_t t=4000;t<7000;t+=250){
            m.update(fault,t,true);check(!m.banner(t,false),"different problems do not pool time");
        }
        m.update(fault,7000,true);check(m.banner(7000,false)==fault,"confirmed at 3000 ms");
        m.update({},7016,true);
        auto recent=m.banner(7016,false);
        check(recent.level==Severity::Recent && recent.title==fault.title && !m.banner(7016,true),"readable past alert with live panel");
        HudDemand demand;
        check(demand.choose(7016,true,false,recent,false,true,false)==HudRequest::Fault,"do not flash shut on recovery");
        auto tap=m;
        tap.adjust();
        check(!tap.banner(7032,false),"deliberate adjustment dismisses old information");
        auto bounce=m;
        for(uint64_t t=7032;t<=14500;t+=16){
            bounce.update(fault,t,true);
            bounce.adjust();
            check((t<13500)==is_problem(bounce.banner(t,false)),"no reset or duplicate on a brief return");
        }
        for(uint64_t t=7016;t<13500;t+=16){
            m.update({},t,true);
            check(m.banner(t,false)==recent,"stable reading period");
        }
        check(!m.banner(13500,false),"no new recovery popup");
        for(uint64_t t=14000;t<=26000;t+=200){
            m.update(fault,t,true,t==14800);
            check(!m.banner(t,false),"F10 sees pending issue once");
        }
        m.update({},27000,true);
        for(uint64_t t=28000;t<=31000;t+=250)m.update(fault,t,true);
        check(is_problem(m.banner(31000,false)),"confirmed recurrence");
        m.update(fault,31100,false);check(!m.banner(31100,false),"pause cancels hold");
        Monitor pause;
        pause.update(fault,1000,true);pause.update(fault,2000,true);pause.update(fault,8000,true);
        check(!pause.banner(8000,false),"no time through worker gap");
        pause.update(fault,9000,true);pause.update(fault,9500,false);pause.update(fault,10000,true);
        pause.update(fault,11000,true);check(!pause.banner(11000,false),"no time through focus loss");
    }
    std::cout<<"PASS warning timing, transient faults, 3 s confirmation, 6.5 s reading, F10, focus loss and gaps\n";
}
static void quiet_ui(){
    HudDemand start,late,fast,hidden;
    Monitor m;
    WindDisplay d;d.mode=Mode::Adaptive;
    unsigned cards=0;bool previous=false;
    for(uint64_t t=1000;t<123000;t+=10){
        ReaderState r=t<68000?ReaderState::NoSnapshot:ReaderState::Live;
        auto a=alert_for(m,d,r,t<68000?Gate::Service:Gate::Normal,t,false,false,t);
        m.update(a,t,true);
        check(!m.current && !m.reader.unstable && !m.banner(t,false),"no false startup incident");
        auto q=start.choose(t,true,false,m.banner(t,false),true,m.played,false);
        const bool card=q==HudRequest::Initialize;
        check(card==(t>=1600 && t<4000),"single short initializing card");
        if(card && !previous)++cards;
        previous=card;
        check(late.choose(t,t>9000,false,{},true,false,false)==HudRequest::Hidden,"no late card on focus");
        check(fast.choose(t,true,false,{},true,true,false)==HudRequest::Hidden,"already playing");
        check(hidden.choose(t,true,false,{},false,false,false)==HudRequest::Hidden,"disabled card");
    }
    check(cards==1 && m.played,"started once");
    check(start.choose(124000,true,true,{},true,true,false)==HudRequest::Panel,"manual F10");
    check(start.choose(124100,true,false,{},true,true,false)==HudRequest::Hidden,"no panel tail");
    auto a=alert_for(m,d,ReaderState::NoSnapshot,Gate::Service,125000,false,false);
    check(!a,"transient dropout");
    a=alert_for(m,d,ReaderState::NoSnapshot,Gate::Service,128500,false,false);
    check(is_problem(a),"persistent loss after first weather");
    for(uint64_t t=128500;t<131500;t+=250){
        m.update(a,t,true);
        check(!m.banner(t,false) && m.banner(t,true),"diagnostic before popup");
    }
    m.update(a,131500,true);
    check(start.choose(131500,true,false,m.banner(131500,false),true,true,false)==HudRequest::Fault,"real fault");
    m.update(a,200000,true);
    check(!m.banner(200000,false) && m.banner(200000,true),"persistent fault stays on F10");
    m.update(core_alert(WindIssue::Health),201000,true);
    check(!m.banner(201000,false) && m.banner(201000,true).level==Severity::Error,"brief escalation stays on F10");
    m.update({},201050,true);
    check(!m.banner(201050,false),"no stale or restored popup");
    for(auto type:{Severity::Info,Severity::Restored}){
        m.update({type,L"Information"},202000,true);
        check(!m.banner(202000,false),"information cannot auto-open");
    }
    Monitor missing;
    alert_for(missing,d,ReaderState::Missing,Gate::Service,500,false,false);
    check(is_problem(alert_for(missing,d,ReaderState::Missing,Gate::Service,4000,false,false)),"real setup problem still opens");
    FilterSnapshot snap;
    const HealthView onOpen{Health::Verified,L"Filter verified",1,.1f,.1f,.1f};
    snap.observe(onOpen);
    for(int i=0;i<100000;++i){
        snap.observe({Health::Checking,L"Sampling output",float(i),.2f,.2f,.2f});
        check(snap.value==onOpen,"filter row must remain static");
    }
    snap.close();snap.observe({});
    check(snap.value.ratio<0,"reopen takes new snapshot");
    std::cout<<"PASS quiet startup and 67s service wait, manual panel, real loss, no repeats, 100000 static filter samples\n";
}
static void samples(){
    WindTimeline t;
    WindDisplay d;
    for(unsigned i=0;i<100000;++i)t.observe(1+250ull*i,d,false,false,false,0);
    check(t.version==100000 && t.size==241 && t.stamp-t.at(0).at==60000,"bounded 60s history");
    const auto last=t.stamp;
    t.observe(last+12,d,true,false,false,0);
    t.observe(last+250,d,false,false,true,0);
    check(!t.at(240).join && t.at(240).switched,"short pause and switch");
    t.observe(last+500,d,false,false,false,22);
    check(!t.at(240).join,"pause skipped by worker");
    t.observe(last+2500,d,false,false,false,22);
    check(!t.at(240).join,"long gap");
    t.observe(1,d,false,false,false,0);check(t.size==1,"clock reset");
    Monitor m;
    d.mode=Mode::Adaptive;
    check(!alert_for(m,d,ReaderState::Stale,Gate::Normal,1000,false,false),"brief stale");
    auto advice=alert_for(m,d,ReaderState::Stale,Gate::Normal,4500,false,false);
    check(advice.level==Severity::Warning,"stale deadline");
    m.update(advice,4500,false);check(!m.banner(4600,false),"unfocused");
    for(uint64_t i=5000;i<=8000;i+=500)m.update(advice,i,true);
    check(m.banner(14499,false) && !m.banner(14500,false),"alert hold");
    m.update(advice,15000,true);check(!m.banner(15000,false)&&m.banner(15000,true),"panel persists");
    m.update(advice,50000,true);check(!m.banner(50000,false) && m.banner(50000,true),"no reminder, issue stays on F10");
    for(auto gate:{Gate::Dead,Gate::Loading,Gate::Movie,Gate::Cutscene,Gate::Settling,Gate::Closed}){
        check(!alert_for(m,d,ReaderState::Paused,gate,60000,false,false),"pause is not a fault");
        auto pause=weather_message(60000,0,0);pause.gate=gate;
        check(suppress_overlay(pause,60000,m),"no loading overlay");
    }
    check(!alert_for(m,d,ReaderState::Paused,Gate::Unsupported,70000,false,false),"wait for switch");
    check(alert_for(m,d,ReaderState::Paused,Gate::Unsupported,80000,false,false).level==Severity::Error,"long switch warning");
    check(alert_for(m,d,ReaderState::Paused,Gate::Fault,81000,false,false).level==Severity::Error,"fault");
    check(alert_for(m,d,ReaderState::Live,Gate::Normal,82000,true,false).level==Severity::Warning,"report retry");
    check(alert_for(m,d,ReaderState::Live,Gate::Normal,83000,false,true).level==Severity::Warning,"backup failed");
    for(auto issue:{WindIssue::Missing,WindIssue::Interface,WindIssue::Database,WindIssue::Conflict,
                    WindIssue::Filter,WindIssue::Settings,WindIssue::Health,WindIssue::Stalled}){
        check(core_alert(issue).level==Severity::Error,"blocker visible");
    }
    d.mode=Mode::Manual;
    for(uint64_t now=85000;now<95000;now+=500)
        check(!alert_for(m,d,ReaderState::Missing,Gate::Service,now,false,false),"optional reader");
    d.automatic=true;
    check(!alert_for(m,d,ReaderState::Missing,Gate::Service,100000,false,false),"Auto core only");
    alert_for(m,d,ReaderState::Misplaced,Gate::Service,101000,false,false);
    check(alert_for(m,d,ReaderState::Misplaced,Gate::Service,105000,false,false).level==Severity::Warning,"Auto misplaced reader");
    std::cout<<"PASS 100000 timeline samples, short and skipped pauses, stale warnings, switch, blockers and one-shot warnings\n";
}
static void previews(const std::filesystem::path& dir){
    WindTimeline t;
    HudState s{};
    s.startup=true;check(save_hud_preview((dir/L"KDW-044-Initializing.png").c_str(),s),"initialization PNG");
    s.startup=false;
    WindSettings demo;demo.mode=Mode::Adaptive;demo.calm=.15f;
    const auto dry=weather_message(1000,32,1,1,0);
    s.wind=wind_display(demo,field_state(dry,1000),{.15f,false},.12f,true,false);
    check(save_hud_preview((dir/L"KDW-044-Adjustment.png").c_str(),s),"slider preview");
    s.panel=true;s.timeline=&t;s.control=OverrideState::Clear;
    auto& v=s.wind;
    WindSettings cfg;
    cfg.mode=Mode::Adaptive;cfg.calm=.18f;cfg.curve.cloud=36;cfg.curve.rain=55;
    Front front;
    float applied=.18f;
    for(int i=0;i<=240;++i){
        const uint64_t ms=250ull*i+1000;
        const unsigned mask=i<36?32:i<64?16:i<89?1:i<108?65:i<126?1:i<157?32:i<177?16:i<202?32:i<224?1:16;
        auto w=weather_message(ms,mask,1,1,0);
        const auto cmd=front.resolve(cfg,true,w,ms);
        applied=front.apply(applied,cmd,.25);
        v=wind_display(cfg,field_state(w,ms),cmd,applied,true,false);
        unsigned flags=0;
        if(i==89)flags|=StormStart;
        if(i==148)flags|=Failure;
        if(i==165)flags|=Restored;
        if(i==177)flags|=OverrideStart;
        t.observe(ms,v,i>=148 && i<154,i>=177 && i<192,i==154,0,flags);
    }
    const float native=.85f;
    s.health={Health::Verified,L"Filter verified",native,native*applied,applied,applied};
    const auto render=[&](const wchar_t* name){check(save_hud_preview((dir/name).c_str(),s),"preview PNG");};
    render(L"KDW-044-Timeline.png");
    s.motion.cinematic=true;render(L"KDW-044-Wide.png");
    s.motion.cinematic=false;
    v.issue=WindIssue::Stalled;v.operational=false;v.actual=v.target=100;
    s.alert=core_alert(v.issue);s.health={Health::Fault,L"Wind readings stopped"};
    render(L"KDW-044-PanelError.png");
    s.panel=false;render(L"KDW-044-Alert.png");
    s.alert=core_alert(WindIssue::Database);render(L"KDW-044-Database.png");
    Monitor pending{};WindDisplay adaptive{};adaptive.mode=Mode::Adaptive;
    alert_for(pending,adaptive,ReaderState::SafeMode,Gate::Service,1000,false,false);
    s.alert=alert_for(pending,adaptive,ReaderState::SafeMode,Gate::Service,6000,false,false);
    render(L"KDW-047-SafeMode.png");
    std::cout<<"PASS detailed and wide timeline plus alert strip, idle and database previews\n";
}
int main(int argc,char** argv){
    try{patch_checks();adjustment_ui();warning_timing();quiet_ui();samples();if(argc>1)previews(argv[1]);return 0;}
    catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
