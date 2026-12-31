// Synthetic signals only. No link to a running game.
#include <windows.h>
#include "wind_input.hpp"
#include "wind_labels.hpp"
#include "travel_resume.hpp"
#include "smart_adaptive.hpp"
#include <iostream>
#include <cstdlib>
using namespace kilroy;
#define MUST(test) do {if(!(test)){std::cerr<<"FAIL line "<<__LINE__<<" "<<#test<<"\n";return 1;}}while(0)
int main(){
    const auto k=default_bindings();
    KeyLatches keys{};
    HeldKeys held{},now{};
    now[VK_F10]=true;
    MUST(paused_panel_press(k,now,held,0,true));
    MUST(!paused_panel_press(k,now,held,0,false));
    for(unsigned m=1;m<8;++m)MUST(!paused_panel_press(k,now,held,m,true));
    now[VK_F7]=true;MUST(!paused_panel_press(k,now,held,0,true));now[VK_F7]=false;
    auto custom=k;custom[Panel]={VK_F6,Alt,L"Alt+F6"};
    MUST(!paused_panel_press(custom,now,held,0,true));
    HeldKeys alt{};alt[VK_F6]=true;
    MUST(paused_panel_press(custom,alt,held,Alt,true));
    WindDisplay screen;screen.field.status=FieldStatus::Paused;
    screen.weather_hint=L"prior live weather";
    MUST(wind_detail_line(screen)!=screen.weather_hint);
    screen.travel_hint=travel_tip(TravelNote::ControllerOff);
    MUST(wind_detail_line(screen)==screen.travel_hint);
    WindSettings cfg;cfg.mode=Mode::Adaptive;cfg.calm=0;
    InputContinuity input;
    WeatherMailbox mailbox;
    const Actions none{};
    for(uint64_t t=1000;t<1000+1619234;t+=250){
        auto paused=weather_message(t,0,0);paused.gate=Gate::Loading;
        mailbox.put(paused);
        auto w=mailbox.get();
        MUST(!input.ready(w,t));
        MUST(response(cfg,true,w,t).bypass && response(cfg,true,w,t).target==1);
        MUST(paused_panel_press(k,now,held,0,true)==(t==1000));
        MUST(sample_actions(k,keys,held,now,0,0xff,false,t)==none);
    }
    auto w=mailbox.get();
    MUST(world_paused(w,2000000));
    mailbox.put(sky_message(2000001,32,1,1,0,.1f,2000001));
    w=mailbox.get();
    MUST(input.ready(w,2000001) && !response(cfg,true,w,2000001).bypass);
    MUST(sample_actions(k,keys,held,now,0,0,true,2000001)==none);
    MUST(sample_actions(k,keys,held,{},0,0,true,2000040)==none);
    MUST(sample_actions(k,keys,held,now,0,0,true,2000080)[Panel]);
    TravelRetry retry;
    MUST(!retry.waiting(1,1000,true));
    for(int i=0;i<4;++i)retry.observed(1000+i*250,true);
    MUST(retry.waiting(1,2000,true) && !retry.waiting(1,2250,true));
    for(int i=0;i<4;++i)retry.observed(2250+i*500,true);
    MUST(retry.waiting(1,4500,true) && !retry.waiting(1,4750,true));
    retry.observed(4750,false);
    MUST(!retry.waiting(1,5000,true) && retry.failures==0);
    for(int i=0;i<8;++i)retry.observed(5000+i*1000,true);
    MUST(!retry.waiting(2,12250,true));
    TravelWait wait;
    using Change=TravelWait::Change;
    MUST(wait.update(true,0,TravelNote::Request)==Change::None);
    MUST(wait.update(true,14999,TravelNote::Request)==Change::None);
    MUST(wait.update(true,15000,TravelNote::PlayerOff)==Change::Long);
    MUST(wait.update(true,1619000,TravelNote::ControllerOff)==Change::None);
    MUST(wait.update(false,1619234,TravelNote::Playing)==Change::Ended);
    MUST(!wait.elapsed(1619234) && wait.lastDuration==1619234);
    MUST(wait.update(true,1620000,TravelNote::Save)==Change::None);
    MUST(wait.update(false,1621000,TravelNote::Playing)==Change::None);
    MUST(wait.lastDuration==1619234 && wait.lastReason==TravelNote::ControllerOff);
    // Reproduce the observed late FRAME with a confirmed dry player and
    // controller. A wet field, a switch and stale samples must still yield.
    cfg.curve.cooperate=2;
    for(int trial=0;trial<10;++trial){
        SmartAdaptive smart;WeatherMailbox box;
        uint64_t at=10000;
        auto send=[&](unsigned mask,Proof proof,unsigned count=1){
            auto raw=sky_message(at,mask,1,1,count,.4f,at);
            raw.evidence={mask,mask,proof};box.put(raw);
            return smart.inspect(box.get(),cfg,at,true);
        };
        for(int i=0;i<18;++i){at+=250;send(48,Proof::Agreement);}
        MUST(smart.active);
        if(trial!=1){
            MUST(!smart.inspect(box.get(),cfg,at+531,true));
            MUST(!smart.inspect(box.get(),cfg,at+750,true));
        }
        at+=trial==2?1501:1000;
        if(trial==3)box.put(weather_message(at-1,0,0));
        for(int i=0;i<=4;++i){
            if(i)at+=trial==4 && i==2?450:250;
            unsigned m=trial==5?32:trial==6 && i==2?49:52;
            auto p=i==0?Proof::Start:i==1?Proof::Training:Proof::Agreement;
            if(trial==7 && i==2)p=Proof::Conflict;
            if(trial==8 && !i)p=Proof::Agreement;
            MUST(send(m,p,trial==9 && i==2?2:1)==(trial<2 && i==4));
        }
        MUST(smart.gapReturns==unsigned(trial<2));
        MUST(smart.fasterReturn(at,false,1.f,{.21f,false})==(trial<2));
        MUST(!smart.fasterReturn(at+1,true,1.f,{.21f,false}));
    }
    std::cout<<"PASS dry gap recheck, worker hitch, eight rejected shortcuts\n";
    for(unsigned m:{17u,18u}){
        WeatherMailbox box;Front front;
        auto run=[&](unsigned mask,float value,uint64_t at,unsigned overrides=0){
            auto w=sky_message(at,mask,1,1,overrides,.6f,at);w.precip=value;
            box.put(w);
            return front.resolve(cfg,true,box.get(),at);
        };
        if(m==18){
            for(int i=1;i<=4;++i)MUST(run(m,.2f,8000+250*i).target==1.f);
            cfg.curve.snow=70;
        }
        auto base=adaptive_target(classify(m),cfg.calm,cfg.curve);
        MUST(run(m,.1f,10000).target==base);
        MUST(run(m,.1f,10250).target==base);
        float low=run(m,.1f,10500).target;
        MUST(low<base && low>=cfg.calm);
        MUST(run(m,.1f,10500).target==low);
        float higher=run(m,.95f,10750).target;
        MUST(higher>low && higher<=base);
        MUST(run(m,-1,11000).target==base && !front.wet.tracking);
        MUST(run(m,0,11250).target==base);
        MUST(run(m,.3f,11500,1).bypass);
        MUST(run(m|64u,.1f,11750).target==1);
    }
    cfg.curve.snow=100;
    // Reproduce both nine-second pauses, with a fresh reader sequence.
    for(int test=0;test<14;++test){
        SmartAdaptive smart;
        WeatherMailbox box;
        uint64_t at=10000;
        auto read=[&](unsigned m,Proof proof,unsigned count=1){
            auto msg=sky_message(at,m,1,1,count,.4f,at);
            msg.evidence={m,m,proof};
            box.put(msg);
            return smart.inspect(box.get(),cfg,at,true);
        };
        for(int i=0;i<18;++i){at+=250;read(56,Proof::Agreement);}
        MUST(smart.active);
        for(int i=0;i<36;++i){
            at+=250;
            auto pause=weather_message(at,0,0);
            pause.gate=test==2?Gate::Movie:Gate::Loading;
            box.put(pause);
            MUST(!smart.inspect(box.get(),cfg,at,test!=3));
        }
        for(int i=0;i<=4;++i){
            at+=(i==3 && test==4)?450:250;
            unsigned mask=test==0?60:40;
            Proof proof=i==0?Proof::Start:i==1?Proof::Training:Proof::Agreement;
            if(i==2){
                if(test==5)proof=Proof::Start;
                if(test==6)mask=29;
                if(test==7)proof=Proof::Conflict;
                if(test==8)proof=Proof::Brief;
                if(test==9)mask=32;
                if(test==10)box.put(weather_message(at-1,0,2));
                if(test==11)proof=Proof::DryChange;
            }
            if(test==12 && !i)proof=Proof::Agreement;
            const bool expected=i==4 && test<2;
            MUST(read(mask,proof,test==13 && i==2?2:1)==expected);
            MUST(smart.inspect(box.get(),cfg,at+120,true)==expected);
        }
        MUST(smart.loadReturns==unsigned(test<2));
        for(int i=0;i<15;++i){at+=250;read(test==0?60:40,Proof::Agreement);}
        MUST(smart.active && smart.loadReturns==unsigned(test<2));
    }
    std::cout<<"PASS two verified load returns at 1000 ms and twelve fallback cases\n";
    for(auto gap:{484u,485u,500u,516u,525u,526u,531u,532u,656u,749u,750u,751u}){
        SmartAdaptive smart;
        WeatherMessage raw;
        uint64_t at=10000,seq=0;
        auto frame=[&](unsigned mask){
            raw=sky_message(at,mask,1,1,1,.4f,at);
            raw.history.sequence=++seq;
            // V5 carries agreement through the reader.
            raw.evidence={mask,mask,Proof::Agreement};
            return smart.inspect(raw,cfg,at,true);
        };
        for(int i=0;i<18;++i){at+=250;frame(56);}
        MUST(smart.active);
        const bool within=gap<=525;
        MUST(smart.inspect(raw,cfg,at+gap,true)==within);
        MUST(yielding(cfg,select_weather(raw,cfg,at+gap,true,smart.active),at+gap)==!within);
        Response cmd{1.f,true};float applied=1.f;
        const bool taper=gap>525 && gap<750;
        MUST(smart.releaseFactor(.12f,cmd,applied,true)==taper);
        if(taper){
            MUST(!cmd.bypass && applied>=.12f && applied<1.f);
            if(gap<=532)MUST(applied<.121f);
            if(gap==656)MUST(applied<.24f);
            auto held=applied;
            MUST(smart.releaseFactor(held,cmd,applied,true) && held==applied);
            auto lost=smart;
            auto paused=raw;paused.gate=Gate::Loading;paused.safe=false;
            MUST(!lost.inspect(paused,cfg,at+gap,true) && !lost.releasing);
            MUST(!lost.releaseFactor(.12f,cmd,applied,true));
        }
        at+=gap;MUST(frame(60)==(gap<750));
        MUST(smart.quickReturns==unsigned(taper));
        if(taper){
            auto burst=smart;
            MUST(!burst.inspect(raw,cfg,at+531,true) && !burst.releasing);
        }
        at+=250;MUST(!frame(29));
    }
    for(unsigned scenario=0;scenario<9;++scenario){
        SwitchGuard a;TravelGuard tr;
        a.ready();a.playable();tr.ready(100,false);tr.afterUnavailable=scenario!=1;
        tr.remember(a,1000,77,scenario!=2);
        if(scenario==3){a.reset();tr.reset(TravelNote::Save);}
        if(scenario==4){a.reset();tr.reset(TravelNote::Title);}
        tr.request(a,scenario!=5,scenario==6?2:255,1,scenario==7?1501:1250);
        a.request(false);
        if(scenario==8){a.movie(true);tr.movie(1300,true);}
        MUST(tr.mayInspect(a)==(scenario==0));
        if(!scenario)MUST(tr.matches(77) && !tr.matches(78) && !tr.matches(0));
    }
    std::cout<<"PASS 531/532/656 ms release and verified return, 750 ms hard limit, repeated stall and rain yield, nine travel guards\n";
    TravelProof p;
    for(unsigned test=0;test<12;++test){
        p.clear();
        for(unsigned i=0;i<3;++i)MUST(!p.confirm(2,1000+250*i,1000+250*i,11,32,32,1,true));
        auto stamp=test==1?1500u:test==2?2020u:test==3?1400u:1750u;
        MUST(!p.confirm(test==4?3:2,stamp,test==5?stamp+251:stamp,test==6?12:11,
            test==7?0:test==8?48:32,test==8?48:test==9?33:32,test==10?2:test==11?0:1,test!=0));
    }
    p.clear();
    for(unsigned i=0;i<4;++i)
        MUST(p.confirm(1,1000+250*i,1010+250*i,17,32,32,1,true)==(i==3));
    SwitchGuard g;TravelGuard t;
    g.ready();g.playable();t.ready(1000,false);
    t.request(g,true,255,1);g.request(false);t.after(g,true,255,1,255);
    MUST(!t.mayInspect(g));
    g.ready();g.playable();t.ready(2000,false);
    t.request(g,true,255,1);g.request(false);t.after(g,true,255,1,1);
    MUST(t.mayInspect(g));
    g.reset();t.reset(TravelNote::Title);MUST(!t.mayInspect(g));
    t.request(g,true,255,1);g.request(false);t.after(g,true,255,1,1);
    MUST(!t.mayInspect(g));
    g.ready();g.playable();t.ready(3000,false);
    g.movie(true);t.movie(3010,true);
    MUST(!t.staleMovie(g,6009));MUST(t.staleMovie(g,6010));
    g.reset();t.reset(TravelNote::Save);MUST(!t.staleMovie(g,2000000));
    std::cout<<"PASS 1619234 ms load, status-only panel, all chords, held key, safe resume, 12 invalid proofs, title and save guards\n";
}
