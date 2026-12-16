#pragma once
#include <gdiplus.h>
#include <cmath>

// Original, resolution independent ornament for both shapes of the Wind HUD.
// Measurements are in logical pixels relative to the top of the card.
namespace kilroy::illuminated {
using namespace Gdiplus;
inline const Color bronze(255,157,111,56), gilt(255,240,204,127), ivory(255,255,245,201);
inline void diamond(Graphics& g,float x,float y,float w,float h,Color c){
    PointF p[]={{x,y-h},{x+w,y},{x,y+h},{x-w,y}};
    SolidBrush b(c);g.FillPolygon(&b,p,4);
}
inline void star(Graphics& g,float x,float y,float r,Color c){
    const float k=r*.19f;
    PointF p[]={{x,y-r},{x+k,y-k},{x+.75f*r,y},{x+k,y+k},{x,y+r},{x-k,y+k},{x-.75f*r,y},{x-k,y-k}};
    SolidBrush b(c);g.FillPolygon(&b,p,8);
}
// Hand-engraved leaf sprays, mirrored on the two ends of each rule.
inline void flourish(Graphics& g,float x,float y,float scale,Color tone){
    auto save=g.Save();g.TranslateTransform(x,y);g.ScaleTransform(scale,std::abs(scale));
    Pen p(tone,.8f);
    g.DrawBezier(&p,0,0,16,1,27,-9,46,-1);
    g.DrawBezier(&p,18,-2,30,-8,32,7,44,2);
    g.DrawBezier(&p,30,-4,42,-12,53,1,60,0);
    for(int j=0;j<4;++j){
        auto leaf=g.Save();g.TranslateTransform(8.f+10*j,-2.f-(j%2)*2);g.RotateTransform(j%2?18.f:-23.f);
        GraphicsPath blade;
        blade.AddBezier(0,0,3,-3,7,-2,10,-1);blade.AddBezier(10,-1,6,0,4,2,0,0);
        SolidBrush b(tone);g.FillPath(&b,&blade);g.Restore(leaf);
    }
    star(g,63,0,3.2f,tone);diamond(g,71,0,2.5f,1.15f,tone);
    g.Restore(save);
}
// Decorative eight-point rose. Its face carries the mode colour.
// No needle or bearing is shown because the wind reader reports strength.
inline void rose(Graphics& g,float x,float y,Color c){
    auto save=g.Save();g.TranslateTransform(x,y);
    Pen ring(Color(176,211,177,105),.7f),fine(Color(146,155,133,80),.58f);
    SolidBrush shadow(Color(226,7,22,23));
    g.FillEllipse(&shadow,-28,-28,56,56);
    for(int r:{16,21,25,27})g.DrawEllipse(&ring,-r,-r,2*r,2*r);
    for(int j=0;j<32;++j){g.DrawLine(&fine,0,-24,0,j%4?-22:-18);g.RotateTransform(11.25f);}
    for(int j=0;j<8;++j){
        int len=j%2?16:24;
        Point a[]={{0,-len},{-4,-5},{0,0}},b[]={{0,-len},{4,-5},{0,0}};
        SolidBrush face(j%2?bronze:gilt),shade(Color(255,116,82,37));
        g.FillPolygon(&face,a,3);g.FillPolygon(&shade,b,3);
        if(!(j%2))diamond(g,0,-27,1.8f,3.9f,gilt);
        g.RotateTransform(45.f);
    }
    diamond(g,0,0,8,8,gilt);diamond(g,0,0,7,7,Color(255,6,27,23));
    diamond(g,0,0,5.5f,5.5f,c);star(g,-1,-1,3.3f,ivory);
    g.Restore(save);
}

inline void corner(Graphics& g){
    Pen quill(gilt,.88f),under(bronze,1.25f);
    g.DrawBezier(&quill,9,42,9,24,16,10,49,10);
    g.DrawBezier(&under,10,26,20,25,22,15,20,11);
    g.DrawBezier(&quill,12,33,15,26,10,15,33,13);
    g.DrawBezier(&quill,11,31,11,22,25,22,19,17);
    g.DrawBezier(&quill,19,17,16,14,15,21,19,19);
    Point petals[]={{11,20},{12,12},{22,10},{15,15}};
    SolidBrush foil(gilt);g.FillPolygon(&foil,petals,4);
    diamond(g,10,44,1.5f,3,gilt);diamond(g,51,10,3,1.5f,gilt);
}
// Dappled lacquer, fine textile grain and a warm bevel under the gilding.
inline void grain(Graphics& g,GraphicsPath& outline,int w,int h){
    struct Tile{
        std::array<unsigned,256*256> data{};
        Tile(){
            for(int y=0;y<256;++y)for(int x=0;x<256;++x){
                unsigned a=(y*256u+x)*0x9e3779b9u;a=(a^(a>>13))*0x7feb352du;
                const float wave=std::sin(.02454369f*(x+2*y))+std::cos(.02454369f*(3*x-y));
                const int value=int((int(a>>24)-128)*.115f+wave*3)+((x+y)%4==0?4:0);
                data[y*256+x]=value>0?(unsigned(value)<<24)|(unsigned(value*3/5)<<16)|(unsigned(value*4/5)<<8)|unsigned(value):
                                      unsigned(-value)*0x02000000u;
            }
        }
    };
    static Tile tile;
    auto original=g.Save();g.SetClip(&outline,CombineModeIntersect);
    g.SetSmoothingMode(SmoothingModeNone);
    Bitmap map(256,256,1024,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(tile.data.data()));
    TextureBrush grainBrush(&map,WrapModeTile);grainBrush.ScaleTransform(.75f,.75f);
    g.FillRectangle(&grainBrush,0,0,w,h);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    for(int side:{0,1}){
        auto at=g.Save();
        g.TranslateTransform(side?float(w):0.f,h*.47f);
        Pen engrave(Color(41,196,164,106),.7f);
        for(int r:{69,73,84,110,113})g.DrawEllipse(&engrave,-r,-r,r*2,r*2);
        for(int i=0;i<60;++i){
            g.DrawLine(&engrave,0,84,0,i%5==0?108:89);
            if(i%5==0)diamond(g,0,97,2.8f,8,Color(38,244,186,96));
            g.RotateTransform(6.f);
        }
        g.Restore(at);
    }
    g.Restore(original);
}

inline void frame(Graphics& g,int w,int h){
    const float r=float(w)-6,b=float(h)-6;
    PointF corners[]={{19,6},{r-13,6},{r,19},{r,b-13},{r-13,b},{19,b},{6,b-13},{6,19}};
    GraphicsPath border;border.AddPolygon(corners,8);
    // Cached with the plate. Use the existing transparent margin around
    // the bevel and bias the penumbra slightly toward the lower edge.
    const auto shadowState=g.Save();
    // Keep the clear space beside the crest. Shift the top of the shadow
    // under the rim without clipping the side and bottom feathering.
    g.TranslateTransform(0.f,3.35f);
    g.ScaleTransform(1.f,1.f-2.8f/b);
    for(const auto layer:{10,9,8,7,6,5}){
        const int d=11-layer;
        Pen penumbra(Color(BYTE(4+d*d),4,12,13),float(layer));
        penumbra.SetLineJoin(LineJoinRound);
        g.DrawPath(&penumbra,&border);
    }
    g.Restore(shadowState);
    LinearGradientBrush wash(Point(0,6),Point(0,h),Color(253,23,48,43),Color(253,9,20,21));
    Color stops[]={Color(254,30,57,52),Color(254,12,30,30),Color(253,7,23,26),Color(254,27,35,28)};
    REAL at[]={0,.24f,.72f,1};wash.SetInterpolationColors(stops,at,4);
    g.FillPath(&wash,&border);grain(g,border,w,h);
    Pen shadow(Color(230,8,11,8),4.f);g.DrawPath(&shadow,&border);
    LinearGradientBrush metal(Point(0,0),Point(w,h),gilt,bronze);
    Color foil[]={gilt,Color(255,140,95,55),ivory,Color(255,162,107,48),gilt};
    REAL pos[]={0,.22f,.49f,.76f,1};metal.SetInterpolationColors(foil,pos,5);
    Pen edge(&metal,1.55f);g.DrawPath(&edge,&border);
    PointF inner[]={{21,10},{r-15,10},{r-4,21},{r-4,b-15},{r-15,b-4},{21,b-4},{10,b-15},{10,21}};
    Pen hair(Color(185,179,139,83),.72f);g.DrawPolygon(&hair,inner,8);
    for(int i=0;i<4;++i){
        auto save=g.Save();g.TranslateTransform(i&1?float(w):0.f,i&2?float(h):0.f);
        g.ScaleTransform(i&1?-1.f:1.f,i&2?-1.f:1.f);corner(g);g.Restore(save);
    }
    for(int i=0;i<2;++i){
        auto saved=g.Save();g.TranslateTransform(i?float(w):0.f,0.f);g.ScaleTransform(i?-1.f:1.f,1.f);
        for(int j=0;j<12;++j){
            float x=61.f+8*j;diamond(g,x,8,1.48f,.75f,j%3?bronze:gilt);
            diamond(g,x,b-2,1.48f,.75f,j%3?bronze:gilt);
        }
        g.Restore(saved);
    }
    const float m=w*.5f;
    for(float sign:{-1.f,1.f}){
        g.DrawLine(&hair,m+sign*9,b-7,m+sign*65,b-4);
        diamond(g,m+sign*14,b-4,3,1.7f,gilt);
    }
    diamond(g,m,b-4,9,3.6f,gilt);diamond(g,m,b-4,6,2.4f,Color(255,27,45,38));
    star(g,m,b-4,3.1f,ivory);
}
inline void seal(Graphics& g,float mid,Color gem){
    const auto origin=g.Save();g.TranslateTransform(mid,3.f);
    SolidBrush night(Color(255,9,29,30));
    Pen light(gilt,1.f),fine(bronze,.8f),dark(Color(240,48,32,25),2.8f);
    for(int i:{-1,1}){
        const auto mirror=g.Save();g.ScaleTransform(float(i),1.f);
        // Split feathers along the shoulder of the seal.
        GraphicsPath wing;
        wing.AddBezier(16,-9,43,-17,66,2,110,-13);
        wing.AddBezier(110,-13,89,6,55,5,19,9);
        wing.CloseFigure();
        g.FillPath(&night,&wing);g.DrawPath(&dark,&wing);g.DrawPath(&light,&wing);
        for(int j=0;j<3;++j){
            int tip=97-j*19;
            g.DrawBezier(&fine,17,6-j*5,40,8-j*6,tip-14,-2-j,tip,-7+j);
            g.DrawBezier(&light,20,7-j*5,40,6-j*6,tip-9,-1-j,tip,-7+j);
        }
        g.DrawBezier(&light,19,-4,35,-32,59,-1,84,-14);
        g.DrawBezier(&light,19,-4,29,-18,44,-5,35,-3);
        g.DrawBezier(&fine,19,11,43,19,46,6,75,9);
        diamond(g,52,-12,4,2.1f,gilt);star(g,93,-16,3.6f,ivory);
        diamond(g,118,3,6,2.6f,gilt);diamond(g,130,3,2,2,bronze);
        for(int q=0;q<6;++q){
            float x=47.f+q*7;
            diamond(g,x,4.f-q*.85f,1.6f,.85f,ivory);
        }
        g.Restore(mirror);
    }
    g.FillEllipse(&night,-23,-23,46,46);
    g.DrawEllipse(&dark,-23,-23,46,46);g.DrawEllipse(&light,-23,-23,46,46);
    g.DrawEllipse(&fine,-20,-20,40,40);g.DrawEllipse(&fine,-14,-14,28,28);
    for(int i=0;i<16;++i){
        g.DrawLine(&light,0,-20,0,i%2?-18:-15);
        if(!(i%2))diamond(g,0,-22,1.6f,3,gilt);
        g.RotateTransform(22.5f);
    }
    for(int j=0;j<4;++j){
        Point a[]={{0,-18},{5,-5},{0,0}},d[]={{0,-18},{-5,-5},{0,0}};
        SolidBrush f(gilt),shade(bronze);g.FillPolygon(&f,a,3);g.FillPolygon(&shade,d,3);
        g.RotateTransform(90.f);
    }
    for(int radius=20;radius>=9;radius-=2){
        SolidBrush halo(Color(21,gem.GetR(),gem.GetG(),gem.GetB()));
        g.FillEllipse(&halo,-radius,-radius,radius*2,radius*2);
    }
    diamond(g,0,0,10,13,ivory);diamond(g,0,0,8.8f,11.6f,Color(255,8,28,27));
    diamond(g,0,0,7,9.8f,gem);
    Point facet[]={{0,0},{7,0},{0,10},{-7,0}};
    SolidBrush shade(Color(128,7,41,29));g.FillPolygon(&shade,facet,4);
    star(g,-1,-2,5.4f,Color(255,255,255,240));
    g.Restore(origin);
}
}
