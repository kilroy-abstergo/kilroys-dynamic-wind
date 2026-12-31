#include "hud.hpp"
#include "wind_labels.hpp"
#include "version.h"
#include "illuminated.hpp"
#include "panel_art.hpp"
#include <chrono>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include <cstdio>
#include <new>
#include <cstring>

namespace kilroy {
using namespace Gdiplus;
static void text(Graphics& g, const wchar_t* value, float x, float y, float size, Color color, bool bold = false) {
    Font font(L"Segoe UI", size, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
    SolidBrush brush(color);
    StringFormat format; format.SetFormatFlags(StringFormatFlagsNoWrap);
    g.DrawString(value, -1, &font, PointF(x,y), &format, &brush);
}
static const Color paper(255,255,241,207), muted(255,208,218,206), lineColor(255,111,91,64);
static const Color gold(255,248,208,136);
static const wchar_t* const titles[] = {L"Adaptive", L"Manual", L"Serenity", L"Vanilla"};
static Color accent(Mode mode) {
    const Color colors[] = {Color(255,112,236,226),Color(255,255,194,105),Color(255,178,222,139),Color(255,184,208,212)};
    return colors[static_cast<unsigned>(mode)];
}
static void rect(Graphics& g, float x,float y,float w,float h,Color c) {
    SolidBrush b(c); g.FillRectangle(&b,x,y,w,h);
}
static void stroke(Graphics& g, float x,float y,float xx,float yy,Color c,float width=1) {
    Pen p(c,width); g.DrawLine(&p,x,y,xx,yy);
}
static std::wstring pct(int value) { return std::to_wstring(value)+L"%"; }
static void fit(Graphics& g,const std::wstring& value,float x,float y,float width,float size,Color color,bool right=false) {
    Font font(L"Segoe UI",size,FontStyleRegular,UnitPixel); RectF bounds;
    g.MeasureString(value.c_str(),-1,&font,PointF(0,0),&bounds);
    if(right)x+=std::max(0.f,width-bounds.Width);
    text(g,value.c_str(),x,y,bounds.Width>width?size*width/bounds.Width:size,color);
}
static void display_type(Graphics& g,const wchar_t* value,float x,float y,float size,Color color) {
    Font font(L"Georgia",size,FontStyleRegular,UnitPixel); SolidBrush b(color);
    g.DrawString(value,-1,&font,PointF(x,y),&b);
}
using illuminated::frame;
// Four silhouettes keep modes recognizable without colour.
static void emblem(Graphics& g,Mode mode,float x,float y,float size,Color c) {
    auto matrix=g.Save(); g.TranslateTransform(x,y); g.ScaleTransform(size/20,size/20);
    Pen p(c,1.6f); p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound); SolidBrush ink(c);
    switch(mode) {
    case Mode::Adaptive:
        g.DrawArc(&p,2,2,16,16,120,174);g.DrawArc(&p,2,2,16,16,316,90);
        illuminated::star(g,10,10,8,c);
        illuminated::star(g,17,3,3.3f,c);break;
    case Mode::Manual:
        g.DrawBezier(&p,2,6,5,4,14,11,15,5);g.DrawArc(&p,10,1,5,5,0,-180);
        g.DrawBezier(&p,1,10,12,8,18,15,19,8);
        g.DrawBezier(&p,3,14,9,12,18,19,10,19);break;
    case Mode::Serenity:
        g.DrawBezier(&p,3,17,0,5,12,10,17,2);
        g.DrawBezier(&p,17,2,18,14,11,17,3,17);
        g.DrawBezier(&p,1,19,6,14,9,14,13,9);break;
    case Mode::Vanilla: {
        g.DrawEllipse(&p,2,2,16,16); Point pts[]={{14,5},{11,12},{6,15},{9,8}};g.FillPolygon(&ink,pts,4);break;
    }}
    g.Restore(matrix);
}
static void gauge(Graphics& g,float x,float y,float w,const WindDisplay& v,Color c) {
    using namespace illuminated;
    rect(g,x,y-1,w,7,Color(255,42,67,65));
    stroke(g,x,y-2,x+w,y-2,bronze,.9f);stroke(g,x,y+7,x+w,y+7,bronze,.9f);
    const auto track=gauge_geometry(x,w,v.actual,v.target);
    const float value=track.value;
    if(value>x){
        LinearGradientBrush fill(PointF(x,y),PointF(x+w,y),Color(255,36,137,108),c);
        g.FillRectangle(&fill,x,y,value-x,5.f);
        stroke(g,x,y+1,value,y+1,Color(160,255,251,208),.95f);
    }
    // Applied strength is the filled rail. An unfilled guide connects the
    // marker to its target only while the two are clearly separated.
    if(track.separated){
        Pen guide(Color(196,241,204,127),.88f);
        guide.SetDashStyle(DashStyleDot);
        g.DrawLine(&guide,track.left+5,y-5,track.right-5,y-5);
    }
    for(int i=1;i<10;++i){
        const float at=x+i*w*.1f;
        stroke(g,at,y+6,at,y+(i==5?10:8),gilt,.88f);
    }
    for(float cap:{x,x+w}){
        diamond(g,cap,y+2.5f,5,7,gilt);diamond(g,cap,y+2.5f,3.5f,5,Color(255,19,42,39));
    }
    for(int r=10;r>3;r-=2){
        SolidBrush aura(panel_art::tint(c,21));
        g.FillEllipse(&aura,value-r,y+2.5f-r,float(2*r),float(2*r));
    }
    diamond(g,value,y+2.5f,4.8f,6.4f,ivory);
    diamond(g,value,y+2.5f,3.4f,4.8f,c);
    star(g,value,y+2.5f,3.f,ivory);
    if(track.separated){
        const float end=track.target;
        PointF mark[]={{end-4,y-10},{end+4,y-10},{end,y-4}};
        SolidBrush b(gilt);g.FillPolygon(&b,mark,3);
    }else if(v.target!=v.actual){
        diamond(g,track.target,y-7.5f,2.5f,2.f,gilt);
    }
}
static void key_hint(Graphics& g,const std::wstring& key,const wchar_t* action,float x,float y,float width) {
    Font font(L"Segoe UI",13,FontStyleRegular,UnitPixel);RectF b;
    g.MeasureString(key.c_str(),-1,&font,PointF(0,0),&b);
    const float keyWidth=std::min(width*.54f,b.Width+1);
    fit(g,key,x,y,keyWidth,13,gold);
    fit(g,action,x+keyWidth+6,y,width-keyWidth-6,13,muted);
}
std::wstring backup_action(const HudState& s) {
    if(s.wind.operational || s.wind.issue!=WindIssue::Settings ||
       s.wind.notice!=ProfileNotice::BackupAvailable)return {};
    // A broken profile cannot accept controller callbacks. Only show
    // bindings that can actually be pressed while recovery is offered.
    auto keyboard=[](const Hotkey& key){
        Hotkey parsed;
        return key.key && parse_hotkey(key.label,parsed) && parsed==key;
    };
    if(s.keys_enabled){
        const auto& reload=s.keys[Reload];
        if(reload.key && keyboard(reload) && !retired_reload(reload))return reload.label+L"   Use backup";
        if(!reload.key && keyboard(s.keys[Panel]) && keyboard(s.keys[Toggle])){
            if(!s.panel)return s.keys[Panel].label+L"   View backup";
            return s.keys[Toggle].label+L"   Use backup";
        }
    }
    return L"Repair INI. Auto retry.";
}
static void full_panel(Graphics& g,const HudState& s) {
    const auto& v=s.wind;const auto c=accent(v.mode);
    if(s.motion.cinematic){
        const auto box=panorama_rect(true);
        fit(g,wind_headline(v),box.x,16,285,18,gold);
        fit(g,std::wstring(titles[static_cast<unsigned>(v.mode)])+L"   /   "+pct(v.actual),
            492,16,290,17,paper,true);
        Pen rim(Color(220,160,131,85),1.f);
        g.DrawRectangle(&rim,box.x-2.f,box.y-2.f,box.width()+4.f,box.height()+4.f);
        panel_art::draw(g,v,c,s.motion);
        fit(g,wind_detail_line(v),box.x,329,526,14,muted);
        if(s.keys_enabled && s.keys[Panel].label!=L"NONE")
            fit(g,s.keys[Panel].label+L"   Close panel",598,329,184,14,gold,true);
        return;
    }
    display_type(g,L"Dynamic Wind",28,14,23,gold);
    text(g,L"v" KILROY_WIDE(KILROY_VERSION) L"   \u2726   BUILD " KILROY_WIDE(KILROY_BUILD_STRING),668,22,12,gold);
    stroke(g,22,48,822,48,lineColor);
    // Twin constellations, away from the title, version and data fields.
    for(float side:{-1.f,1.f}){
        auto path=g.Save();g.TranslateTransform(422,32);g.ScaleTransform(side,1.f);
        Point constellation[]={{13,0},{53,4},{73,-5},{94,2},{135,-9},{161,1},{195,-3}};
        Pen pathInk(Color(118,197,159,89),.78f);g.DrawLines(&pathInk,constellation,7);
        for(int j=0;j<7;++j){
            const auto& pt=constellation[j];
            illuminated::star(g,float(pt.X),float(pt.Y),j==2 || j==5 ? 4.3f:2.1f,j==2?c:gold);
        }
        g.Restore(path);
    }
    for(unsigned i=0;i<4;++i) {
        const Mode m=static_cast<Mode>(i);const float y=81.f+i*49;const bool selected=m==v.mode;
        if(selected){PointF tabs[]={{22,y},{144,y},{155,y+16},{144,y+32},{22,y+32}};
            LinearGradientBrush faded(Point(22,0),Point(155,0),panel_art::tint(c,53),panel_art::tint(c,3));
            g.FillPolygon(&faded,tabs,5);Pen outline(Color(195,221,174,96),.85f);
            g.DrawLines(&outline,tabs,5);illuminated::star(g,153,y+16,4,gold);

            illuminated::diamond(g,22,y+16,3,12,gold);
            illuminated::diamond(g,22,y+16,1.8f,8,c);}
        emblem(g,m,32,y+8,16,selected?c:muted);
        display_type(g,titles[i],56,y+5,16,selected?gold:muted);
    }
    rect(g,166,60,420,230,panel_art::background());
    Pen edge(Color(220,160,131,85),.86f);g.DrawRectangle(&edge,166,60,420,230);
    for(const int x:{166,586})for(const int y:{60,290})illuminated::diamond(g,float(x),float(y),2.8f,2.8f,gold);
    stroke(g,170,100,582,100,lineColor);
    stroke(g,170,261,582,261,lineColor);
    const wchar_t* eyebrow[]={L"ADAPTIVE   /   FIELD WEATHER",L"MANUAL   /   FINE CONTROL",L"SERENITY   /   PRESET",L"VANILLA   /   COMPARISON"};
    text(g,!v.operational ? L"NATIVE WIND   /   CHECK SETUP" : v.mode==Mode::Adaptive && v.pace ? (v.pace==1?L"ADAPTIVE   /   STEADY":L"ADAPTIVE   /   CINEMATIC"):eyebrow[static_cast<unsigned>(v.mode)],385,76,11,c,true);
    panel_art::draw(g,v,c,s.motion);
    display_type(g,wind_headline(v).c_str(),175,67,21,paper);
    fit(g,wind_detail_line(v),176,265,400,14,muted);
    text(g,L"A P P L I E D   W I N D",605,91,11,gold,true);
    display_type(g,pct(v.actual).c_str(),601,106,49,paper);
    illuminated::rose(g,782,131,c);
    gauge(g,608,183,206,v,c);
    text(g,(L"Target   "+pct(v.target)).c_str(),605,203,16,paper,true);
    std::wstring sub;
    if(v.mode==Mode::Adaptive)sub=L"Calm preference   "+pct(v.preference);
    else if(v.mode==Mode::Manual)sub=L"Your setting   "+pct(v.preference);
    else if(v.mode==Mode::Serenity)sub=L"Preset strength   8%";
    else if(v.resumeAuto)sub=L"Resume   Auto";
    else sub=std::wstring(L"Resume   ")+titles[static_cast<unsigned>(v.resume)];
    fit(g,sub,605,232,213,13,muted);
    for(float side:{-1.f,1.f}){
        illuminated::flourish(g,710+side*8,270,side*.93f,Color(181,213,172,93));
        illuminated::flourish(g,89+side*5,270,side*.68f,Color(181,213,172,93));
    }
    for(float x:{89.f,710.f})illuminated::star(g,x,269,5,gold);
    stroke(g,22,298,822,298,lineColor);
    for(float y:{48.f,298.f}){
        illuminated::diamond(g,422,y,14,3,gold);illuminated::diamond(g,422,y,8,2,illuminated::bronze);
        for(float dx:{-23.f,23.f})illuminated::star(g,422+dx,y,3.6f,gold);
    }
    const auto action=backup_action(s);
    if(!action.empty()){
        fit(g,action,24,306,680,14,gold);
        text(g,L"Session only. Repair the original INI and restart to save changes.",24,331,13,muted);
    }else if(s.keys_enabled) {
        const auto& k=s.keys;
        key_hint(g,k[Less].label+L" / "+k[More].label,v.mode==Mode::Adaptive?L"Calm preference":v.mode==Mode::Manual?L"Wind strength":L"Set manual wind",24,306,252);
        key_hint(g,k[Cycle].label,L"Change mode",325,306,228);
        key_hint(g,k[Panel].label,L"Close panel",605,306,195);
        key_hint(g,k[Defaults].label,L"Recommended",24,331,252);
        key_hint(g,k[Toggle].label,v.mode==Mode::Vanilla?L"Resume mode":L"Compare vanilla",325,331,228);
        if(k[Reload].label!=L"NONE" && !k[Reload].label.empty() && !retired_reload(k[Reload]))
            key_hint(g,k[Reload].label,L"Reload settings",605,331,195);
    }else text(g,L"Hotkeys are disabled in your settings.",24,313,13,muted);
}
static void notice(Graphics& g,const HudState& s) {
    const auto& v=s.wind;const auto c=accent(v.mode);
    if(s.startup){
        // Keep early initialization independent of the effective multiplier,
        // weather, profile, or how long the first world snapshot takes.
        constexpr float mid=noticeWidth*.5f;
        Font face(L"Georgia",28.f,FontStyleRegular,UnitPixel);
        SolidBrush ink(paper);
        StringFormat centered;
        centered.SetAlignment(StringAlignmentCenter);
        centered.SetLineAlignment(StringAlignmentCenter);
        g.DrawString(L"Initializing",-1,&face,RectF(0,29,noticeWidth,64),&centered,&ink);
        for(float sign:{-1.f,1.f}){
            const auto x=mid+sign*110.f;
            illuminated::star(g,x,64,5.5f,gold);
            illuminated::flourish(g,x+sign*9.f,64,sign*.8f,Color(188,213,172,93));
            stroke(g,x+sign*65.f,64,x+sign*127.f,64,lineColor);
            illuminated::diamond(g,x+sign*128.f,64,3,4,gold);
        }
        return;
    }
    Pen ring(gold,1.f);g.DrawEllipse(&ring,21,20,39,39);
    g.DrawArc(&ring,18,17,45,45,113,135);g.DrawArc(&ring,18,17,45,45,-67,135);
    emblem(g,v.mode,28,27,25,c);
    const std::wstring mode=(v.automatic?L"Auto / ":std::wstring())+titles[static_cast<unsigned>(v.mode)];
    const bool status=!v.operational || v.yielding || v.field.status==FieldStatus::Paused || v.mode==Mode::Adaptive;
    const std::wstring heading=status?wind_headline(v):mode;
    display_type(g,heading.c_str(),67,16,21,paper);
    fit(g,wind_detail_line(v),68,42,382,14,muted);
    stroke(g,457,19,457,60,lineColor);
    display_type(g,pct(v.actual).c_str(),471,10,30,paper);
    text(g,L"APPLIED WIND",473,47,11,c,true);
    gauge(g,26,74,540,v,c);
    std::wstring settings=status?mode+L"      ":L"";
    if(v.mode==Mode::Adaptive)settings+=L"Calm "+pct(v.preference)+L"      ";
    else if(v.mode==Mode::Manual && v.preference!=v.target)settings+=L"Setting "+pct(v.preference)+L"      ";
    fit(g,settings+L"Target "+pct(v.target),24,88,333,14,paper);
    const auto action=backup_action(s);
    const auto hint=!action.empty()?action:!v.operational ? std::wstring(L"Native wind until resolved") :
        !s.keys_enabled?L"Hotkeys off":s.keys[Panel].label==L"NONE"?L"Panel shortcut off":s.keys[Panel].label+L"   Wind panel";
    fit(g,hint,361,88,207,14,gold,true);
}

#include "hud_timeline.inl"

static void base_frame(Graphics& g,bool panel){
    const auto saved=g.Save();
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetCompositingMode(CompositingModeSourceOver);
    g.TranslateTransform(0.f,float(crestPad));
    frame(g,panel?panelWidth:noticeWidth,panel?panelBodyHeight:noticeBodyHeight);
    g.Restore(saved);
}
static void paint_contents(Graphics& g,const HudState& s){
    const auto saved=g.Save();
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.SetCompositingMode(CompositingModeSourceOver);
    g.TranslateTransform(0.f,float(crestPad));
    if(s.panel)full_panel(g,s);
    if(s.alert)alert_strip(g,s);
    else if(s.panel)timeline_strip(g,s);
    else notice(g,s);
    if(s.panel)health_strip(g,s);
    illuminated::seal(g,(s.panel?panelWidth:noticeWidth)*.5f,s.startup?gold:accent(s.wind.mode));
    g.Restore(saved);
}

void paint_hud(Graphics& g,const HudState& s) {
    base_frame(g,s.panel);
    paint_contents(g,s);
}

bool save_hud_preview(const wchar_t* path, const HudState& state) {
    GdiplusStartupInput input;ULONG_PTR token=0;
    if(GdiplusStartup(&token,&input,nullptr)!=Ok)return false;
    bool ok=false;
    {
        Bitmap image((state.panel?panelWidth:noticeWidth)*2,(state.panel?panelHeight:noticeHeight)*2,PixelFormat32bppPARGB);Graphics g(&image);
        g.Clear(Color(255,46,53,50));g.ScaleTransform(2,2);paint_hud(g,state);
        UINT count=0,bytes=0;GetImageEncodersSize(&count,&bytes);std::vector<BYTE> storage(bytes);
        auto* encoders=reinterpret_cast<ImageCodecInfo*>(storage.data());GetImageEncoders(count,bytes,encoders);
        for(UINT i=0;i<count;++i)if(wcscmp(encoders[i].MimeType,L"image/png")==0){ok=image.Save(path,&encoders[i].Clsid)==Ok;break;}
    }
    GdiplusShutdown(token);return ok;
}
HudSurface::~HudSurface() {
    if(previous_)SelectObject(dc_,previous_);
    if(bitmap_)DeleteObject(bitmap_);
    if(dc_)DeleteDC(dc_);
}
bool HudSurface::resize(int width,int height) {
    if(fits(width,height))return true;
    // hud_layout caps scaling at 2x. Reject invalid extents before negating
    // height or calculating a stride, and retain the previous frame on error.
    if(width<1 || height<1 || width>2*panelWidth || height>2*panelHeight){
        SetLastError(ERROR_INVALID_PARAMETER);return false;
    }
    if(!dc_ && !(dc_=CreateCompatibleDC(nullptr)))return false;
    BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=width;
    info.bmiHeader.biHeight=-height;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
    void* pixels=nullptr;HBITMAP bitmap=CreateDIBSection(dc_,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
    if(!bitmap)return false;
    HGDIOBJ old=pixels?SelectObject(dc_,bitmap):nullptr;
    if(!old||old==HGDI_ERROR){
        const auto error=GetLastError();
        DeleteObject(bitmap);SetLastError(error);return false;
    }
    if(bitmap_)DeleteObject(bitmap_);else previous_=old;
    base_.reset();panelReady_=false;bitmap_=bitmap;pixels_=static_cast<BYTE*>(pixels);width_=width;height_=height;return true;
}
bool HudSurface::paint(const HudState& state) {
    panelReady_=false;
    if(!pixels_ || (state.panel && !state.motion.valid()))return false;
    const size_t bytes=size_t(width_)*height_*4;
    const float sx=float(width_)/(state.panel?panelWidth:noticeWidth);
    const float sy=float(height_)/(state.panel?panelHeight:noticeHeight);
    if(!base_ || panelBase_!=state.panel){
        base_.reset();
        {
            Bitmap raster(width_,height_,width_*4,PixelFormat32bppPARGB,pixels_);
            if(raster.GetLastStatus()!=Ok)return false;
            Graphics bg(&raster);
            if(bg.GetLastStatus()!=Ok || bg.Clear(Color(0,0,0,0))!=Ok ||
               bg.ScaleTransform(sx,sy)!=Ok)return false;
            base_frame(bg,state.panel);
            if(bg.GetLastStatus()!=Ok)return false;
        }
        base_.reset(new(std::nothrow) BYTE[bytes]);
        if(base_)std::memcpy(base_.get(),pixels_,bytes);
        panelBase_=state.panel;
    }else std::memcpy(pixels_,base_.get(),bytes);
    Bitmap frame(width_,height_,width_*4,PixelFormat32bppPARGB,pixels_);
    if(frame.GetLastStatus()!=Ok)return false;
    Graphics g(&frame);
    if(g.GetLastStatus()!=Ok || g.ScaleTransform(sx,sy)!=Ok)return false;
    paint_contents(g,state);
    if(g.GetLastStatus()!=Ok)return false;
    panelReady_=state.panel;wideReady_=state.motion.cinematic;
    return true;
}
bool HudSurface::refresh(const HudState& state,bool chart,bool health){
    if(!can_refresh() || !state.panel || state.motion.cinematic!=wideReady_)return false;
    if(!chart && !health)return true;
    panelReady_=false;
    // Restore the original plate, not a previous antialiased frame.
    // Both bands use the full-frame transform to preserve pixel alignment.
    const auto row=[&](int y){return size_t((y+crestPad)*height_/panelHeight)*width_*4;};
    const size_t begin=row(chart?351:457);
    // Keep the percentage labels in sync with the chart at fractional DPI.
    const size_t end=row(486);
    std::memcpy(pixels_+begin,base_.get()+begin,end-begin);
    Bitmap frame(width_,height_,width_*4,PixelFormat32bppPARGB,pixels_);
    if(frame.GetLastStatus()!=Ok)return false;
    Graphics g(&frame);
    if(g.GetLastStatus()!=Ok || g.ScaleTransform(float(width_)/panelWidth,float(height_)/panelHeight)!=Ok ||
       g.TranslateTransform(0.f,float(crestPad))!=Ok || g.SetSmoothingMode(SmoothingModeAntiAlias)!=Ok ||
       g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit)!=Ok ||
       g.SetCompositingMode(CompositingModeSourceOver)!=Ok)return false;
    if(chart){
        if(state.alert)alert_strip(g,state);
        else timeline_strip(g,state);
    }
    health_strip(g,state,false);
    panelReady_=g.GetLastStatus()==Ok;
    return panelReady_;
}
bool HudSurface::animate(const WindDisplay& wind,const PanelFrame& motion){
    if(!can_animate() || motion.cinematic!=wideReady_)return false;
    // Any failed operation may have changed part of the stored image.
    // It cannot be used as another animation base until a full paint.
    panelReady_=false;
    if(!motion.valid())return false;
    Bitmap frame(width_,height_,width_*4,PixelFormat32bppPARGB,pixels_);
    if(frame.GetLastStatus()!=Ok)return false;
    Graphics g(&frame);
    if(g.GetLastStatus()!=Ok || g.ScaleTransform(float(width_)/panelWidth,float(height_)/panelHeight)!=Ok ||
       g.TranslateTransform(0.f,float(crestPad))!=Ok)return false;
    // The panorama is inside the opaque field card. Leave the cached
    // text, frame, gauge, controls and crest intact, even at fractional DPI.
    if(g.SetSmoothingMode(SmoothingModeAntiAlias)!=Ok)return false;
    panel_art::draw(g,wind,accent(wind.mode),motion);
    panelReady_=g.GetLastStatus()==Ok;
    return panelReady_;
}

static constexpr wchar_t hudClass[]=L"KilroyDynamicWindHUD";
LRESULT CALLBACK Hud::window_proc(HWND window,UINT message,WPARAM w,LPARAM l) {
    if(message==WM_NCCREATE){
        const auto* params=reinterpret_cast<const CREATESTRUCTW*>(l);
        SetLastError(ERROR_SUCCESS);
        if(!SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(params->lpCreateParams))
           && GetLastError()!=ERROR_SUCCESS)return FALSE;
    }
    auto* self=reinterpret_cast<Hud*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(self && window==self->window_){
        // Destroying an owner can also destroy its owned popup. Never retain
        // a stale HWND that might be recycled for an unrelated window.
        if(message==WM_NCDESTROY){
            self->window_=self->owner_=nullptr;
            self->shown_=false;
            self->redraw_=true;
            self->clock_.pause();self->sky_.reset();
        }else if(message==WM_DISPLAYCHANGE || message==WM_DPICHANGED){
            self->redraw_=true;
        }
    }
    return DefWindowProcW(window,message,w,l);
}
bool Hud::create_window() {
    window_=CreateWindowExW(WS_EX_TOPMOST|WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,
        hudClass,L"Dynamic Wind",WS_POPUP,0,0,noticeWidth,noticeHeight,nullptr,nullptr,module_,this);
    return window_!=nullptr;
}
Hud::~Hud(){shutdown();}
void Hud::shutdown(){
    if(window_)DestroyWindow(window_);
    if(module_){UnregisterClassW(hudClass,module_);module_=nullptr;}
    if(gdiplus_){GdiplusShutdown(gdiplus_);gdiplus_=0;}
    if(previousDpi_){SetThreadDpiAwarenessContext(previousDpi_);previousDpi_=nullptr;}
}
bool Hud::init(HINSTANCE module, Logger logger) {
    if(!module)return false;
    if(module_)return module==module_ && (window_ || create_window());
    logger_=logger;
    // The dedicated worker alone uses physical monitor pixels. Every failed
    // attempt must unwind before the worker can retry initialization.
    previousDpi_=SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    GdiplusStartupInput input;
    ULONG_PTR token=0;
    if(GdiplusStartup(&token,&input,nullptr)!=Ok){shutdown();return false;}
    gdiplus_=token;
    WNDCLASSW wc{};wc.lpfnWndProc=window_proc;wc.hInstance=module;wc.lpszClassName=hudClass;
    if(!RegisterClassW(&wc)){shutdown();return false;}
    module_=module;
    if(!create_window()){shutdown();return false;}
    return true;
}
void Hud::failed(ULONGLONG now,const char* operation,DWORD code) {
    redraw_=true;
    retry_.failed(now);
    hide();
    if(!code)code=ERROR_GEN_FAILURE;
    if(code==last_error_)return;
    last_error_=code;
    if(logger_){char line[256];sprintf_s(line,"HUD ERROR %s: Windows error %lu",operation,code);logger_(line);}
}
void Hud::show(ULONGLONG now) {
    if(!active_ || startup_ || now-last_>sliderHold) {
        // A fresh keypress during the exit reverses the fade at its last
        // displayed opacity. Held keys only extend the hold time.
        initialAlpha_=shown_?presentedAlpha_:0.0f;
        began_=now;
        if(startup_)redraw_=true;
        if(!active_)reported_=false;
    }
    startup_=false;last_=now;
    active_=true;
}
void Hud::welcome(ULONGLONG now) {
    last_=began_=now;initialAlpha_=0;active_=true;startup_=true;reported_=false;redraw_=true;
}
void Hud::hide(){
    cadence_.reset();clock_.pause();sky_.reset();
    if(window_&&shown_){
        ShowWindow(window_,SW_HIDE);
        shown_=false;
        if(panel_)redraw_=true;
    }
}
void Hud::tick(HWND game,ULONGLONG now) {
    if(!module_||!active_||!game){hide();return;}
    const float elapsed=static_cast<float>(now-last_);
    const auto motion=hud_motion(static_cast<float>(now-began_),panel_?0.0f:elapsed,startup_,initialAlpha_);
    if(motion.finished){active_=false;hide();return;}
    if(!options_.opacity){hide();return;}
    if(!retry_.ready(now))return;
    RECT client{};if(!GetClientRect(game,&client)){failed(now,"GetClientRect",GetLastError());return;}
    if(client.right<100||client.bottom<100||IsIconic(game)||!IsWindowVisible(game)){hide();return;}
    POINT origin{};if(!ClientToScreen(game,&origin)){failed(now,"ClientToScreen",GetLastError());return;}
    auto layout=hud_layout(client.right,client.bottom,GetDpiForWindow(game),panel_,motion,options_);
    layout.x+=origin.x;layout.y+=origin.y;
    if(!layout.alpha){hide();return;}
    if(!window_ && !create_window()){failed(now,"CreateWindowEx",GetLastError());return;}
    if(shown_ && !IsWindowVisible(window_)){
        shown_=false;redraw_=true;clock_.pause();sky_.reset();
    }
    bool moving=false;
    if(panel_ && options_.quality>0){
        using namespace std::chrono;
        const auto us=duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
        if(cadence_.due(options_.quality,static_cast<uint64_t>(us)) || redraw_){
            auto visual=wind_;
            if(sky_.frame().active && wind_.field.status==FieldStatus::Live &&
               wind_.field.kind!=Weather::Unknown)visual.transition=false;
            moving=clock_.advance(visual,static_cast<uint64_t>(us));
            moving=sky_.advance(wind_,static_cast<uint64_t>(us)) || moving;
        }
    }else if(panel_){
        if(sky_.advance(wind_,0,false))redraw_=true;
    }else {cadence_.reset();clock_.pause();sky_.reset();}
    auto drawing=options_.quality?clock_.frame():PanelFrame{};
    drawing.sky=sky_.frame();
    drawing.cinematic=panel_ && wide_panel(options_.cinematic!=0,wind_);
    drawing.effects={options_.precipitation,options_.quality?options_.lightning:0,options_.aura};
    const bool footer=panel_ && chartDirty_;
    if(shown_ && owner_==game && !redraw_ && !moving && !footer && layout==previousLayout_)return;
    if(owner_!=game){
        SetLastError(0);const auto previous=SetWindowLongPtrW(window_,GWLP_HWNDPARENT,reinterpret_cast<LONG_PTR>(game));
        const DWORD err=GetLastError();
        if(!previous&&err){failed(now,"Set owner",err);return;}
        owner_=game;
    }
    const int width=layout.width,height=layout.height;
    if(!surface_.fits(width,height)){
        if(!surface_.resize(width,height)){failed(now,"Resize surface",GetLastError());return;}
        redraw_=true;
    }
    // Windows composites the existing pixels during a fade or window move.
    // Animation-only ticks repaint only the panorama.
    try {
        const auto state=[&](){return HudState{wind_,startup_,keys_,keys_enabled_,panel_,drawing,
                                              timeline_,alert_,control_,overrides_,snapshot_.value};};
        if(redraw_ || (moving && !surface_.can_animate()) || (footer && !surface_.can_refresh())){
            if(!surface_.paint(state())){
                failed(now,"Paint surface",ERROR_INVALID_DATA);return;
            }
            redraw_=false;
        }else{
            if(moving && !surface_.animate(wind_,drawing)){
                failed(now,"Animate surface",ERROR_INVALID_DATA);return;
            }
            if(footer && !surface_.refresh(state(),true,false)){
                failed(now,"Refresh monitor",ERROR_INVALID_DATA);return;
            }
        }
        chartDirty_=false;
    }catch(const std::bad_alloc&){
        failed(now,"Paint surface",ERROR_NOT_ENOUGH_MEMORY);return;
    }catch(...){
        failed(now,"Render HUD",ERROR_INVALID_DATA);return;
    }
    POINT position{layout.x,layout.y};
    POINT source{};SIZE size{width,height};BLENDFUNCTION blend{AC_SRC_OVER,0,static_cast<BYTE>(layout.alpha),AC_SRC_ALPHA};
    if(!UpdateLayeredWindow(window_,nullptr,&position,&size,surface_.dc(),&source,0,&blend,ULW_ALPHA)){
        failed(now,"UpdateLayeredWindow",GetLastError());return;
    }
    if(!shown_&&!SetWindowPos(window_,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW)){
        failed(now,"SetWindowPos",GetLastError());return;
    }
    shown_=true;
    previousLayout_=layout;presentedAlpha_=motion.alpha;
    retry_.recovered();last_error_=0;
    if(!reported_&&motion.alpha>0.9f&&logger_){
        const auto* pixels=surface_.pixels();size_t visible=0;
        for(size_t i=3;i<static_cast<size_t>(width)*height*4;i+=4)if(pixels[i]>128)++visible;
        char line[384];sprintf_s(line,"HUD PRESENT kind=%s game=%p client=%ldx%ld at=%ld,%ld size=%dx%d alpha=%u visible_pixels=%zu visible=%d dpi=%u",
            panel_?"panel":startup_?"welcome":"slider",game,client.right,client.bottom,position.x,position.y,width,height,blend.SourceConstantAlpha,visible,IsWindowVisible(window_),GetDpiForWindow(window_));
        logger_(line);reported_=true;
    }
}
}
