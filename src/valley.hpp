#pragma once
#include <array>
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "panel_motion.hpp"

namespace kilroy::valley {
// The landscape is drawn at 2x design density. All climates share the same
// ridges, pines, shoreline and masonry, including their reflection coordinates.
constexpr int W=824,H=316,shore=188;
constexpr float tau=6.28318530718f;
struct Shade{
    float r,g,b;
    Shade(float x,float y,float z):r(x),g(y),b(z){}
    Shade(unsigned n=0):r(float((n>>16)&255)),g(float(n>>8&255)),b(float(n&255)){}
    Shade operator*(float a)const{return {r*a,g*a,b*a};}
    Shade operator+(Shade a)const{return {r+a.r,g+a.g,b+a.b};}
    unsigned pack()const{
        auto channel=[](float n){return unsigned(std::clamp(n+.5f,0.f,255.f));};
        return 0xff000000u|(channel(r)<<16)|(channel(g)<<8)|channel(b);
    }
};
inline float sat(float t){return std::clamp(t,0.f,1.f);}
inline float ease(float t){t=sat(t);return t*t*(3-2*t);}
inline Shade mix(Shade a,Shade b,float w){w=sat(w);return a*(1-w)+b*w;}
inline float sq(float x){return x*x;}
inline float rand2(int x,int y){
    unsigned a=unsigned(x)*1597334677u+unsigned(y)*3812015801u;
    a=(a^(a>>16))*0x7feb352du;a=(a^(a>>15))*0x846ca68bu;
    return (a^(a>>16))*(1.f/4294967296.f);
}
inline float noise(float x,float y){
    int i=int(std::floor(x)),j=int(std::floor(y));float u=ease(x-i),v=ease(y-j);
    return (rand2(i,j)*(1-u)+rand2(i+1,j)*u)*(1-v)+(rand2(i,j+1)*(1-u)+rand2(i+1,j+1)*u)*v;
}
inline float fb(float x,float y){
    float out=0,a=.52f;
    for(int k=0;k<6;++k){out+=a*noise(x,y);float nx=1.77f*x-1.13f*y+27;
        y=1.13f*x+1.77f*y+32;x=nx;a*=.51f;}
    return out;
}
struct Palette{Shade high,low,cloud,stone,trees,light;float cover,haze,sun;};
inline const Palette skies[]={
 {0x071a20,0xe4b976,0x285050,0x23484a,0x071f23,0xffcf76,.32f,.14f,0},
 {0x216e89,0xffdda1,0xffedd2,0x355965,0x15372d,0xffdc88,.13f,.09f,1},
 {0x305462,0xffc786,0x52676a,0x354b4f,0x152d2e,0xffbb68,.62f,.18f,.37f},
 {0x607f80,0xffe9c7,0xa2afad,0x56757a,0x1a3437,0xffddaf,.49f,.80f,.16f},
 {0x164e58,0xffb456,0xb86032,0x534937,0x252821,0xff9741,.35f,.10f,.73f},
 {0x092739,0x86b4c4,0x203e4d,0x204456,0x06242a,0xb4ddeb,.77f,.40f,0},
 {0x396778,0xffeed4,0x8fb0ba,0x486b76,0x183c48,0xffebd6,.43f,.27f,.24f},
 {0x03151b,0x96d2ce,0x0e3039,0x163238,0x051e22,0xdbfffb,.76f,.23f,0}
};
struct Ridge{
    std::array<float,W> y{},pine{};
    void forest(int layer,int height){
        for(int i=0;i<height*6+140;++i){
            int x=int(rand2(i,layer)*W);if(x>=W)continue;
            float h=height*(.12f+.88f*rand2(i,layer+42));
            int r=int(h*.21f);
            for(int j=-r;j<=r;++j)if(x+j>=0 && x+j<W){
                const float tip=h*(1-std::abs(j)/float(r+1))*(.7f+rand2(i,j)*.3f);
                pine[x+j]=std::max(pine[x+j],tip);
            }
        }
    }
};
using Plate=std::array<unsigned,W*H>;
struct Atlas{
    Plate maps[8]{};
    enum Region : uint8_t {Terrain,Sky,Window,Lake,Forest};
    // Static geometry is shared by lighting, cloud occlusion and water.
    std::array<uint8_t,W*H> regions{};
    struct Empty {};
    explicit Atlas(Empty){}
    explicit Atlas(bool unlit=false){generate(unlit);}
    void generate(bool unlit){
        Ridge peaks,mid,bank,front;
        for(int x=0;x<W;++x){
            float u=float(x);
            const float detail=fb(u/29,26)*27+noise(u*.45f,2)*3;
            peaks.y[x]=std::min({42+std::abs(u-173)*.54f,70+std::abs(u-90)*.82f,
                58+std::abs(u-236)*.67f,93+std::abs(u-411)*.62f,
                73+std::abs(u-478)*.61f,51+std::abs(u-781)*.51f,137.f})+detail-14;
            mid.y[x]=119+fb(u/82,32)*37+19*std::sin(u*.018f+1)+9*std::sin(u*.033f);
            bank.y[x]=std::min({133+std::abs(u-606)*.47f,131+std::abs(u-753)*.33f,
                126+u*.26f,180.f})+fb(u/26,67)*21-9;
            if(x>548&&x<650)bank.y[x]=std::min(bank.y[x],140+detail*.31f);
            front.y[x]=std::min(272.f,148+std::min(u,W-u)*.55f)+detail-10;
        }
        mid.forest(11,10);bank.forest(41,19);front.forest(16,63);
        // Quantised building materials are shaded with each sky independently.
        std::array<uint8_t,164*156> city{};
        auto box=[&](int x,int y,int w,int h,uint8_t ink){
            for(int j=std::max(0,y);j<std::min(156,y+h);++j)
                for(int i=std::max(0,x-520);i<std::min(164,x-520+w);++i)city[j*164+i]=ink;
        };
        auto tower=[&](int x,int y,int r,int roof){
            box(x-r,y,2*r,155-y,1);box(x-r,y,r/2,155-y,2);
            box(x-r-2,y,2*r+4,3,3);box(x-r-1,y+5,2*r+2,2,2);
            for(int j=0;j<roof;++j){
                int q=1+int((r+2)*sq(float(j)/roof));
                box(x-q,y-roof+j,2*q,1,3);box(x-q,y-roof+j,1,1,2);
            }
            box(x,y-roof-7,1,8,3);
            for(int j=y+10;j<142;j+=10)for(int i=x-r+3;i<x+r-1;i+=5)
                box(i,j,2,4,rand2(i,j)>.48f?4:3);
        };
        tower(572,93,7,23);tower(623,77,7,23);tower(600,58,10,33);
        tower(584,78,6,23);tower(611,90,9,24);tower(640,104,6,19);
        box(552,119,105,31,1);for(int x=553;x<657;x+=5)box(x,116,3,4,1);
        tower(559,111,6,16);tower(594,98,9,28);tower(631,109,8,17);tower(654,117,5,16);
        for(int x=565;x<648;x+=7)box(x,127,2,4,4);
        // Each arch is cut from the same weathered stone plate. Keep the
        // openings transparent so the fog, trees and snow show through them.
        std::vector<uint8_t> masonry(W*shore);
        auto ink=[&](int x,int y,uint8_t m){
            if(x>=0&&x<W&&y>=0&&y<shore)masonry[y*W+x]=m;
        };
        for(int x=0;x<144;++x){
            int u=422+x,top=143-x/12;
            float dx=float(x%24)-12;
            float crown=std::sqrt(std::max(0.f,100-dx*dx));
            for(int j=0;j<43;++j){
                if(j>19-crown && std::abs(dx)<10)continue;
                ink(u,top+j,j==0?2:j<4?3:j>16-crown&&std::abs(dx)<=10?2:1);
            }
            if(x%24<3){
                for(int j=1;j<7;++j)ink(u,top-j,j==6?2:3);
                ink(u+1,top-4,4);
            }
        }
        // Gatehouse at the opposite end of the viaduct, with a path back
        // down through the trees and a stone abutment below the road.
        for(int i=-80;i<=14;++i){
            int x=423+i;
            int y=142+int(std::max(0,-i-6)*.46f+2*noise(x*.21f,47));
            bank.y[x]=std::min(bank.y[x],float(y+4));
            for(int h=0;h<6;++h)ink(x,y+h,h==0?2:1);
        }
        for(int i=-8;i<=8;++i){
            const int x=423+i,roof=115+2*std::abs(i);
            for(int y=roof;y<151;++y){
                int inkId=y<132?3:std::abs(i)<4 && y>=138+std::abs(i)?5:i<-4?2:1;
                if(y==roof||y==132)inkId=2;
                if((std::abs(i)==5 && y>133&&y<138)||(i==0&&y==126))inkId=4;
                ink(x,y,static_cast<uint8_t>(inkId));
            }
        }
        for(int y=109;y<=115;++y)ink(423,y,3);
        for(int j=0;j<17;++j){
            const int x=350+j*4;
            for(int h=0;h<5;++h)ink(x,143+int(.46f*(417-x))+h,h?3:2);
        }

        // Tiny village tucked into the left bank. The windows are part
        // of the landscape, so the water mirror picks up the same lights.
        for(int i=0;i<18;++i){
            int x=130+int(rand2(i,101)*136),y=155+int(21*rand2(i,153));
            y=std::min(y,int(bank.y[x])-5);
            int size=4+i%4;
            if(i==8)size=8;
            for(int j=-size;j<=size;++j){
                int roof=i==8?3*(size-std::abs(j)):size-std::abs(j);
                for(int q=-roof;q<=10;++q)
                    ink(x+j,y+q,q<1?(q==-roof?2:3):j<0?1:5);
            }
            for(int j:{-2,2})for(int q=3;q<6;++q)ink(x+j,y+q,4);
        }
        // Serrated branch fans in the foreground. Needles and snow caps
        // are stable across all seven skies, including partial dissolves.
        std::vector<uint8_t> fir(W*H);
        for(int i=0;i<74;++i){
            int x=int(rand2(i,84)*177);if(i%2)x=W-1-x;
            const int foot=int(front.y[x])+19;
            const int height=int((50+95*rand2(i,22))*(1-.004f*std::min(x,W-1-x)));
            for(int j=0;j<height;++j){
                int y=foot-height+j;
                if(y<0||y>=H)continue;
                int reach=int(.185f*j*(.58f+.42f*std::sin(j*.63f))+.65f);
                for(int k=-reach;k<=reach;++k){
                    int u=x+k,v=y+int(std::abs(k)*.51f+rand2(k,j)*2);
                    if(u<0||u>=W||v>=H)continue;
                    fir[v*W+u]=uint8_t((j%9<2&&std::abs(k)>1)?2:1);
                    if(v+1<H)fir[(v+1)*W+u]=1;
                }
            }
        }

        for(int y=0;y<H;++y)for(int x=0;x<W;++x){
            const float u=float(x),v=float(y);
            const float n=rand2(x,y)-.5f;
            const float grain=n*9.f+(noise(u*.34f,v*.42f)-.5f)*6.f;
            const float edge=1-.26f*sq((u-411)/411)-.26f*sq((v-151)/187);
            const float vapor=fb(u*.009f+8,v*.019f+.1f)+n*.021f;
            const float windCloud=fb(u*.006f,v*.073f+.008f*u+14);
            const float dist=std::sqrt(sq(u-340)+sq(v-75));
            const float rays=noise((u-340)/(v+69)*24,20);
            const float fissure=fb((u-v*.69f)*.056f,v*.017f)+n*.11f;
            const float slope=peaks.y[std::max(0,x-5)]-peaks.y[std::min(W-1,x+5)];
            const float sunlit=sat(.42f+.06f*slope+(fissure-.48f)*2.8f);
            const float ripple=fb(u*.036f,v*.79f);
            const int reflected=std::clamp(int(u+21*(ripple-.5f)),0,W-1);
            auto material=x>=520&&x<684&&y<156?city[y*164+x-520]:0;
            if(!material && y<shore)material=masonry[y*W+x];
            {
                const bool trees=fir[y*W+x] || v>=front.y[x]-front.pine[x];
                const bool banked=v>=bank.y[x]-(material?0:bank.pine[x]);
                regions[y*W+x]=trees?Forest:y>=shore?Lake:banked?Terrain:material==4?Window:
                    material || v>=peaks.y[x] || v>=mid.y[x]-mid.pine[x]?Terrain:Sky;
            }
            // Stratified faces run down from the peaks towards the pass.
            const float ridge=std::abs(2*noise(u*.058f+(v*.046f)*(x>340?1:-1)+fissure,v*.021f)-1);
            const float cliff=sat(.55f*ridge+.4f*fissure+.21f*sunlit);
            float grout=((y%4==0)||((x+(y/4%2)*3)%7==0))?.78f:1.f;
            if(material==4)grout=1.f;
            for(int k=0;k<8;++k){
                const auto& p=skies[k];const bool frost=k==6;
                const float mist=p.haze;
                Shade col;
                if(y<shore){
                    float f=k==4?windCloud:vapor;
                    const float opacity=ease((f+p.cover*.62f-.668f)*5.4f);
                    col=mix(p.high,p.low,ease(v/147));
                    col=mix(col,mix(p.low,p.cloud,.21f+3.7f*(f+p.cover*.62f-.665f))*(1.12f-.5f*f),opacity);
                    if(!unlit)col=col+p.light*(p.sun*(.53f/(1+sq(dist/49))+.08f*rays));
                    if(!unlit&&k==0&&n>.495f&&y<100)col=col+Shade(0xe2ceae)*.72f;
                    if(!unlit && dist<17.f && (k==1||k==4||k==3||k==0))
                        col=mix(col,k==0?0xffeed0:0xfffbe6,(17-dist)*(k==3?.26f:1.f));
                    if(v>=peaks.y[x]){
                        col=mix(p.stone*.62f,p.low,.04f+.43f*sunlit+.25f*ridge);
                        float snow=ease(((frost?132.f:75.f)-v+46.f*(cliff-.49f)+3*n+7)/14);
                        col=mix(col,mix(0x94b6bc,0xfff7e9,sunlit),snow*(frost?.82f:.54f)*(.33f+cliff));
                        col=mix(col,p.low,(.54f+mist*.58f)*ease((v-peaks.y[x])/87)+mist*.49f);
                    }
                    if(v>=mid.y[x]-mid.pine[x]){
                        col=mix(p.stone,p.trees,.62f-fissure*.4f);
                        col=mix(col,p.low,mist*.46f+.35f*ease((v-124)/53));
                    }
                    if(material){
                        col=material==4?Shade(0xffd36b):material==5?p.trees*.85f:material==3?p.trees*.58f:material==2?
                            mix(p.stone,p.light,.57f):mix(p.trees,p.stone,.78f+grain*.029f);
                        col=col*grout;
                        if(material==1 || material==2)col=col+p.light*(k==7?.08f:.14f);
                        if(frost&&material==2)col=mix(col,0xf4ffff,.88f);
                    }
                    if(v>=bank.y[x]-(material?0:bank.pine[x])){
                        col=mix(p.trees,p.stone,.05f+.75f*fissure*fissure);
                        if(x>537&&x<690&&v>=bank.y[x]&&v<185){
                            float shelf=std::abs(noise((u-v*.13f)*.08f,v*.018f)-.5f);
                            col=mix(col,p.light,sat(.32f-shelf)*cliff);
                        }
                        if(frost)col=mix(col,0xe8f5ff,.84f*sat((bank.y[x]-v+6)*.16f));
                    }
                    if(k==3||k==5||k==6){
                        const float veil=.7f*ease((v+50*windCloud-124)/44)+.36f*ease((v-65)/90);
                        col=mix(col,p.low,mist*veil);
                    }
                }else{
                    const int sourceY=std::clamp(shore-1-int(.96f*(v-shore)+ripple*6),0,shore-1);
                    col=mix(Shade(maps[k][sourceY*W+reflected]&0xffffffu),p.high,.35f);
                    col=mix(col,p.low,.32f+1.2f*(ripple-.46f));
                    if(!unlit)col=col+p.light*(sat(.55f-std::abs(u-340)/124)*p.sun*ripple);
                }
                if(v>=front.y[x]-front.pine[x]){
                    col=p.trees*(.46f+.4f*fissure);
                    if(frost)col=mix(col,0xb5cedd,sat((front.y[x]-v+4)/30)*.65f);
                }
                if(fir[y*W+x]){
                    col=p.trees*(fir[y*W+x]==2?.78f:.32f);
                    if(frost&&fir[y*W+x]==2)col=mix(col,0xb1d1d1,.70f);
                }
                maps[k][y*W+x]=(col*edge+Shade(1,1,1)*grain).pack();
            }
        }
    }
};
}
