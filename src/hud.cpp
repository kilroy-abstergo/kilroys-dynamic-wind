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
static void panel(GraphicsPath& p) {
    const PointF points[] = {{22,8},{658,8},{672,22},{672,134},{658,148},{22,148},{8,134},{8,22}};
    p.AddPolygon(points, 8);
}
static void fitted_text(Graphics& g,const std::wstring& value,float x,float y,float width,float size,Color color){
    Font font(L"Segoe UI",size,FontStyleRegular,UnitPixel);RectF bounds;
    g.MeasureString(value.c_str(),-1,&font,PointF(0,0),&bounds);
    text(g,value.c_str(),x,y,bounds.Width>width?size*width/bounds.Width:size,color);
}
void paint_hud(Graphics& g, const HudState& state) {
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.SetCompositingMode(CompositingModeSourceOver);
    GraphicsPath shape; panel(shape);
    Pen shadow(Color(85,0,0,0), 8); g.DrawPath(&shadow, &shape);
    LinearGradientBrush background(Point(0,8),Point(0,148),Color(246,32,37,36),Color(246,13,18,19));
    g.FillPath(&background, &shape);
    const auto saved = g.Save(); g.SetClip(&shape);
    // Original procedural grain: repeatable, no borrowed image or game asset.
    std::uint32_t seed = 0x4b494c52;
    for (int i=0;i<4400;++i) {
        seed=1664525u*seed+1013904223u; const int x=static_cast<int>((seed>>8)%680);
        seed=1664525u*seed+1013904223u; const int y=static_cast<int>((seed>>8)%156);
        SolidBrush grain(Color(static_cast<BYTE>(4+(seed&7)),194,181,143));
        g.FillRectangle(&grain, x,y,1,1);
    }
    Pen fibre(Color(8,214,198,155),1);
    for(int y=12;y<150;y+=7) g.DrawLine(&fibre,12.0f,static_cast<float>(y),670.0f,static_cast<float>(y-3));
    g.Restore(saved);
    Pen border(Color(180,141,124,80),1); g.DrawPath(&border,&shape);
    Pen highlight(Color(220,208,182,111),1.4f); g.DrawLine(&highlight,26.0f,8.5f,195.0f,8.5f);
    g.DrawLine(&highlight,488.0f,147.0f,653.0f,147.0f);
    if(state.startup){
        text(g,state.available?L"YOU'RE RUNNING":L"MOD STATUS",34,24,11,Color(235,178,181,165));
        text(g,L"KILROY'S DYNAMIC WIND",32,45,25,Color(255,240,224,180),true);
        const wchar_t* status=!state.available?L"UNAVAILABLE - CHECK THE MOD LOG":!state.enabled?L"MOD DISABLED - NATIVE WIND":L"NATURAL GUSTS. YOUR INTENSITY.";
        text(g,status,34,84,10,Color(235,168,177,160));
        Pen rule(Color(110,185,158,95),1);g.DrawLine(&rule,34.0f,111.0f,646.0f,111.0f);
        text(g,L"v" KILROY_WIDE(KILROY_VERSION) L"  /  BUILD " KILROY_WIDE(KILROY_BUILD_STRING),34,125,9,Color(230,154,161,147));
        const auto help=state.keys_enabled?state.keys[Less].label+L" / "+state.keys[More].label+L"  ADJUST   "+state.keys[Toggle].label+L"  TOGGLE":L"HOTKEYS OFF - CHECK INI";
        fitted_text(g,help,420,125,226,9,Color(240,185,184,166));
        wchar_t value[24];swprintf_s(value,L"%d%%",static_cast<int>(std::lround(state.percent)));
        text(g,value,551,73,26,Color(255,231,205,142),true);
        return;
    }
    Pen wind(Color(240,215,193,132),2); wind.SetStartCap(LineCapRound);wind.SetEndCap(LineCapRound);
    g.DrawLine(&wind,34.0f,35.0f,61.0f,35.0f);g.DrawArc(&wind,55.0f,24.0f,12.0f,11.0f,270.0f,270.0f);
    g.DrawLine(&wind,30.0f,42.0f,69.0f,42.0f);g.DrawArc(&wind,63.0f,41.0f,12.0f,11.0f,270.0f,270.0f);
    g.DrawLine(&wind,37.0f,49.0f,54.0f,49.0f);
    text(g,L"KILROY'S  DYNAMIC WIND",88,24,12,Color(235,221,204,167),true);
    const wchar_t* subtitle = !state.available ? L"UNAVAILABLE  /  CHECK LOG" : !state.enabled ? L"NATIVE WIND  /  MOD DISABLED" : L"NATURAL GUSTS.  YOUR INTENSITY.";
    text(g,subtitle,88,44,10,Color(230,151,157,150));
    wchar_t percent[24]; swprintf_s(percent,L"%d",static_cast<int>(std::lround(state.percent)));
    text(g,percent,546,16,40,Color(255,240,224,180),true);
    text(g,L"%",624,35,16,Color(245,190,171,121));
    constexpr float left=36, track=608, y=82;
    Pen groove(Color(255,5,9,10),9); groove.SetStartCap(LineCapRound);groove.SetEndCap(LineCapRound);
    g.DrawLine(&groove,left,y,left+track,y);
    Pen rim(Color(180,99,96,73),1);g.DrawLine(&rim,left,y+5,left+track,y+5);
    const float progress=std::clamp(state.percent/100.0f,0.0f,1.0f);
    const float end=left+track*progress;
    if(progress>0) {
        LinearGradientBrush gold(PointF(left,y),PointF(left+track,y),Color(255,117,92,48),Color(255,231,204,129));
        Pen fill(&gold,5);fill.SetStartCap(LineCapRound);fill.SetEndCap(LineCapRound);
        g.DrawLine(&fill,left,y,end,y);
        Pen glow(Color(40,242,207,122),10);g.DrawLine(&glow,left,y,end,y);
    }
    for(int i=0;i<=4;++i) {
        const float x=left+track*static_cast<float>(i)/4;
        Pen mark(Color(170,141,140,117),1);g.DrawLine(&mark,x,94.0f,x,98.0f);
        wchar_t tick[8];swprintf_s(tick,L"%d",i*25);
        text(g,tick,x-(i==0?2.0f:i==4?18.0f:9.0f),102,10,Color(225,139,146,137));
    }
    PointF diamond[]={{end,y-8},{end+6,y},{end,y+8},{end-6,y}};
    SolidBrush knob(Color(255,240,218,157));g.FillPolygon(&knob,diamond,4);
    Pen edge(Color(255,108,82,36),1);g.DrawPolygon(&edge,diamond,4);
    const auto help=state.keys_enabled?state.keys[Less].label+L"  LESS      "+state.keys[More].label+L"  MORE":L"HOTKEYS OFF - CHECK INI";
    fitted_text(g,help,36,126,380,9,Color(240,185,184,166));
    fitted_text(g,state.keys[Toggle].label+L"  TOGGLE",531,126,113,9,Color(240,159,165,151));
    text(g,L"BUILD " KILROY_WIDE(KILROY_BUILD_STRING),436,126,9,Color(180,126,134,125));
}

bool save_hud_preview(const wchar_t* path, const HudState& state) {
    GdiplusStartupInput input;ULONG_PTR token=0;
    if(GdiplusStartup(&token,&input,nullptr)!=Ok)return false;
    bool ok=false;
    {
        Bitmap image(1360,312,PixelFormat32bppPARGB);Graphics g(&image);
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
void Hud::show(float factor,bool enabled,bool available,ULONGLONG now) {
    startup_=false;
    target_=factor*100;enabled_=enabled;available_=available;last_=now;
    if(!active_){began_=now;displayed_=target_;active_=true;reported_=false;}
}
void Hud::welcome(float factor,bool enabled,bool available,ULONGLONG now) {
    target_=factor*100;displayed_=target_;enabled_=enabled;available_=available;
    last_=began_=now;active_=true;startup_=true;reported_=false;
}
void Hud::hide(){if(window_)ShowWindow(window_,SW_HIDE);}
void Hud::tick(HWND game,ULONGLONG now) {
    if(!window_||!active_||!game){hide();return;}
    const float elapsed=static_cast<float>(now-last_);
    const auto motion=hud_motion(static_cast<float>(now-began_),elapsed,startup_);
    if(motion.finished){active_=false;hide();return;}
    RECT client{};if(!GetClientRect(game,&client)||client.right<100||client.bottom<100){hide();return;}
    POINT origin{};if(!ClientToScreen(game,&origin)){error("ClientToScreen",GetLastError());hide();return;}
    if(owner_!=game){
        SetLastError(0);const auto previous=SetWindowLongPtrW(window_,GWLP_HWNDPARENT,reinterpret_cast<LONG_PTR>(game));
        const DWORD err=GetLastError();if(!previous&&err)error("Set owner",err);else owner_=game;
    }
    const float scale=std::clamp(static_cast<float>(client.bottom)/1080.0f,0.75f,1.5f);
    const int width=static_cast<int>(680*scale),height=static_cast<int>(156*scale);
    if(!surface(width,height)){hide();return;}
    const float dt=std::min(100.0f,static_cast<float>(now-(tick_?tick_:now)));tick_=now;
    displayed_+=(target_-displayed_)*(1.0f-std::exp(-dt/85.0f));
    const float alpha=motion.alpha;
    {
        Bitmap frame(width_,height_,width_*4,PixelFormat32bppPARGB,static_cast<BYTE*>(pixels_));
        Graphics g(&frame);g.SetCompositingMode(CompositingModeSourceCopy);g.Clear(Color(0,0,0,0));
        g.ScaleTransform(scale,scale);paint_hud(g,{displayed_,enabled_,available_,startup_,keys_,keys_enabled_});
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
    if(!reported_&&alpha>0.9f&&logger_){
        const auto* pixels=static_cast<const BYTE*>(pixels_);size_t visible=0;
        for(size_t i=3;i<static_cast<size_t>(width_)*height_*4;i+=4)if(pixels[i]>128)++visible;
        char line[384];sprintf_s(line,"HUD PRESENT kind=%s game=%p client=%ldx%ld at=%ld,%ld size=%dx%d alpha=%u visible_pixels=%zu visible=%d dpi=%u",
            startup_?"welcome":"slider",game,client.right,client.bottom,position.x,position.y,width,height,blend.SourceConstantAlpha,visible,IsWindowVisible(window_),GetDpiForWindow(window_));
        logger_(line);reported_=true;last_error_=0;
    }
}
}
