#pragma once
#include "panel_motion.hpp"
#include "wind_labels.hpp"
#include <gdiplus.h>
#include "valley_motion.hpp"
#include "illuminated.hpp"
#include <memory>

namespace kilroy::panel_art {
using namespace Gdiplus;
constexpr float turn=6.28318530718f;
inline float cycle(float n){return n-std::floor(n);}
inline Color tint(Color c,float a){
    return Color(static_cast<BYTE>(std::clamp(a,0.f,255.f)),c.GetR(),c.GetG(),c.GetB());
}
inline void rounded(Pen& p){p.SetStartCap(LineCapRound);p.SetEndCap(LineCapRound);p.SetLineJoin(LineJoinRound);}

inline Color background(){return Color(255,8,23,22);}
inline void bloom(Graphics& g,float x,float y,float r,Color c,float alpha){
    for(int i=1;i<=9;++i){
        float size=r*i/9;SolidBrush b(tint(c,alpha*(10-i)/44.f));
        g.FillEllipse(&b,x-size,y-size,2*size,2*size);
    }
}
inline void draw(Graphics& g,const WindDisplay& v,Color c,PanelFrame frame){
    using namespace valley;
    if(!frame.valid())return;
    const bool adaptive=v.mode==Mode::Adaptive;
    const bool live=panel_signal(v);
    const bool useSky=adaptive && frame.sky.active && v.operational && !v.yielding &&
        v.field.status==FieldStatus::Live && v.field.kind!=Weather::Unknown;
    const auto w=useSky?frame.sky.layers:single_sky(adaptive&&live?unsigned(panel_weather(v)):0);
    const float t=useSky?frame.sky.phase:(live?frame.time:0.f);
    const float power=(live||useSky) && v.actual>0 ? (frame.power<0?panel_power(v):frame.power):0;
    const float phase=t*tau;
    const auto state=g.Save();
    const auto box=panorama_rect(frame.cinematic);
    g.TranslateTransform(box.x,box.y);
    if(frame.cinematic)g.ScaleTransform(box.zoom,box.zoom);
    g.SetClip(Rect(0,0,412,158),CombineModeIntersect);
    // Always overwrite every pixel inside the clip. At fractional DPI
    // an antialiased background can retain a previous frame at the edge.
    g.SetSmoothingMode(SmoothingModeNone);
    SolidBrush back(background());g.FillRectangle(&back,-2,-2,416,162);
    // Use opaque plates and interpolate integer channels before compositing.
    // The original plates are never used as scratch, even on a fast retarget.
    unsigned* px=living_landscape(w,frame,t,power,live||useSky);
    const auto lighting=light_at(frame.previewHour,w);
    const bool timed=frame.timed() && w[0]<1.f;
    Bitmap image(W,H,W*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(px));
    g.SetSmoothingMode(SmoothingModeNone);
    // This 2x plate is resampled on every animated frame. Keep vector details antialiased below.
    g.SetInterpolationMode(InterpolationModeNearestNeighbor);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    g.DrawImage(&image,Rect(0,0,W/2,H/2),0,0,W,H,UnitPixel);
    g.SetPixelOffsetMode(PixelOffsetModeDefault);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    const Color light(255,255,222,151),ice(255,224,255,250);
    const float solar=timed?lighting.sun:w[1]+w[4]*.67f+w[3]*.32f;
    const float sunX=timed?lighting.sx*.5f:170.f,sunY=timed?lighting.sy*.5f:37.f;
    if(solar>.001f){
        bloom(g,sunX,sunY,46+5*std::sin(phase*2),light,solar*122);
        for(int i=0;i<5;++i){
            float x=sunX+(i-2)*36+7*std::sin(phase+i);
            PointF pts[]={{sunX-8,sunY+1},{sunX-3,sunY+1},{x+8,103},{x-12,103}};
            SolidBrush b(tint(light,solar*(12+5*std::cos(phase+i))));g.FillPolygon(&b,pts,4);
        }
    }
    // Wind in the pennants. Their shape changes continuously with speed,
    // and the trailing ends move out of phase. At zero they droop.
    for(int j=0;j<3;++j){
        float x=j==0?286.f:j==1?311.5f:211.5f,y=j==0?32.f:j==1?24.f:54.5f;
        PointF banner[22];
        for(int k=0;k<=10;++k){
            float u=k*.1f;
            const float rise=std::sin(u*6-phase*5+j)*u*(.37f+1.05f*power);
            float h=y+rise+u*(1-power)*2.f;
            float xx=x+u*(6.5f+power*6.5f);
            banner[k]={xx,h};banner[21-k]={xx,h+3.4f*(1-u)+.5f};
        }
        SolidBrush thread(tint(Color(255,231,152,54),238-w[3]*160));
        g.FillPolygon(&thread,banner,22);
        Pen hem(tint(light,192-w[3]*129),.52f);g.DrawLines(&hem,banner,11);
    }
    // A small lateen boat, with its shadow ribbon clipped to the water.
    // It heels into the gusts. The sail reefs in rain, snow and storms.
    if(live||useSky){
        auto origin=g.Save();
        float heave=.42f*std::sin(phase*8)+.26f*std::cos(phase*5);
        const float x=159+9*std::sin(phase),y=102+heave;
        const float reef=1-.78f*(w[7]+w[6]+w[5]);
        const float alpha=1-.62f*w[3];
        g.TranslateTransform(x,y);g.RotateTransform((1+3*power)*std::sin(phase*5));
        SolidBrush hull(tint(Color(255,8,24,26),246*alpha));
        PointF keel[]={{-6,0},{7,0},{4,2},{-4,2}};
        g.FillPolygon(&hull,keel,4);
        Pen mast(tint(Color(255,33,39,28),230*alpha),.7f);
        g.DrawLine(&mast,0,-11,0,1);
        GraphicsPath sail;
        sail.AddBezier(.4f,-10*reef,2.2f,-6*reef,5.3f,-6*reef,5.5f,-1.f);
        sail.AddLine(5.5f,-1.f,.4f,-1.f);sail.CloseFigure();
        SolidBrush canvas(tint(Color(255,255,227,162),226*alpha));
        g.FillPath(&canvas,&sail);
        PointF jib[]={{-.7f,-8*reef},{-.7f,-1},{-4.8f,-1}};
        SolidBrush amber(tint(Color(255,176,105,46),245*alpha));g.FillPolygon(&amber,jib,3);
        g.Restore(origin);
        for(int i=0;i<5;++i){
            float d=std::sin(phase*8+i)*.75f;
            Pen glint(tint(i%2?light:Color(255,6,26,28),alpha*(165-i*27)),.64f);
            g.DrawLine(&glint,x-5+d+i,y+2.5f+i*.9f,x+4+d-i*.4f,y+2.5f+i*.9f);
        }
    }

    if(w[4]>.001f)for(int i=0;i<27;++i){
        const float f=cycle(t*(3+i%3)+rand2(i,7));
        float x=420*f-5,y=19+85*rand2(i,31)+6*std::sin(f*tau*3+i);
        Pen leaf(tint(i%2?light:Color(255,243,129,58),w[4]*234*std::sin(f*3.14159f)),1.6f);
        g.DrawBezier(&leaf,x,y,x+2,y-2,x+3,y+2,x+5,y+2*std::cos(f*31+i));
    }

    // The wide view keeps the water and reflection visible across the foreground.
    if(frame.cinematic){g.Restore(state);return;}
    LinearGradientBrush veil(Point(0,91),Point(0,159),Color(0,6,21,22),Color(255,6,20,22));
    Color stops[]={Color(0,6,21,22),Color(199,5,20,21),Color(255,6,20,22)};
    REAL pos[]={0,.49f,1};veil.SetInterpolationColors(stops,pos,3);g.FillRectangle(&veil,0,91,412,67);
    // Streamlines visualise applied wind. They are not a made-up history chart.
    const float speed=(live||useSky)?frame.flow:0.f;
    const float size=power*(v.mode==Mode::Serenity?6:11);
    Pen ticks(Color(115,212,178,110),.68f);
    for(int i=0;i<=40;++i){
        const float x=16+i*9.5f;g.DrawLine(&ticks,x,155.f,x,i%5?153.5f:151.f);
    }
    for(int lane=-2;lane<=2;++lane){
        const auto path=[&](float u){
            const float a=tau*(u*1.28f-speed+.058f*lane);
            const float b=tau*(u*2.6f-2*speed-.036f*lane+t);
            const float y=132+lane*3.8f+(2.4f+size)*(.7f*std::sin(a)+.3f*std::sin(b))*std::sin(u*3.14159f);
            return PointF(12+388*u,y);
        };
        PointF line[81];for(int j=0;j<=80;++j)line[j]=path(j/80.f);
        Color color=std::abs(lane)==2?light:c;
        Pen hazePen(tint(color,lane?13.f:27.f),lane?3.f:6.f),strand(tint(color,lane?93.f:191.f),lane?.72f:1.4f);
        g.DrawLines(&hazePen,line,81);g.DrawLines(&strand,line,81);
        if(power<=0)continue;
        const float head=cycle(speed+.46f+lane*.215f);
        const float fade=sat(std::min(head,1-head)*12);
        PointF trail[16];
        for(int j=0;j<16;++j)trail[j]=path(std::max(0.f,head-(15-j)*.009f));
        Pen beam(tint(color,215*fade),1.3f);g.DrawLines(&beam,trail,16);
        auto tip=trail[15];bloom(g,tip.X,tip.Y,6.f,color,115*fade);
        illuminated::star(g,tip.X,tip.Y,lane?2.1f:3.3f,tint(ice,250*fade));
    }
    if(v.mode==Mode::Manual){
        illuminated::diamond(g,16+380*std::clamp(v.preference,0,100)*.01f,152,3,4,light);
    }
    g.Restore(state);
}
}
