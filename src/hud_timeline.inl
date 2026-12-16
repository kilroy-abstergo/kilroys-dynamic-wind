// Included inside the HUD renderer. All geometry uses logical HUD pixels.
static void alert_strip(Graphics& g,const HudState& s){
    const auto& a=s.alert;
    const bool good=a.level==Severity::Restored;
    const Color tint=good?Color(255,108,245,196):a.level==Severity::Error?
        Color(255,255,121,100):Color(255,255,199,103);
    const float x=20,y=s.panel?356.f:16.f,w=(s.panel?panelWidth:noticeWidth)-40.f,h=94.f;
    LinearGradientBrush bg(PointF(x,y),PointF(x+w,y),good?Color(255,12,69,57):
        a.level==Severity::Error?Color(255,91,32,30):Color(255,78,53,27),Color(255,13,27,28));
    g.FillRectangle(&bg,x,y,w,h);
    stroke(g,x,y,x,y+h,tint,3);
    stroke(g,x,y,x+w,y,panel_art::tint(tint,130));
    stroke(g,x,y+h,x+w,y+h,panel_art::tint(tint,130));
    const float cx=x+32,cy=y+46;
    illuminated::diamond(g,cx,cy,21,26,tint);
    illuminated::diamond(g,cx,cy,18,23,Color(255,24,32,31));
    if(good){
        stroke(g,cx-9,cy,cx-2,cy+7,tint,3);
        stroke(g,cx-2,cy+7,cx+10,cy-8,tint,3);
    }else text(g,a.level==Severity::Info?L"i":L"!",cx-8,cy-19,26,tint,true);
    text(g,a.title,x+62,y+5,22,tint,true);
    fit(g,L"DYNAMIC WIND",x+w-116,y+12,103,11,gold,true);
    fit(g,a.detail,x+63,y+34,w-74,17,paper);
    const auto backup=backup_action(s);
    fit(g,backup.empty()?a.action:backup,x+63,y+60,w-74,16,muted);
}
static std::wstring controller_label(const HudState& s){
    if(s.control==OverrideState::Checking)return L"Checking weather handoff";
    if(s.overrides){
        const auto n=std::to_wstring(s.overrides)+(s.overrides==1?L" override":L" overrides");
        return n+(s.control==OverrideState::Yield?L"   /   Yielding":s.control==OverrideState::Scaling?
            L"   /   Scaling":L"   /   Native");
    }
    if(s.wind.field.status==FieldStatus::Paused)return L"Paused";
    if(s.control==OverrideState::Clear)return L"No overrides";
    return L"Override count unavailable";
}
static Color event_color(unsigned bit){
    switch(bit){
    case StormStart:return Color(255,170,190,255);
    case ActorSwap:return paper;
    case OverrideStart:return gold;
    case Failure:return Color(255,255,117,101);
    default:return Color(255,105,240,182);
    }
}
static void event_mark(Graphics& g,unsigned bit,float x,float y){
    const auto c=event_color(bit);
    SolidBrush ink(c);
    if(bit==StormStart){
        PointF pts[]={{x+3,y-5},{x-3,y},{x,y},{x-2,y+5},{x+4,y-1},{x+1,y-1}};
        g.FillPolygon(&ink,pts,6);
    }else if(bit==ActorSwap)illuminated::diamond(g,x,y,4,4,c);
    else if(bit==OverrideStart)g.FillRectangle(&ink,x-3,y-3,6.f,6.f);
    else if(bit==Failure){
        PointF pts[]={{x,y-4},{x-4,y+3},{x+4,y+3}};g.FillPolygon(&ink,pts,3);
    }else{
        stroke(g,x-4,y,x-1,y+3,c,1.8f);stroke(g,x-1,y+3,x+4,y-3,c,1.8f);
    }
}
static void health_strip(Graphics& g,const HudState& s,bool legend=true){
    const auto& h=s.health;
    const auto c=h.status==Health::Fault?event_color(Failure):
        h.status==Health::Verified?event_color(Restored):h.status==Health::Paused?muted:gold;
    stroke(g,22,459,822,459,lineColor);
    illuminated::diamond(g,34,475,6,7,c);
    illuminated::diamond(g,34,475,3,4,Color(255,15,43,42));
    text(g,L"FILTER AT OPEN",48,465,13,c,true);
    fit(g,h.reason,178,464,218,15,paper);
    stroke(g,414,465,414,483,lineColor);
    text(g,L"Measured",437,465,13,muted);
    text(g,L"Applied",637,465,13,muted);
    wchar_t measured[24]=L"\u2014",applied[24]=L"\u2014";
    if(h.ratio>=0){
        swprintf_s(measured,L"%.1f%%",100.*h.ratio);
        swprintf_s(applied,L"%.1f%%",100.*h.expected);
    }
    fit(g,measured,523,464,84,14,paper,true);
    fit(g,applied,714,464,92,14,paper,true);
    if(!legend)return;
    const wchar_t* names[]={L"Storm",L"Character",L"Override",L"Warning",L"Recovered"};
    const float xs[]={36,188,358,530,691};
    for(unsigned i=0;i<5;++i){
        event_mark(g,1u<<i,xs[i],497);
        text(g,names[i],xs[i]+10,488,12,muted);
    }
}
static void timeline_strip(Graphics& g,const HudState& s){
    constexpr float x=63,right=805,top=385,bottom=438;
    const Color jade(255,113,239,217), amber(255,255,197,114);
    stroke(g,22,354,822,354,lineColor);
    illuminated::star(g,33,368,4,jade);
    text(g,L"WIND   /   60 SEC",45,358,13,paper,true);
    stroke(g,222,368,249,368,jade,2.4f);
    text(g,(L"Applied   "+pct(s.wind.actual)).c_str(),255,358,13,jade,true);
    Pen guide(amber,1.7f);guide.SetDashStyle(DashStyleDash);
    g.DrawLine(&guide,391,368,418,368);
    text(g,(L"Target   "+pct(s.wind.target)).c_str(),424,358,13,amber,true);
    fit(g,controller_label(s),555,358,257,13,s.overrides?amber:muted,true);
    rect(g,x,top-2,right-x,bottom-top+4,Color(220,5,20,23));
    for(int i=0;i<3;++i){
        const float y=top+i*(bottom-top)*.5f;
        stroke(g,x,y,right,y,Color(100,98,144,138),.9f);
        fit(g,pct(100-i*50),21,y-8,36,11,muted,true);
    }
    for(int i=0;i<=6;++i){
        const float at=x+(right-x)*i/6.f;
        stroke(g,at,top,at,bottom+3,Color(100,114,163,152),.9f);
        const auto label=i==6?std::wstring(L"Now"):L"-"+std::to_wstring(60-i*10)+L"s";
        text(g,label.c_str(),at-15,442,11,i==6?jade:muted);
    }
    if(!s.timeline || !s.timeline->size){
        fit(g,L"Waiting for wind samples",x+265,401,230,14,muted);
        return;
    }
    const auto& t=*s.timeline;
    std::array<PointF,WindTimeline::capacity+2> line{},target{};
    int n=0;
    LinearGradientBrush shade(PointF(x,top),PointF(x,bottom+1),Color(104,63,214,193),Color(14,69,218,183));
    Pen glow(Color(45,73,255,221),5.5f),ink(jade,2.f);
    ink.SetLineJoin(LineJoinRound);
    auto segment=[&]{
        if(n>1){
            line[n]={line[n-1].X,bottom+1};line[n+1]={line[0].X,bottom+1};
            g.FillPolygon(&shade,line.data(),n+2);
            g.DrawLines(&glow,line.data(),n);
            g.DrawLines(&ink,line.data(),n);
            g.DrawLines(&guide,target.data(),n);
        }else if(n)illuminated::diamond(g,line[0].X,line[0].Y,2,2,jade);
        n=0;
    };
    auto level=[](int p){return 438.f-53.f*std::clamp(p,0,100)/100.f;};
    for(unsigned i=0;i<t.size;++i){
        const auto& q=t.at(i);
        if(t.stamp-q.at>WindTimeline::window)continue;
        const float at=right-(right-x)*float(t.stamp-q.at)/WindTimeline::window;
        if(!q.join || !q.valid)segment();

        if(!q.valid)continue;
        if(q.overrideActive)stroke(g,at,top-3,at,top-1,amber,3.4f);
        line[n]={at,level(q.applied)};target[n]={at,level(q.target)};++n;
    }
    segment();
    // Repaint markers above the traces. Offset simultaneous events into
    // separate lanes. The bit set in each bucket also survives a short gap.
    for(unsigned i=0;i<t.size;++i){
        const auto& q=t.at(i);
        if(!q.events || t.stamp-q.at>WindTimeline::window)continue;
        const float at=right-(right-x)*float(t.stamp-q.at)/WindTimeline::window;
        int lane=0;
        for(unsigned bit:{Failure,Restored,ActorSwap,StormStart,OverrideStart}){
            if(!(q.events&bit))continue;
            const float y=top+5+10.f*lane++;
            SolidBrush dot(Color(235,7,27,30));
            g.FillEllipse(&dot,at-5,y-5,10.f,10.f);
            event_mark(g,bit,at,y);
        }
    }
    const auto& live=t.at(t.size-1);
    if(live.valid){
        const float y=level(live.applied);
        panel_art::bloom(g,right,y,8.f,jade,115.f);
        illuminated::diamond(g,right,y,4.5f,5.f,jade);
        illuminated::diamond(g,right,y,2.f,2.5f,paper);
    }
}
