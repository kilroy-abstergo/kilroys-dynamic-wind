#pragma once
#include <gdiplus.h>

// Kilroy's signature. These curves use a local coordinate system with the
// centre of the card border at (0,0). Only the nose and fingers wrap over it.
// Drawing in the HUD context keeps the mark on the same alpha/scale as the
// frame and avoids disk access, image codecs and an extra overlay window.
namespace kilroy {
inline void draw_signature(Gdiplus::Graphics& g){
    using namespace Gdiplus;
    const auto outer=g.Save();
    g.TranslateTransform(71.f,6.f);
    g.ScaleTransform(.058f,.058f);
    const Color ink(255,18,24,24),brass(255,230,167,51);
    SolidBrush cream(Color(255,255,233,183)),honey(brass),
        white(Color(255,255,245,219)),black(ink);
    Pen edge(ink,30.f),fine(ink,21.f);
    for(auto p:{&edge,&fine}){
        p->SetStartCap(LineCapRound);p->SetEndCap(LineCapRound);p->SetLineJoin(LineJoinRound);
    }
    // Two wind strokes swept back above his left ear.
    for(int i=0;i<2;++i){
        const auto flick=g.Save();
        g.TranslateTransform(i?-365.f:-417.f,i?-307.f:-340.f);
        if(i)g.ScaleTransform(.67f,.70f);
        GraphicsPath stroke;
        stroke.AddBezier(0,0,24,-77,150,-142,184,-109);
        stroke.AddBezier(184,-109,110,-81,61,-48,0,0);
        stroke.CloseFigure();g.FillPath(&honey,&stroke);g.DrawPath(&fine,&stroke);
        g.Restore(flick);
    }
    // Ear cups sit behind the head.
    for(float side:{1.f,-1.f}){
        const auto t=g.Save();g.ScaleTransform(side,1.f);
        GraphicsPath ear;
        ear.AddBezier(-274,-116,-391,-323,-521,-96,-351,-18);
        ear.AddLine(-351,-18,-262,-14);
        ear.CloseFigure();g.FillPath(&cream,&ear);g.DrawPath(&edge,&ear);
        GraphicsPath inner;
        inner.AddBezier(-378,-134,-403,-91,-335,-62,-352,-29);
        inner.AddLine(-352,-29,-291,-16);
        inner.AddBezier(-291,-16,-310,-81,-322,-138,-378,-134);
        inner.CloseFigure();g.FillPath(&honey,&inner);
        g.DrawBezier(&fine,-372,-134,-351,-137,-324,-101,-314,-66);
        g.Restore(t);
    }
    GraphicsPath head;
    head.AddBezier(-325,-20,-335,-257,-201,-417,0,-417);
    head.AddBezier(0,-417,195,-417,328,-246,322,-20);
    head.CloseFigure();g.FillPath(&cream,&head);
    GraphicsPath shade;
    shade.AddBezier(-55,-409,177,-416,286,-132,267,-42);
    shade.AddBezier(267,-42,128,-30,-159,-28,-325,-43);
    shade.AddLine(-325,-43,-325,-12);shade.AddLine(-325,-12,323,-12);
    shade.AddBezier(323,-12,331,-256,197,-444,-55,-409);
    shade.CloseFigure();g.FillPath(&honey,&shade);g.DrawPath(&edge,&head);

    // Dark, offset pupils keep the downward glance legible at 75% scale.
    for(float side:{-1.f,1.f}){
        const auto t=g.Save();
        g.TranslateTransform(side*105.f,-155.f);
        g.RotateTransform(side* -9.f);
        g.FillEllipse(&white,-79,-101,158,202);
        g.FillEllipse(&black,1,0,66,88);
        g.DrawEllipse(&fine,-79,-101,158,202);
        g.Restore(t);
    }

    // The only ledge is the existing thin frame painted behind Kilroy.
    // The two little hands each wrap three overlapping fingers over the border.
    for(float side:{1.f,-1.f}){
        const auto hand=g.Save();g.ScaleTransform(side,1.f);
        for(int i=0;i<3;++i){
            const auto t=g.Save();
            g.TranslateTransform(-683.f+i*90.f,i==1?-13.f:0.f);
            g.RotateTransform(8.f);
            GraphicsPath finger;
            finger.AddBezier(-49,21,-61,-105,43,-119,56,-34);
            finger.AddBezier(56,-34,62,18,64,71,4,71);
            finger.AddBezier(4,71,-26,71,-46,56,-49,21);
            finger.CloseFigure();
            g.FillPath(&cream,&finger);
            GraphicsPath warm;
            warm.AddBezier(-42,31,45,78,7,-48,49,-51);
            warm.AddBezier(49,-51,82,91,-15,100,-42,31);
            warm.CloseFigure();g.FillPath(&honey,&warm);g.DrawPath(&fine,&finger);
            g.Restore(t);
        }
        g.Restore(hand);
    }
    // Keep the bridge open. The tip ends above the first title glyphs.
    GraphicsPath nose;
    nose.AddBezier(-87,-31,-127,103,-91,176,0,176);
    nose.AddBezier(0,176,87,176,124,102,87,-30);
    g.FillPath(&cream,&nose);
    GraphicsPath tip;
    tip.AddBezier(53,-58,106,119,22,183,-77,129);
    tip.AddBezier(-77,129,-9,232,137,164,89,-27);
    tip.AddLine(89,-27,53,-58);
    g.FillPath(&honey,&tip);
    g.DrawPath(&fine,&nose);
    g.Restore(outer);
}
}
