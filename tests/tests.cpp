#include "wind_core.hpp"
#include "hud.hpp"
#ifdef KDW_PACKED_VALLEY
#include "valley_resource.hpp"
#endif
#include "wind_thunk.hpp"
#include "hud_motion.hpp"
#include <cstdio>
#include <limits>
#include <random>
#include <cstdlib>

static int checks=0;
struct Registers {std::uint64_t gpr[8];float xmm[6][4];};
extern "C" float KilroyFakeGetter(void*);
extern "C" void KilroyProbe(Registers*,float*,int);
static void check(bool condition,const char* message) { ++checks;if(!condition){fprintf(stderr,"FAIL: %s\n",message);std::exit(1);} }
// Use the same retained DIB for the entire sequence. Text and gauges must
// remain byte-identical even when several moving strokes overlap between paints.
template<class Render> static void check_panel_motion(const Render& render){
    using namespace kilroy;
    HudSurface surface;
    HudState view;
    view.wind.actual=35;
    check(!surface.animate(view.wind,view.motion),"no animation without a surface");
    check(surface.resize(noticeWidth,noticeHeight) && surface.paint(view) &&
          !surface.animate(view.wind,view.motion),"a compact notice cannot receive an F10 frame");
    view.panel=true;
    // At miniature scale the old dirty rectangles erased neighbouring
    // glyph pixels. Check the fallback and restoration after enlargement.
    view.wind.mode=Mode::Adaptive;
    view.wind.field={FieldStatus::Live,65,Weather::Storm};
    check(surface.resize(100,41) && surface.paint(view) && !surface.can_animate(),
          "miniature panel redraws completely");
    const std::vector<BYTE> mini(surface.pixels(),surface.pixels()+100*41*4);
    check(!surface.animate(view.wind,{.6f,.8f,1}) && std::equal(mini.begin(),mini.end(),surface.pixels()),
          "no partial erase on miniature displays");
    view.motion={.6f,.8f,1};
    check(surface.paint(view) && !std::equal(mini.begin(),mini.end(),surface.pixels()),
          "miniature animation still advances by full paints");
    check(surface.resize(558,229) && surface.paint(view) && surface.can_animate(),
          "restore animation cache on a larger window");
    auto invalid=view.motion;
    invalid.time=std::numeric_limits<float>::quiet_NaN();
    check(!surface.animate(view.wind,invalid) && !surface.can_animate() &&
          !surface.animate(view.wind,view.motion),"failed animation requires fresh content");
    check(surface.paint(view) && surface.animate(view.wind,view.motion),
          "full repaint restores animation after failure");
    view.motion.power=std::numeric_limits<float>::infinity();
    check(!surface.paint(view) && !surface.can_animate(),"invalid full paint leaves no resumable frame");
    for(int height:{1080,1440,2160}){
        const auto l=hud_layout(height==1440?5120:height*16/9,height,96,true,hud_motion(800,800,false));
        check(surface.resize(l.width,l.height) && !surface.animate(view.wind,view.motion),
              "resized surface needs an initial full paint");
        const float sx=float(l.width)/panelWidth,sy=float(l.height)/panelHeight;
        const auto bytes=size_t(l.width)*l.height*4;
        // Allow two logical pixels for fractional scales and antialiased edges.
        const auto compare=[&](const BYTE* base,const BYTE* current,bool returning){
            size_t changed=0,sampled=0;
            bool spill=false;
            for(int y=0;y<l.height;++y){
                const float v=(y+.5f)/sy-crestPad;
                const auto box=panorama_rect(view.motion.cinematic);
                const bool strip=v>=box.y-2 && v<box.y+box.height()+2;
                const int row=y*l.width*4;
                if(!strip){
                    if(!returning && std::memcmp(base+row,current+row,4*l.width)!=0)spill=true;
                    continue;
                }
                const int left=int((box.x-2)*sx);
                const int right=int(std::ceil((box.x+box.width()+2)*sx));
                if(!returning){
                    if(std::memcmp(base+row,current+row,4*left)!=0 ||
                       std::memcmp(base+row+4*right,current+row+4*right,4*(l.width-right))!=0)spill=true;
                }
                for(int x=left;x<right;++x){
                    ++sampled;
                    const int offset=row+4*x;
                    for(int channel=0;channel<4;++channel){
                        const int p=offset+channel;
                        if(std::abs(int(base[p])-current[p])>5){++changed;break;}
                    }
                }
            }
            if(returning)check(changed*400<sampled,"revisiting a phase leaves no accumulated streaks");
            else check(!spill && changed>12,"animation advances only within the center illustration");
        };
        auto sequence=[&](Mode mode,unsigned mask){
            WindSettings settings;settings.mode=mode;settings.manual=.35f;
            const WeatherSample sample{80,mask,true};
            const auto command=response(settings,true,sample,100);
            view.wind=wind_display(settings,field_state(sample,100),command,command.target,true,false);
            view.motion.flow=.09f;view.motion.time=.16f;view.motion.power=command.target;
            const auto original=view.motion;
            check(surface.paint(view),"full F10 animation baseline");
            const std::vector<BYTE> baseline(surface.pixels(),surface.pixels()+bytes);
            view.motion.flow=.41f;view.motion.time=.53f;
            const auto next=render(view,l.width,l.height);
            check(surface.animate(view.wind,view.motion),"incremental F10 animation");
            compare(baseline.data(),surface.pixels(),false);
            compare(next.data(),surface.pixels(),true);
            for(int i=0;i<8;++i){
                view.motion.flow=float(i)/8;view.motion.time=float(7-i)/8;
                check(surface.animate(view.wind,view.motion),"repaint moving illustration");
            }
            check(surface.animate(view.wind,original),"restore original animation phase");
            compare(baseline.data(),surface.pixels(),true);
        };
        for(bool wide:{false,true}){
            view.motion.cinematic=wide;
            for(unsigned mask:{32u,16u,8u,4u,1u,2u,65u})sequence(Mode::Adaptive,mask);
            auto flip=view.motion;flip.cinematic=!wide;
            check(!surface.animate(view.wind,flip),"layout change requires full paint");
        }
        view.motion.cinematic=false;
        for(Mode mode:{Mode::Manual,Mode::Serenity,Mode::Vanilla})sequence(mode,32u);
    }
}
static void check_panel_clock(){
    using namespace kilroy;
    WindDisplay v;
    v.actual=35;v.target=100;
    PanelClock slow,fast;
    check(!slow.advance(v,0) && !fast.advance(v,0),"panel clock starts anchored");
    check(!slow.advance(v,5000),"sub-tick calls do not redraw or consume elapsed time");
    for(int tick=1;tick<=100;++tick){
        v.actual=tick<=50?35:90;
        check(fast.advance(v,tick*10000ULL),"smooth frame step");
        if(!(tick%5))check(slow.advance(v,tick*10000ULL),"slow frame step");
        if(tick==50)check(std::abs(fast.frame().flow-(.038f+.346f*.35f)*.5f)<1.e-5f,
                          "flow follows the applied percentage instead of target");
        if(tick==51)check(fast.frame().power>.35f && fast.frame().power<.45f,
                          "wind change eases in without an instant speed jump");
    }
    check(std::abs(slow.frame().flow-fast.frame().flow)<1.e-5f &&
          std::abs(slow.frame().time-fast.frame().time)<1.e-5f,
          "elapsed time drives both phases at different presentation rates");
    const float phase=fast.frame().flow;
    fast.pause();
    check(!fast.advance(v,90000000) && fast.frame().flow==phase,"no hidden-panel catch-up");
    check(fast.advance(v,200000000) && fast.frame().flow-phase<.02f,"long stall is capped");
    check(!fast.advance(v,2000),"clock rollback rebases");
    uint64_t stamp=2000;
    auto stopped=[&](WindDisplay sample){
        const auto saved=fast.frame();
        stamp+=16000;
        check(!fast.advance(sample,stamp) && fast.frame().flow==saved.flow && fast.frame().time==saved.time,
              "unavailable and stationary states freeze motion");
    };
    auto gate=v;gate.actual=0;stopped(gate);
    gate=v;gate.operational=false;stopped(gate);
    gate=v;gate.yielding=true;stopped(gate);
    gate=v;gate.field.status=FieldStatus::Paused;stopped(gate);
    v.mode=Mode::Adaptive;
    for(auto status:{FieldStatus::Stale,FieldStatus::Paused,FieldStatus::Waiting}){
        v.field={status,1,Weather::Rain};stopped(v);
    }
    v.field={FieldStatus::Live,256,Weather::Unknown};stopped(v);
    v.field={FieldStatus::Live,65,Weather::Storm};v.transition=true;stopped(v);v.transition=false;
    check(!fast.advance(v,stamp),"resume anchored to the latest reading");
    bool continuous=true;
    for(unsigned i=0;i<120000;++i){
        const auto f=fast.frame();
        stamp+=16000;
        if(!fast.advance(v,stamp))continuous=false;
        const auto next=fast.frame();
        const float d=next.flow-f.flow;
        if(next.flow<0 || next.flow>=1 || next.time<0 || next.time>=1 ||
           std::abs((d<0?d+1:d)-.016f*(.038f+.346f*.90f))>1.e-5f)continuous=false;
    }
    check(continuous,"long-session wrap stays smooth and bounded");
    // One day at full power = 33,177.6 flow cycles and 10,800 weather
    // cycles. Single-precision feedback used to lose a different fraction
    // of each cycle at different tick rates.
    v.actual=100;
    for(uint64_t step:{16000ULL,32000ULL}){
        PanelClock day;
        const uint64_t base=1ULL<<50;
        day.advance(v,base);
        for(uint64_t tick=step;tick<=86400000000ULL;tick+=step)day.advance(v,base+tick);
        const auto end=day.frame();
        check(end.valid() && end.time==0 && std::abs(end.flow-.6f)<1.e-5f,
              "24-hour panel clock independent of tick rate and starting epoch");
    }
}
static void check_sky(){
    using namespace kilroy;
    constexpr unsigned skyIds[]={32,16,8,4,1,2,64};
    WindDisplay v;v.mode=Mode::Adaptive;v.actual=0;
    for(auto a:skyIds)for(auto b:skyIds){
        SkyClock clock;
        v.field={FieldStatus::Live,a,classify(a)};v.transition=false;
        const auto first=single_sky(unsigned(v.field.kind));
        check(clock.advance(v,0) && clock.frame().layers==first,"start at accepted weather");
        v.field={FieldStatus::Live,b,classify(b)};
        v.transition=true;clock.advance(v,16000);
        check(clock.frame().layers==first,"pending reading cannot replace a confirmed sky");
        v.transition=false;clock.advance(v,32000);
        const auto k=unsigned(v.field.kind);
        check(clock.frame().layers==first,"first changed frame matches original");
        for(int i=1;i<=120;++i){
            const auto old=clock.frame();
            clock.advance(v,32000+16000*i);const auto f=clock.frame();
            check(f.valid() && f.layers[k]>=old.layers[k] && f.layers[k]-old.layers[k]<.017f,
                  "sky transition stays normalised, monotone and smooth");
        }
        check(clock.frame().layers==single_sky(k) && clock.frame().phase>0,"settled at zero wind");
    }
    SkyClock clock;
    uint64_t now=1000000;
    for(int i=0;i<800;++i){
        const auto id=skyIds[i%7];v.field={FieldStatus::Live,id,classify(id)};
        const auto before=clock.frame();clock.advance(v,now+=17000);
        check(clock.frame().valid() && (!before.active || before.layers==clock.frame().layers),
              "interrupted fades restart from visible blend");
        for(int k=0;k<i%17;++k)clock.advance(v,now+=21000);
    }
    const auto old=clock.frame();
    clock.advance(v,now+90000000);
    check(clock.frame().valid() && std::abs(clock.frame().phase-old.phase)<.005f,"bounded stall");
    check(!clock.advance(v,9),"rebase on clock reversal");
    for(auto reason:{1,2,3,4,5,6}){
        WindDisplay gap=v;
        if(reason==1)gap.field.status=FieldStatus::Stale;
        if(reason==2)gap.field.status=FieldStatus::Paused;
        if(reason==3)gap.yielding=true;
        if(reason==4)gap.operational=false;
        if(reason==5)gap.mode=Mode::Manual;
        if(reason==6)gap.field.kind=Weather::Unknown;
        clock.advance(gap,now+=35000);
        check(!clock.frame().active,"unavailable or non-adaptive mode drops previous climate");
        clock.advance(v,now+=22000);
        check(clock.frame().layers==single_sky(unsigned(v.field.kind)),"return has no stale layers");
    }
    PanelFrame corrupt;corrupt.sky={single_sky(5),0,true};
    corrupt.sky.layers[4]=std::numeric_limits<float>::quiet_NaN();
    check(!corrupt.valid(),"reject non-finite weight");
    corrupt.sky.layers[4]=.4f;
    check(!corrupt.valid(),"reject overexposed weight sum");
    clock.reset();check(!clock.frame().active,"hidden menu resets sky");
    puts("PASS: 49 sky pairs, 800 interrupted fades, stationary wind, gaps and recovery");
}
int wmain(int argc,wchar_t** argv) {
    check_panel_clock();check_sky();
#ifdef KDW_PACKED_VALLEY
    {
        using namespace kilroy::valley;
        auto direct=std::make_unique<Atlas>();
        auto loaded=std::make_unique<Atlas>(Atlas::Empty{});
        check(resource::load(*loaded),"embedded atlas present and valid");
        check(direct->regions==loaded->regions,"region mask preserved");
        for(int i=0;i<8;++i)check(direct->maps[i]==loaded->maps[i],"embedded plate matches direct render");
    }
#endif
    using namespace kilroy;float parsed=0;
    check(parse_factor("0.10",parsed)&&parsed==0.1f,"parse default");
    check(parse_factor(" 1.0  ",parsed)&&parsed==1,"parse 100%");
    for(const char* text:{"nan","inf","-0.1","1.01","0.1junk",""," ","0,10","1e999","0x1p-1"})check(!parse_factor(text,parsed),"reject invalid config");
    const float inf=std::numeric_limits<float>::infinity(),nan=std::numeric_limits<float>::quiet_NaN();
    check(std::isinf(scale_input(inf,0.1f)),"infinity preserved");check(std::isnan(scale_input(nan,0.1f)),"NaN preserved");
    check(scale_input(-1,0.1f)==-1,"negative native input preserved");
    check(std::signbit(scale_input(-0.0f,1.0f)),"disabled preserves negative zero");
    check(scale_input(30,0)==0&&scale_input(30,1)==30,"endpoint scaling");
    check(step_factor(0,-1)==0&&step_factor(1,1)==1,"slider limits");
    check(step_factor(0.1f,1)==0.15f&&step_factor(0.1f,-1)==0.05f,"slider steps");
    std::mt19937 random(4071);std::uniform_real_distribution<float> native(-20,80),factor(0,1);
    for(int i=0;i<50000;++i){
        const float a=std::min(60.0f,native(random)),b=native(random),f=factor(random);
        const float first=std::max(0.0f,scale_input(a,f));
        const float second=std::max(first,scale_input(b,f));
        const float expected=std::max(std::max(0.0f,a),b)*f;
        check(std::abs(second-expected)<=0.00002f,"both native paths scale coherently");
        check(std::max(0.0f,scale_input(a,1))==std::max(0.0f,a),"disabled first path unchanged");
    }
    std::vector<std::uint8_t> modern={0xc5,0xf8,0x57,0xc0,0x80,0x78,0x29,0,0x74,5,0xc5,0xfa,0x5f,0xc1,0xc3,0xc5,0xfa,0x5f,0xd1};
    check(base_contract(modern),"modern contract");
    for(std::size_t i=0;i<modern.size();++i){auto bad=modern;bad[i]^=0x01;check(!base_contract(bad),"reject changed instructions");}
    check(!base_contract({0xc5,0xf8}),"reject short read");
    check(second_contract({0xc5,0xea,0x5f,0xc1,0xc3}),"second path contract");
    check(!second_contract({0xc5,0xea,0x5f,0xc2,0xc3}),"reject wrong register");
    auto pair=unpack_pair(sample_pair(25,2.5));check(pair[0]==25&&pair[1]==2.5,"paired telemetry");
    g_kilroy_next=reinterpret_cast<void*>(&KilroyFakeGetter);
    for(float raw:{0.0f,-0.0f,1.0f,25.0f,80.0f,-1.0f,inf,nan})for(float f:{0.0f,0.1f,0.35f,1.0f}){
        float inputs[]={raw,123.0f,456.0f,789.0f};Registers native_regs{},filtered{};
        g_kilroy_factor.store(f);KilroyProbe(&native_regs,inputs,0);KilroyProbe(&filtered,inputs,1);
        check(std::memcmp(native_regs.gpr,filtered.gpr,sizeof native_regs.gpr)==0,"assembly preserves native GPRs and flags");
        const float expected=scale_input(raw,f);native_regs.xmm[0][0]=expected;
        check(std::memcmp(native_regs.xmm,filtered.xmm,sizeof native_regs.xmm)==0,"assembly changes only XMM0 low float");
    }
    check(g_kilroy_hits.load()==32,"assembly counts calls");
    g_kilroy_rise_limit.store(5.85f);
    for(float raw:{0.0f,-0.0f,1.0f,25.0f,80.0f,-1.0f,inf,nan})for(float f:{0.0f,0.1f,0.35f,1.0f}){
        float inputs[]={raw,123.0f,456.0f,789.0f};Registers native_regs{},filtered{};
        g_kilroy_factor.store(f);KilroyProbe(&native_regs,inputs,0);KilroyProbe(&filtered,inputs,1);
        const float expected=scale_input(std::isfinite(raw)&&raw>5.85f?5.85f:raw,f);
        native_regs.xmm[0][0]=expected;
        check(std::memcmp(native_regs.gpr,filtered.gpr,sizeof native_regs.gpr)==0,"capped registers/flags");
        check(std::memcmp(native_regs.xmm,filtered.xmm,sizeof native_regs.xmm)==0,"capped XMM preservation");
        check(g_kilroy_sample.load()==sample_pair(raw,expected),"capped true input and result");
    }
    g_kilroy_rise_limit.store(std::numeric_limits<float>::max());
    Hotkey binding;
    check(parse_hotkey(L" ctrl + Shift + f7 ",binding)&&binding.key==VK_F7&&binding.modifiers==(Control|Shift)&&binding.label==L"Ctrl+Shift+F7","parse modifier chord and readable label");
    for(const wchar_t* value:{L"F0",L"F25",L"Ctrl",L"Ctrl+",L"Ctrl++F7",L"F7+Ctrl",L"Ctrl+Ctrl+F7",L"Alt+F4",L"Ctrl+Alt+Delete",L"Win+F7",L"",L"F7junk"})check(!parse_hotkey(value,binding),"reject invalid or reserved chords");
    for(int i=1;i<=24;++i)check(parse_hotkey(L"F"+std::to_wstring(i),binding)&&binding.key==VK_F1+i-1,"all function keys supported");
    check(parse_hotkey(L"NONE",binding)&&binding.key==0,"disable one binding");
    check(!chord_active(binding,true,0,true,true),"disabled action cannot fire");
    check(parse_hotkey(L"Ctrl+F7",binding),"parse Ctrl F7");
    check(chord_active(binding,true,Control,true,true),"correct chord activates");
    check(!chord_active(binding,true,0,true,true),"missing modifier does not activate");
    check(!chord_active(binding,true,Control|Shift,true,true),"extra modifier does not activate");
    check(!chord_active(binding,true,Control,false,true)&&!chord_active(binding,true,Control,true,false),"focus and disabled-hotkey gates");
    auto bindings=default_bindings();check(unique_bindings(bindings),"defaults unique");
    bindings[More]=bindings[Less];check(!unique_bindings(bindings),"duplicate bindings rejected");
    bindings[More].modifiers=Control;check(unique_bindings(bindings),"different exact chords remain distinct");
    bindings[More]={};bindings[Less]={};check(unique_bindings(bindings),"multiple disabled actions are allowed");
    KeyRepeat repeated;
    check(repeated.press(true,0,true),"key initial press");check(!repeated.press(true,349,true),"hold delay");
    check(repeated.press(true,350,true),"first held repeat");check(!repeated.press(true,449,true),"repeat interval");
    check(repeated.press(true,450,true),"second held repeat");check(!repeated.press(false,451,true),"release resets repeat");
    check(repeated.press(true,452,true),"new press after release");
    KeyRepeat once;check(once.press(true,0)&&!once.press(true,1000),"toggle/reload do not repeat");
    check(hud_motion(0,0,true).alpha==0&&hud_motion(0,0,true).offset==1,"welcome starts lowered and transparent");
    check(hud_motion(420,420,true).alpha==1,"welcome finishes entrance");
    check(hud_motion(1800,1800,true).alpha==1,"welcome stays readable before exit");
    check(hud_motion(2400,2400,true).finished&&hud_motion(2400,2400,true).alpha==0,"welcome finishes exit");
    check(!hud_motion(20000,0,false).finished&&hud_motion(20000,0,false).alpha==1,"held key keeps slider visible");
    check(hud_motion(1950,1950,false).finished,"slider closes after release");
    float previous=0;for(int t=0;t<=520;++t){const auto m=hud_motion(static_cast<float>(t),static_cast<float>(t),true);check(m.alpha>=previous&&m.offset>=0&&m.offset<=1,"welcome enters smoothly without overshoot");previous=m.alpha;}
    previous=1;for(int t=1800;t<=2400;++t){const auto m=hud_motion(static_cast<float>(t),static_cast<float>(t),true);check(m.alpha<=previous&&m.alpha>=0,"welcome exits smoothly without overshoot");previous=m.alpha;}
    const auto fading=hud_motion(1700,1700,false);
    const auto replay=hud_motion(0,0,false,fading.alpha);
    check(replay.alpha==fading.alpha && replay.offset==fading.offset,"keypress reverses exit without snapping");
    check(hud_motion(200,200,false,fading.alpha).alpha==1,"interrupted exit returns to full opacity");
    HudRetry retry;
    uint64_t now=0;
    for(unsigned delay:{125,250,500,1000,1000}){
        check(retry.ready(now),"HUD retries at the deadline");
        retry.failed(now);
        check(!retry.ready(now+delay-1) && retry.ready(now+delay),"HUD backs off, capped at one second");
        now+=delay;
    }
    retry.recovered();
    check(retry.ready(now) && !retry.delay,"successful presentation resets retry delay");
    retry.failed(now);
    check(retry.next==now+125,"new outage starts at the shortest delay");
    const auto steady=hud_motion(800,800,false);
    const auto hd=hud_layout(1920,1080,96,false,steady);
    check(hd.width==noticeWidth && hd.height==noticeHeight && hd.alpha==255,"1080p notice at design size");
    check(hd==hud_layout(1920,1080,96,false,hud_motion(1100,1100,false)),"idle hold reuses identical compositor frame");
    check(hd.width==hud_layout(3840,1080,96,false,steady).width,"ultrawide uses height for scale");
    check(hd.width<hud_layout(1920,1080,144,false,steady).width,"higher DPI increases readable size");
    check(hd.width*2==hud_layout(3840,2160,96,false,steady).width,"4K scales cleanly");
    for(bool panel:{false,true})for(unsigned dpi:{0,96,144,240})
        for(int width:{120,320,800,1280,2560,5120})for(int height:{120,480,720,1080,1440,2160})
            for(auto step:{steady,fading,hud_motion(0,0,true)}){
                const auto l=hud_layout(width,height,dpi,panel,step);
                check(l.x>=0 && l.y>=0 && l.width>0 && l.height>0 && l.x+l.width<=width && l.y+l.height<=height,
                      "HUD stays inside the window throughout the fade");
                check(std::abs(2*l.x+l.width-width)<=1,"HUD remains centered");
            }
    Gdiplus::GdiplusStartupInput gdip_input;ULONG_PTR gdip_token=0;
    check(Gdiplus::GdiplusStartup(&gdip_token,&gdip_input,nullptr)==Gdiplus::Ok,"GDI+ init");
    HudState preview;
    preview.wind.actual=35;preview.wind.target=35;preview.wind.preference=35;
    auto render=[](const HudState& view,int width,int height) {
        std::vector<BYTE> pixels(static_cast<size_t>(width)*height*4,0);
        {
            Gdiplus::Bitmap frame(width,height,width*4,PixelFormat32bppPARGB,pixels.data());
            Gdiplus::Graphics g(&frame);g.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
            g.Clear(Gdiplus::Color(0,0,0,0));
            g.ScaleTransform(float(width)/(view.panel?panelWidth:noticeWidth),float(height)/(view.panel?panelHeight:noticeHeight));
            Gdiplus::Matrix before,after;
            g.GetTransform(&before);
            paint_hud(g,view);
            g.GetTransform(&after);
            check(before.Equals(&after) && g.GetCompositingMode()==Gdiplus::CompositingModeSourceCopy,
                  "crest and body leave caller scale and compositing untouched");
        }
        return pixels;
    };
    // Inspect the premultiplied, transparent DIB rather than the flat PNG preview.
    // The gem is centred, fully visible and leaves the old portrait area empty.
    for(int kind=0;kind<5;++kind){
        auto view=preview;view.panel=kind==2 || kind==4;view.startup=kind==1;
        if(kind>=3){view.wind.operational=false;view.wind.issue=WindIssue::Settings;}
        const int logicalW=view.panel?panelWidth:noticeWidth,logicalH=view.panel?panelHeight:noticeHeight;
        for(int size:{75,100,125,133,150,200}){
            const int w=size==133?5120:size==75?logicalW*3/4+16:1920;
            const int h=size==133?1440:size==200?2160:1080;
            const auto l=hud_layout(w,h,size==133?96:96*size/100,view.panel,steady);
            const float sx=float(l.width)/logicalW,sy=float(l.height)/logicalH;
            const auto pixels=render(view,l.width,l.height);
            check(h-l.y-l.height==std::lround(90.f*sx),"crest preserves bottom anchor");
            int ink=0;bool clipped=false,spill=false;
            for(int y=0;y<int((crestPad+3)*sy);++y)for(int x=0;x<l.width;++x){
                if(!pixels[4*(y*l.width+x)+3])continue;
                ++ink;
                if(y==0)clipped=true;
                if(std::abs(x+.5f-l.width*.5f)>134*sx+1)spill=true;
            }
            check(!clipped && !spill && ink>400*sx*sy,"central illuminated seal with empty side margins");
            const int middle=(int((crestPad+3)*sy)*l.width+l.width/2)*4;
            check(pixels[middle+3]>225 && pixels[middle+1]>100,"gem remains visible");
            int left=0,right=0;
            for(int y=0;y<int(crestPad*sy);++y)for(int x=0;x<l.width;++x){
                if(pixels[4*(y*l.width+x)+3]<100)continue;
                const float offset=(x+.5f-l.width*.5f)/sx;
                if(offset < -30)++left;
                if(offset > 30)++right;
            }
            check(left>150*sx*sy && right>150*sx*sy,"both gold wings are visible");
        }
    }
    for(bool welcome:{false,true})for(int width:{444,592,888,1184}) {
        const int height=width*noticeHeight/noticeWidth;
        preview.startup=welcome;
        const auto pixels=render(preview,width,height);
        size_t visible=0;for(size_t i=3;i<pixels.size();i+=4)if(pixels[i]>128)++visible;
        printf("HUD pixel buffer %dx%d: %zu visible pixels\n",width,height,visible);
        check(visible>static_cast<size_t>(width)*height/2,"layered HUD backing buffer has visible alpha");
    }
    HudState weather;
    weather.wind.mode=Mode::Adaptive;
    weather.wind.field={FieldStatus::Live,1,Weather::Rain};
    weather.wind.actual=42;weather.wind.target=58;weather.wind.preference=15;
    weather.wind.weather_hint=L"Rain is lifting the wind";
    auto showsHint=[&](HudState view) {
        const int w=view.panel?panelWidth:noticeWidth,h=view.panel?panelHeight:noticeHeight;
        const auto pixels=render(view,w,h);
        auto baseline=view.wind;baseline.weather_hint=nullptr;
        check(!(baseline==view.wind),"new hint invalidates cached HUD pixels");
        view.wind=baseline;
        return pixels!=render(view,w,h);
    };
    check(showsHint(weather),"Adaptive shows a weather hint");
    auto probe=weather;probe.panel=true;check(showsHint(probe),"panel shows a weather hint");
    probe=weather;probe.startup=true;check(!showsHint(probe),"initializing hides weather hints");
    const auto card=render(probe,noticeWidth,noticeHeight);
    probe.wind={};probe.wind.actual=0;probe.wind.mode=Mode::Vanilla;
    check(card==render(probe,noticeWidth,noticeHeight),"initializing hides wind percentage and mode");
    for(bool large:{false,true}){
        probe.panel=large;probe.startup=!large;
        const int w=large?panelWidth:noticeWidth,h=large?panelHeight:noticeHeight;
        auto px=render(probe,w,h);
        auto alpha=[&](int x){return px[4*((h/2)*w+x)+3];};
        check(alpha(3)>alpha(1) && alpha(1)>0 && alpha(3)<180,"soft outside border shadow");
    }
    probe=weather;probe.wind.mode=Mode::Manual;check(!showsHint(probe),"Manual keeps its own description");
    probe.wind.automatic=true;check(showsHint(probe),"Auto can show its weather hint");
    probe=weather;probe.wind.operational=false;check(!showsHint(probe),"blocker takes priority");
    probe=weather;probe.wind.yielding=true;check(!showsHint(probe),"override takes priority");
    probe=weather;probe.wind.transition=true;check(!showsHint(probe),"transition takes priority");
    probe=weather;probe.wind.field.status=FieldStatus::Paused;check(!showsHint(probe),"pause takes priority");
    probe=weather;probe.panel=true;probe.wind.operational=false;probe.wind.issue=WindIssue::Settings;
    const auto generic=render(probe,panelWidth,panelHeight);
    probe.wind.notice=ProfileNotice::StartupRetry;
    const auto locked=render(probe,panelWidth,panelHeight);
    probe.wind.notice=ProfileNotice::StartupInvalid;
    const auto invalid=render(probe,panelWidth,panelHeight);
    check(invalid!=locked && invalid!=generic && locked!=generic,"F10 distinguishes inaccessible and invalid INIs");

    // Exercise the same DIB that production passes to the compositor. No
    // visible window or externally owned HWND is involved in these checks.
    const auto gdiCount=[](){GdiFlush();return GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);};
    const auto before=gdiCount();
    check_panel_motion(render);
    {
        HudSurface surface;
        check(!surface.fits(0,0) && !surface.paint(preview),"empty surface cannot paint");
        check(surface.resize(noticeWidth,noticeHeight) && surface.paint(preview),"paint retained notice");
        const auto* first=surface.pixels();
        const auto dc=surface.dc();
        check(first && dc && surface.resize(noticeWidth,noticeHeight) && first==surface.pixels() && dc==surface.dc(),
              "unchanged size reuses bitmap and DC");
        const std::vector<BYTE> notice(first,first+noticeWidth*noticeHeight*4);
        check(!surface.resize(-1,100) && !surface.resize(100,0) &&
              !surface.resize(INT_MAX,INT_MIN) && !surface.resize(panelWidth*2+1,panelHeight),
              "reject invalid, overflowing and oversized surfaces");
        check(surface.fits(noticeWidth,noticeHeight) && first==surface.pixels() &&
              std::equal(notice.begin(),notice.end(),surface.pixels()),"failed resize retains all existing pixels");
        for(int i=0;i<256;++i){
            const bool panel=(i%2)==0;
            const auto layout=hud_layout(5120,(i%3+1)*720,96,panel,steady);
            check(surface.resize(layout.width,layout.height) && surface.dc()==dc,"resize retained DC");
            if(i<12){
                auto view=weather;view.panel=panel;view.wind.actual=i%4?100:0;
                check(surface.paint(view),"paint resized HUD");
                // Probe inside solid gauge fills, away from antialiased glyph
                // edges that can vary between independent GDI+ rasterizations.
                const int x=panel?700*layout.width/panelWidth:250*layout.width/noticeWidth;
                const int y=(crestPad+(panel?185:76))*layout.height/(panel?panelHeight:noticeHeight);
                const auto* pixels=surface.pixels();
                const auto* gauge=pixels+4*(y*layout.width+x);
                check(!pixels[3] && gauge[3]>=250 && (gauge[1]>170)==(view.wind.actual==100),
                      "resized HUD has transparent corners and the expected gauge fill");
            }
        }
    }
    check(gdiCount()==before,"surface destruction releases DC and every selected bitmap");
    {
        const auto module=GetModuleHandleW(nullptr);
        const auto originalDpi=GetThreadDpiAwarenessContext();
        WNDCLASSW collision{};collision.lpfnWndProc=DefWindowProcW;
        collision.hInstance=module;collision.lpszClassName=L"KilroyDynamicWindHUD";
        check(RegisterClassW(&collision)!=0,"register private test class");
        {
            Hud hud;
            check(!hud.init(module) && !hud.init(module),"class collision fails closed across retries");
            check(AreDpiAwarenessContextsEqual(originalDpi,GetThreadDpiAwarenessContext()),"failed init restores DPI");
            check(UnregisterClassW(collision.lpszClassName,module),"failed init leaves other class intact");
            check(hud.init(module) && hud.init(module) && !hud.visible(),"recover hidden HUD and repeat init safely");
            hud.show(100);hud.tick(nullptr,300);hud.dismiss();
            check(!hud.visible(),"a requested HUD is not visible without an active presentation");
        }
        check(AreDpiAwarenessContextsEqual(originalDpi,GetThreadDpiAwarenessContext()),"HUD destructor restores DPI");
        Hud next;
        check(next.init(module),"new HUD can register after previous cleanup");
    }
    Gdiplus::GdiplusShutdown(gdip_token);
    preview.startup=false;
    if(argc>1)check(save_hud_preview(argv[1],preview),"HUD preview renders");
    preview.startup=true;
    if(argc>2)check(save_hud_preview(argv[2],preview),"Welcome preview renders");
    if(argc>3)check(save_hud_preview(argv[3],weather),"Adaptive preview renders");
    weather.panel=true;
    if(argc>4)check(save_hud_preview(argv[4],weather),"Panel preview renders");
    printf("PASS: %d checks (50,000 randomized native-path comparisons, gates, config, HUD).\n",checks);
    return 0;
}
