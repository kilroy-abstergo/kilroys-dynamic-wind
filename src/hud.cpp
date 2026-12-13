#include "hud.hpp"
#include "version.h"
#include "hud_motion.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include <cstdio>

namespace kilroy {
using namespace Gdiplus;
static void text(Graphics& g, const wchar_t* value, float x, float y, float size, Color color, bool bold = false) {
    Font font(L"Segoe UI", size, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
    SolidBrush brush(color);
    StringFormat format; format.SetFormatFlags(StringFormatFlagsNoWrap);
    g.DrawString(value, -1, &font, PointF(x,y), &format, &brush);
}
constexpr int panelWidth = 744;
constexpr int panelHeight = 277;
static const Color paper(255,240,235,217), muted(255,186,191,179), lineColor(255,67,75,71);
static const wchar_t* const titles[] = {L"Adaptive", L"Manual", L"Serenity", L"Vanilla"};
static Color accent(Mode mode) {
    const Color colors[] = {Color(255,129,219,191),Color(255,240,191,113),Color(255,182,183,238),Color(255,182,201,216)};
    return colors[static_cast<unsigned>(mode)];
}
static void rect(Graphics& g, float x,float y,float w,float h,Color c) {
    SolidBrush b(c); g.FillRectangle(&b,x,y,w,h);
}
static void stroke(Graphics& g, float x,float y,float xx,float yy,Color c,float width=1) {
    Pen p(c,width); g.DrawLine(&p,x,y,xx,yy);
}
static std::wstring pct(int value) { return std::to_wstring(value)+L"%"; }
static void fit(Graphics& g,const std::wstring& value,float x,float y,float width,float size,Color color) {
    Font font(L"Segoe UI",size,FontStyleRegular,UnitPixel); RectF bounds;
    g.MeasureString(value.c_str(),-1,&font,PointF(0,0),&bounds);
    text(g,value.c_str(),x,y,bounds.Width>width?size*width/bounds.Width:size,color);
}
static void display_type(Graphics& g,const wchar_t* value,float x,float y,float size,Color color) {
    Font font(L"Georgia",size,FontStyleRegular,UnitPixel); SolidBrush b(color);
    g.DrawString(value,-1,&font,PointF(x,y),&b);
}
static void frame(Graphics& g,int w,int h) {
    const float r=static_cast<float>(w-6), b=static_cast<float>(h-6);
    PointF corners[]={{17,6},{r-11,6},{r,17},{r,b-11},{r-11,b},{17,b},{6,b-11},{6,17}};
    GraphicsPath border; border.AddPolygon(corners,8);
    LinearGradientBrush wash(Point(0,0),Point(w,h),Color(251,33,40,41),Color(251,15,23,25));
    g.FillPath(&wash,&border); Pen edge(Color(240,113,110,91),1); g.DrawPath(&edge,&border);
    stroke(g,19,6.5f,120,6.5f,Color(255,212,184,123),1.5f);
}
static const wchar_t* headline(const WindDisplay& v) {
    if (!v.operational) return L"Wind inactive";
    if(v.yielding)return L"Native wind";
    if (v.field.status==FieldStatus::Paused) return L"World paused";
    switch(v.mode) {
    case Mode::Manual: return L"Wind control";
    case Mode::Serenity: return L"Quiet air";
    case Mode::Vanilla: return L"Native wind";
    default: {
        const wchar_t* weather[]={L"Awaiting weather",L"Clear skies",L"Cloud cover",L"Fog",L"Windy",L"Rain",L"Snow",L"Storm"};
        return weather[static_cast<unsigned>(v.field.kind)];
    }}
}
static const wchar_t* detail(const WindDisplay& v) {
    if (!v.operational) return issue_hint(v.issue);
    if(v.yielding)return L"Weather override active. Scaling paused.";
    if(v.transition)return L"Waiting for a stable weather reading.";
    if (v.field.status==FieldStatus::Paused) return L"Native wind until play resumes";
    switch(v.mode) {
    case Mode::Manual: return v.automatic?L"Auto is waiting for field weather":L"Player-set strength";
    case Mode::Serenity: return L"Gentle gusts at a fixed strength";
    case Mode::Vanilla: return L"The game controls the wind";
    default:
        if (v.field.status==FieldStatus::Stale) return L"Reading expired. Using native wind.";
        switch(v.field.kind) {
        case Weather::Sunny: return L"Using your calm wind preference";
        case Weather::Cloudy: return L"Cloud lift from your Response settings";
        case Weather::Fog: return L"Fog lift from your Response settings";
        case Weather::Rain: return L"Rain lift from your Response settings";
        case Weather::Storm: return L"Storms keep full native gust strength";
        case Weather::Snow: return L"Snow lift from your Response settings";
        case Weather::Windy: return L"Wind-only weather keeps full native wind";
        default: return v.field.mask?L"Unknown flags. Using native wind.":L"No reading. Using native wind.";
        }
    }
}
// Four silhouettes keep modes recognizable without colour.
static void emblem(Graphics& g,Mode mode,float x,float y,float size,Color c) {
    auto matrix=g.Save(); g.TranslateTransform(x,y); g.ScaleTransform(size/20,size/20);
    Pen p(c,1.6f); p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound); SolidBrush ink(c);
    switch(mode) {
    case Mode::Adaptive:
        g.DrawArc(&p,1,1,18,18,130,260); g.DrawLine(&p,4,12,9,12);g.DrawLine(&p,9,12,12,6);g.DrawLine(&p,12,6,14,10);g.DrawLine(&p,14,10,19,10);break;
    case Mode::Manual:
        for(int i=0;i<3;++i){int yy=4+i*6,knob=i==1?6:13;g.DrawLine(&p,1,yy,19,yy);g.FillRectangle(&ink,knob-1,yy-2,3,5);}break;
    case Mode::Serenity:
        for(int i=0;i<2;++i)g.DrawBezier(&p,1,7+i*6,6,-1+i*6,13,15+i*6,19,6+i*6);break;
    case Mode::Vanilla: {
        g.DrawEllipse(&p,2,2,16,16); Point pts[]={{14,5},{11,12},{6,15},{9,8}};g.FillPolygon(&ink,pts,4);break;
    }}
    g.Restore(matrix);
}
static void weather_art(Graphics& g,Weather w,Color c) {
    // Horizon engraving sits behind the weather symbol on the right of the field card.
    Pen ridge(Color(190,89,145,129),1.3f),distant(Color(130,88,122,117),1);
    for(int i=0;i<4;++i) {
        int y=157+i*5;
        g.DrawBezier(&distant,174,y,219,y-18,238,y+11,286,y-5);
        g.DrawBezier(&ridge,286,y-5,327,y-23,346,y-6,387,y-20);
        g.DrawBezier(&distant,387,y-20,431,y-28,447,y-5,479,y-17);
    }
    auto transform=g.Save();g.TranslateTransform(424.f,86.f);
    Pen p(c,2);p.SetStartCap(LineCapRound);p.SetEndCap(LineCapRound);
    if (w==Weather::Sunny) {
        g.DrawEllipse(&p,5,9,18,18);
        for(int i=0;i<8;++i){auto rot=g.Save();g.TranslateTransform(14.f,18.f);g.RotateTransform(float(i*45));g.DrawLine(&p,0,-14,0,-18);g.Restore(rot);}
    } else if (w==Weather::Fog || w==Weather::Windy || w==Weather::Unknown) {
        for(int i=0;i<3;++i)g.DrawBezier(&p,2-i*2,10+i*7,12,5+i*7,19,14+i*7,30+i*2,8+i*7);
    } else {
        g.DrawBezier(&p,0,20,-6,10,3,8,7,9);
        g.DrawBezier(&p,7,9,12,-4,26,0,26,10);
        g.DrawBezier(&p,26,10,39,8,40,23,29,23);g.DrawLine(&p,29,23,1,23);
        if(w==Weather::Storm){Point pts[]={{16,21},{9,32},{16,31},{12,40},{24,26},{17,27}};SolidBrush ink(c);g.FillPolygon(&ink,pts,6);}
        if(w==Weather::Rain||w==Weather::Snow)for(int i=0;i<3;++i) {
            int xx=6+i*10;g.DrawLine(&p,xx,29,xx-3,34);if(w==Weather::Snow)g.DrawLine(&p,xx-4,30,xx+1,33);
        }
    }
    g.Restore(transform);
}
static void mode_art(Graphics& g,const WindDisplay& v,Color c) {
    if(v.mode==Mode::Adaptive){weather_art(g,v.field.kind,c);return;}
    Pen fine(c,1.4f),ghost(Color(155,c.GetR(),c.GetG(),c.GetB()),1);
    if(v.mode==Mode::Manual) {
        for(int i=0;i<21;++i){int x=183+i*14;g.DrawLine(&ghost,x,160,x,160-(i%5?5:12));}
        int knob=183+280*v.preference/100;g.DrawLine(&fine,183,143,463,143);rect(g,float(knob)-2,137,5,13,c);
    } else if(v.mode==Mode::Serenity) {
        for(int i=0;i<4;++i)g.DrawBezier(i?&ghost:&fine,177,150+i*5,273,105+i*7,346,189+i*3,476,143+i*5);
    } else {
        for(int i=0;i<3;++i)g.DrawLine(&ghost,185,157+i*4,465,143+i*5);
        emblem(g,Mode::Vanilla,431,85,32,c);
    }
}
static void gauge(Graphics& g,float x,float y,float w,const WindDisplay& v,Color c) {
    rect(g,x,y,w,5,lineColor);rect(g,x,y,w*v.actual/100,5,c);
    const float end=x+w*v.target/100;PointF mark[]={{end-3,y-5},{end+3,y-5},{end,y-1}};
    SolidBrush b(paper);g.FillPolygon(&b,mark,3);
}
static void key_hint(Graphics& g,const std::wstring& key,const wchar_t* action,float x,float y,float width) {
    fit(g,key+L"   "+action,x,y,width,12,muted);
}
static void full_panel(Graphics& g,const HudState& s) {
    const auto& v=s.wind;const auto c=accent(v.mode);
    frame(g,panelWidth,panelHeight);
    display_type(g,L"Kilroy’s Dynamic Wind",22,14,20,paper);
    text(g,L"v" KILROY_WIDE(KILROY_VERSION) L"   /   BUILD " KILROY_WIDE(KILROY_BUILD_STRING),582,22,12,muted);
    stroke(g,22,48,722,48,lineColor);
    for(unsigned i=0;i<4;++i) {
        const Mode m=static_cast<Mode>(i);const float y=58.f+i*36;const bool selected=m==v.mode;
        if(selected){rect(g,22,y,132,32,Color(255,48,58,57));rect(g,22,y,3,32,c);}
        emblem(g,m,32,y+8,16,selected?c:muted);
        text(g,titles[i],55,y+5,15,selected?paper:muted,selected);
    }
    rect(g,166,61,318,137,Color(255,31,42,43));
    stroke(g,166,61,484,61,c,1);
    const wchar_t* eyebrow[]={L"ADAPTIVE   /   FIELD WEATHER",L"MANUAL   /   FINE CONTROL",L"SERENITY   /   PRESET",L"VANILLA   /   COMPARISON"};
    text(g,!v.operational ? L"NATIVE WIND   /   CHECK SETUP" : v.mode==Mode::Adaptive && v.pace ? (v.pace==1?L"ADAPTIVE   /   STEADY":L"ADAPTIVE   /   CINEMATIC"):eyebrow[static_cast<unsigned>(v.mode)],178,70,11,c,true);
    mode_art(g,v,c);
    display_type(g,headline(v),177,89,27,paper);
    fit(g,detail(v),178,174,298,12,muted);
    text(g,L"APPLIED WIND",505,65,11,muted,true);
    display_type(g,pct(v.actual).c_str(),501,78,43,paper);
    gauge(g,508,141,206,v,c);
    text(g,(L"Target   "+pct(v.target)).c_str(),505,152,14,paper,true);
    std::wstring sub;
    if(v.mode==Mode::Adaptive)sub=L"Calm preference   "+pct(v.preference);
    else if(v.mode==Mode::Manual)sub=L"Your setting   "+pct(v.preference);
    else if(v.mode==Mode::Serenity)sub=L"Preset strength   8%";
    else if(v.resumeAuto)sub=L"Resume   Auto";
    else sub=std::wstring(L"Resume   ")+titles[static_cast<unsigned>(v.resume)];
    fit(g,sub,505,176,213,13,muted);
    stroke(g,22,207,722,207,lineColor);
    if(s.keys_enabled) {
        const auto& k=s.keys;
        key_hint(g,k[Less].label+L" / "+k[More].label,v.mode==Mode::Adaptive?L"Calm preference":v.mode==Mode::Manual?L"Wind strength":L"Set manual wind",24,216,252);
        key_hint(g,k[Cycle].label,L"Change mode",284,216,228);
        key_hint(g,k[Panel].label,L"Close panel",521,216,195);
        key_hint(g,k[Defaults].label,L"Recommended",24,241,252);
        key_hint(g,k[Toggle].label,v.mode==Mode::Vanilla?L"Resume mode":L"Compare vanilla",284,241,228);
        key_hint(g,k[Reload].label,L"Reload settings",521,241,195);
    }else text(g,L"Hotkeys are disabled in your settings.",24,222,13,muted);
}
void paint_hud(Graphics& g,const HudState& s) {
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.SetCompositingMode(CompositingModeSourceOver);
    if(s.panel){full_panel(g,s);return;}
    const auto& v=s.wind;const auto c=accent(v.mode);
    frame(g,680,156);
    emblem(g,v.mode,30,28,31,c);
    text(g,s.startup?L"KILROY’S DYNAMIC WIND":titles[static_cast<unsigned>(v.mode)],76,19,16,paper,true);
    std::wstring info=s.startup?std::wstring(titles[static_cast<unsigned>(v.mode)])+L"   /   ":L"";
    info+=headline(v);info+=L"   ·   ";info+=detail(v);
    fit(g,info,76,44,431,13,muted);
    display_type(g,pct(v.actual).c_str(),535,14,32,paper);
    text(g,L"APPLIED WIND",541,57,10,c,true);
    gauge(g,32,84,610,v,c);
    const std::wstring settings=v.mode==Mode::Adaptive?L"Calm preference   "+pct(v.preference):std::wstring(titles[static_cast<unsigned>(v.mode)]);
    fit(g,settings+L"       Target   "+pct(v.target),31,94,410,12,muted);
    const auto hint=!v.operational ? std::wstring(L"Native wind until resolved") : s.keys_enabled?s.keys[Panel].label+L"   Wind panel":L"Hotkeys off";
    fit(g,hint,31,122,276,12,paper);
    fit(g,L"v" KILROY_WIDE(KILROY_VERSION) L"   /   Build " KILROY_WIDE(KILROY_BUILD_STRING),525,123,119,11,muted);
}

bool save_hud_preview(const wchar_t* path, const HudState& state) {
    GdiplusStartupInput input;ULONG_PTR token=0;
    if(GdiplusStartup(&token,&input,nullptr)!=Ok)return false;
    bool ok=false;
    {
        Bitmap image(state.panel?panelWidth*2:1360,state.panel?panelHeight*2:312,PixelFormat32bppPARGB);Graphics g(&image);
        g.Clear(Color(255,46,53,50));g.ScaleTransform(2,2);paint_hud(g,state);
        UINT count=0,bytes=0;GetImageEncodersSize(&count,&bytes);std::vector<BYTE> storage(bytes);
        auto* encoders=reinterpret_cast<ImageCodecInfo*>(storage.data());GetImageEncoders(count,bytes,encoders);
        for(UINT i=0;i<count;++i)if(wcscmp(encoders[i].MimeType,L"image/png")==0){ok=image.Save(path,&encoders[i].Clsid)==Ok;break;}
    }
    GdiplusShutdown(token);return ok;
}
bool Hud::init(HINSTANCE module, Logger logger) {
    logger_=logger;
    // This dedicated UI worker alone uses physical monitor pixels. Never change
    // the game's process-wide DPI mode or its render-thread DPI context.
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    GdiplusStartupInput input;if(GdiplusStartup(&gdiplus_,&input,nullptr)!=Ok)return false;
    WNDCLASSW wc{};wc.lpfnWndProc=DefWindowProcW;wc.hInstance=module;wc.lpszClassName=L"KilroyDynamicWindHUD";
    if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
    window_=CreateWindowExW(WS_EX_TOPMOST|WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,
        wc.lpszClassName,L"Kilroy's Dynamic Wind",WS_POPUP,0,0,680,156,nullptr,nullptr,module,nullptr);
    dc_=CreateCompatibleDC(nullptr);return window_&&dc_;
}
void Hud::error(const char* operation,DWORD code) {
    if(code==last_error_)return;
    last_error_=code;
    if(logger_){char line[256];sprintf_s(line,"HUD ERROR %s: Windows error %lu",operation,code);logger_(line);}
}
bool Hud::surface(int width,int height) {
    if(width==width_&&height==height_&&bitmap_&&pixels_)return true;
    BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=width;
    info.bmiHeader.biHeight=-height;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
    void* pixels=nullptr;HBITMAP bitmap=CreateDIBSection(dc_,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
    if(!bitmap||!pixels){error("CreateDIBSection",GetLastError());return false;}
    HGDIOBJ old=SelectObject(dc_,bitmap);
    if(!old||old==HGDI_ERROR){DeleteObject(bitmap);error("SelectObject",GetLastError());return false;}
    if(bitmap_)DeleteObject(bitmap_);else previous_=old;
    bitmap_=bitmap;pixels_=pixels;width_=width;height_=height;return true;
}
void Hud::show(ULONGLONG now) {
    if(startup_)redraw_=true;
    startup_=false;last_=now;
    if(!active_){began_=now;active_=true;reported_=false;}
}
void Hud::welcome(ULONGLONG now) {
    last_=began_=now;active_=true;startup_=true;reported_=false;redraw_=true;
}
void Hud::hide(){if(window_&&shown_){ShowWindow(window_,SW_HIDE);shown_=false;}}
void Hud::tick(HWND game,ULONGLONG now) {
    if(!window_||!active_||!game){hide();return;}
    const float elapsed=static_cast<float>(now-last_);
    const auto motion=hud_motion(static_cast<float>(now-began_),panel_?0.0f:elapsed,startup_);
    if(motion.finished){active_=false;hide();return;}
    RECT client{};if(!GetClientRect(game,&client)||client.right<100||client.bottom<100){hide();return;}
    POINT origin{};if(!ClientToScreen(game,&origin)){error("ClientToScreen",GetLastError());hide();return;}
    if(panel_ && shown_ && owner_==game && !redraw_ && now-began_>400 &&
        EqualRect(&client,&previousClient_) && origin.x==previousOrigin_.x && origin.y==previousOrigin_.y)return;
    previousClient_=client;previousOrigin_=origin;
    if(owner_!=game){
        SetLastError(0);const auto previous=SetWindowLongPtrW(window_,GWLP_HWNDPARENT,reinterpret_cast<LONG_PTR>(game));
        const DWORD err=GetLastError();if(!previous&&err)error("Set owner",err);else owner_=game;
    }
    const int logicalWidth=panel_?panelWidth:680, logicalHeight=panel_?panelHeight:156;
    const float scale=std::min(std::clamp(client.bottom/1080.0f,0.75f,1.5f),(client.right-8.0f)/logicalWidth);
    const int width=static_cast<int>(logicalWidth*scale),height=static_cast<int>(logicalHeight*scale);
    if(!surface(width,height)){hide();return;}
    const float alpha=motion.alpha;
    {
        Bitmap frame(width_,height_,width_*4,PixelFormat32bppPARGB,static_cast<BYTE*>(pixels_));
        Graphics g(&frame);g.SetCompositingMode(CompositingModeSourceCopy);g.Clear(Color(0,0,0,0));
        g.ScaleTransform(scale,scale);paint_hud(g,{wind_,startup_,keys_,keys_enabled_,panel_});
    }
    const float travel=startup_?256.0f:40.0f;
    POINT position{origin.x+(client.right-width)/2,origin.y+client.bottom-height-static_cast<int>(100*scale)+static_cast<int>(motion.offset*travel*scale)};
    POINT source{};SIZE size{width,height};BLENDFUNCTION blend{AC_SRC_OVER,0,static_cast<BYTE>(std::lround(alpha*255)),AC_SRC_ALPHA};
    if(!UpdateLayeredWindow(window_,nullptr,&position,&size,dc_,&source,0,&blend,ULW_ALPHA)){
        error("UpdateLayeredWindow",GetLastError());hide();return;
    }
    if(!SetWindowPos(window_,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW)){
        error("SetWindowPos",GetLastError());return;
    }
    shown_=true;
    redraw_=false;
    if(!reported_&&alpha>0.9f&&logger_){
        const auto* pixels=static_cast<const BYTE*>(pixels_);size_t visible=0;
        for(size_t i=3;i<static_cast<size_t>(width_)*height_*4;i+=4)if(pixels[i]>128)++visible;
        char line[384];sprintf_s(line,"HUD PRESENT kind=%s game=%p client=%ldx%ld at=%ld,%ld size=%dx%d alpha=%u visible_pixels=%zu visible=%d dpi=%u",
            panel_?"panel":startup_?"welcome":"slider",game,client.right,client.bottom,position.x,position.y,width,height,blend.SourceConstantAlpha,visible,IsWindowVisible(window_),GetDpiForWindow(window_));
        logger_(line);reported_=true;last_error_=0;
    }
}
}
