#include "wind_core.hpp"
#include "hud.hpp"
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
int wmain(int argc,wchar_t** argv) {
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
    check(hud_motion(0,0,true).alpha==0&&hud_motion(0,0,true).offset==1,"welcome starts offscreen and transparent");
    check(hud_motion(520,520,true).alpha==1,"welcome finishes entrance");
    check(hud_motion(4200,4200,true).alpha==1,"welcome stays readable before exit");
    check(hud_motion(4800,4800,true).finished&&hud_motion(4800,4800,true).alpha==0,"welcome finishes exit");
    check(!hud_motion(20000,0,false).finished&&hud_motion(20000,0,false).alpha==1,"held key keeps slider visible");
    check(hud_motion(1950,1950,false).finished,"slider closes after release");
    float previous=0;for(int t=0;t<=520;++t){const auto m=hud_motion(static_cast<float>(t),static_cast<float>(t),true);check(m.alpha>=previous&&m.offset>=0&&m.offset<=1,"welcome enters smoothly without overshoot");previous=m.alpha;}
    previous=1;for(int t=4200;t<=4800;++t){const auto m=hud_motion(static_cast<float>(t),static_cast<float>(t),true);check(m.alpha<=previous&&m.alpha>=0,"welcome exits smoothly without overshoot");previous=m.alpha;}
    Gdiplus::GdiplusStartupInput gdip_input;ULONG_PTR gdip_token=0;
    check(Gdiplus::GdiplusStartup(&gdip_token,&gdip_input,nullptr)==Gdiplus::Ok,"GDI+ init");
    HudState preview;
    preview.wind.actual=35;preview.wind.target=35;preview.wind.preference=35;
    for(bool welcome:{false,true})for(int width:{510,680,906,1020}) {
        const int height=width*156/680;
        std::vector<BYTE> pixels(static_cast<size_t>(width)*height*4,0);
        {
            Gdiplus::Bitmap frame(width,height,width*4,PixelFormat32bppPARGB,pixels.data());
            Gdiplus::Graphics g(&frame);g.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
            g.Clear(Gdiplus::Color(0,0,0,0));g.ScaleTransform(width/680.0f,height/156.0f);
            preview.startup=welcome;paint_hud(g,preview);
        }
        size_t visible=0;for(size_t i=3;i<pixels.size();i+=4)if(pixels[i]>128)++visible;
        printf("HUD pixel buffer %dx%d: %zu visible pixels\n",width,height,visible);
        check(visible>static_cast<size_t>(width)*height/2,"layered HUD backing buffer has visible alpha");
    }
    Gdiplus::GdiplusShutdown(gdip_token);
    preview.startup=false;
    if(argc>1)check(save_hud_preview(argv[1],preview),"HUD preview renders");
    preview.startup=true;
    if(argc>2)check(save_hud_preview(argv[2],preview),"Welcome preview renders");
    printf("PASS: %d checks (50,000 randomized native-path comparisons, gates, config, HUD).\n",checks);
    return 0;
}
