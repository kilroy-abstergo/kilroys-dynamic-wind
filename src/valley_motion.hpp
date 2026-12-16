#pragma once
#include "valley_light.hpp"
#include <cstring>

namespace kilroy::valley {
namespace ambient {
inline float loop(float u){return u-std::floor(u);}
inline unsigned over(unsigned base,unsigned ink,unsigned q){
    const unsigned p=256-q;
    const unsigned rb=((base&0xff00ff)*p+(ink&0xff00ff)*q+0x800080)>>8;
    const unsigned g=((base&0xff00)*p+(ink&0xff00)*q+0x8000)>>8;
    return 0xff000000u|(rb&0xff00ff)|(g&0xff00);
}
// A small seamless texture. Two distances traverse one and two tiles per
// 16 seconds. Wrap in texel space, never move the mountains or the castle.
#if KDW_VALLEY_SSE2
// Eight independent integer interpolations. Numerators stay within
// 0..65408, so low-word products and an unsigned shift preserve rounding.
inline __m128i lerp8(__m128i a,__m128i b,__m128i weight){
    const auto delta=_mm_mullo_epi16(_mm_sub_epi16(b,a),weight);
    const auto base=_mm_add_epi16(_mm_slli_epi16(a,8),_mm_set1_epi16(128));
    return _mm_srli_epi16(_mm_add_epi16(base,delta),8);
}
inline __m128i bytes8(const uint8_t* p){
    return _mm_loadl_epi64(reinterpret_cast<const __m128i*>(p));
}
inline void paint8(unsigned* dst,unsigned ink,__m128i weights,__m128i allowed){
    const auto zero=_mm_setzero_si128();
    const auto color=_mm_set1_epi32(static_cast<int>(ink|0xff000000u));
    const auto tint=_mm_unpacklo_epi8(color,zero);
    const auto q=_mm_and_si128(weights,_mm_unpacklo_epi8(allowed,allowed));
    auto apply=[&](unsigned* p,__m128i pairs){
        auto* addr=reinterpret_cast<__m128i*>(p);
        const auto u=_mm_loadu_si128(addr);
        const auto lo=lerp8(_mm_unpacklo_epi8(u,zero),tint,_mm_unpacklo_epi32(pairs,pairs));
        const auto hi=lerp8(_mm_unpackhi_epi8(u,zero),tint,_mm_unpackhi_epi32(pairs,pairs));
        _mm_storeu_si128(addr,_mm_packus_epi16(lo,hi));
    };
    apply(dst,_mm_unpacklo_epi16(q,q));
    apply(dst+4,_mm_unpackhi_epi16(q,q));
}
#endif
struct Vapor {
    static constexpr int width=512,height=96;
    // Duplicate the leading eight texels so both shifted samples can
    // cross the seam without a scalar tail or a read into the next row.
    static constexpr int pitch=width+8;
    std::array<uint8_t,pitch*height> data{};
    Vapor(){
        for(int y=0;y<height;y++)for(int x=0;x<width;x++){
            const float u=x*.014f,v=y*.054f;
            const float cloud=fb(u,v);
            const float f=x<384?cloud:cloud+(fb(u-width*.014f,v)-cloud)*ease((x-384)/128.f);
            data[y*pitch+x]=uint8_t(255*ease((f-.29f)*3.6f));
        }
        for(int row=0;row<height;row++)
            std::memcpy(data.data()+row*pitch+width,data.data()+row*pitch,8);
    }
#if KDW_VALLEY_SSE2
    __m128i read8(int x,int row,unsigned shift)const{
        const auto* p=data.data()+row*pitch+((unsigned(x)+(shift>>8))&511u);
        const auto a=_mm_unpacklo_epi8(bytes8(p),_mm_setzero_si128());
        const auto b=_mm_unpacklo_epi8(bytes8(p+1),_mm_setzero_si128());
        return lerp8(a,b,_mm_set1_epi16(static_cast<short>(shift&255u)));
    }
#endif
    unsigned read(int x,int row,unsigned shift)const{
        const unsigned a=(unsigned(x)+(shift>>8))&511u,q=shift&255u;
        const auto *p=data.data()+row*pitch;
        return (p[a]*(256-q)+p[(a+1)&511]*q+128)>>8;
    }
};
struct Painter {
    Plate& pixels;
    const uint8_t* mask;
    float t,power;
    float angle()const{return tau*t;}
    void dab(float cx,float cy,float rx,float ry,unsigned color,float opacity,int region=-1){
        if(opacity<=0 || rx<=0 || ry<=0)return;
        const int top=std::max(0,int(cy-ry)),left=std::max(0,int(cx-rx));
        const int bottom=std::min(H-1,int(cy+ry)),right=std::min(W-1,int(cx+rx));
        for(int y=top;y<=bottom;y++){
            const float fy=sq((y-cy)/ry);
            for(int x=left;x<=right;x++){
                int i=y*W+x;
                if(region>=0 && mask[i]!=region)continue;
                float a=1-fy-sq((x-cx)/rx);
                if(a>0)pixels[i]=over(pixels[i],color,unsigned(256*sat(a*opacity)));
            }
        }
    }
    void clouds(const SkyWeights& w,const Light& l){
        static const Vapor bank;
        const float amount=.19f*w[1]+.67f*w[2]+.76f*w[3]+.36f*w[4]+.57f*w[5]+.45f*w[6]+.54f*w[7];
        const float fog=.64f*w[3]+.18f*w[5]+.13f*w[6];
        const unsigned ink=mix(mix(0xffefcd,0x799ca3,w[5]+w[7]),0x387274,l.night).pack();
        const unsigned high=unsigned(loop(1-t)*131072),low=unsigned(loop(2-2*t)*131072);
        for(int y=0;y<143;y++){
            const unsigned distant=unsigned(amount*115*ease((110-y)/52.f));
            const unsigned foreground=unsigned(amount*151*ease((y-14)/32.f)*ease((143-y)/63.f));
            if(!distant&&!foreground)continue;
#if KDW_VALLEY_SSE2
            static_assert(W%8==0);
            for(int x=0;x<W;x+=8){
                const int i=y*W+x;
                const auto sky=_mm_cmpeq_epi8(bytes8(mask+i),_mm_set1_epi8(Atlas::Sky));
                if(!_mm_movemask_epi8(sky))continue;
                const auto f=_mm_mullo_epi16(bank.read8(x,y/2,high),_mm_set1_epi16(static_cast<short>(distant)));
                const auto g=_mm_mullo_epi16(bank.read8(x+103,95-y/2,low),_mm_set1_epi16(static_cast<short>(foreground)));
                paint8(pixels.data()+i,ink,_mm_srli_epi16(_mm_add_epi16(f,g),8),sky);
            }
#else
            for(int x=0;x<W;x++){
                int i=y*W+x;if(mask[i]!=Atlas::Sky)continue;
                const unsigned f=bank.read(x,y/2,high);
                const unsigned g=bank.read(x+103,95-y/2,low);
                pixels[i]=over(pixels[i],ink,(distant*f+foreground*g)>>8);
            }
#endif
        }
        if(fog>.002f)for(int y=98;y<184;y++){
            unsigned strength=unsigned(fog*209*ease((y-98)/52.f)*ease((184-y)/25.f));
#if KDW_VALLEY_SSE2
            for(int x=0;x<W;x+=8){
                const int i=y*W+x;
                const auto ids=bytes8(mask+i);
                const auto blocked=_mm_or_si128(_mm_cmpeq_epi8(ids,_mm_set1_epi8(Atlas::Forest)),
                                                _mm_cmpeq_epi8(ids,_mm_set1_epi8(Atlas::Window)));
                const auto q=_mm_mullo_epi16(bank.read8(x,y-98,low),_mm_set1_epi16(static_cast<short>(strength)));
                paint8(pixels.data()+i,0xc1dbd6,_mm_srli_epi16(q,8),_mm_cmpeq_epi8(blocked,_mm_setzero_si128()));
            }
#else
            for(int x=0;x<W;x++){
                int i=y*W+x;
                if(mask[i]==Atlas::Forest || mask[i]==Atlas::Window)continue;
                pixels[i]=over(pixels[i],0xc1dbd6,(strength*bank.read(x,y-98,low))>>8);
            }
#endif
        }
    }
    void lake(const SkyWeights& w,const Light& l){
        // Sample the original row. No feedback or cumulative pixel drift.
        std::array<unsigned,W> row;
        for(int y=shore;y<265;y++){
            unsigned* line=pixels.data()+y*W;
            std::memcpy(row.data(),line,W*sizeof(unsigned));
            float depth=(y-shore)/77.f;
            float dx=(.47f+power*3.5f)*(.36f+depth)*
                (std::sin(6*angle()+y*.79f)+.53f*std::sin(9*angle()-y*.44f));
            const int offset=int(std::floor(dx));
            const unsigned fraction=unsigned((dx-offset)*256);
            for(int x=10;x<W-10;x++){
                int at=x+offset;
                const auto *m=mask+y*W;
                if(m[x]==Atlas::Lake && m[at]==Atlas::Lake && m[at+1]==Atlas::Lake)
                    line[x]=over(row[at],row[at+1],fraction);
            }
        }
        const float strength=.19f+.29f*l.lamps+.21f*w[7]+.18f*w[5];
        for(int i=0;i<94;i++){
            float f=loop(t*(3+i%4)+rand2(i,77));
            const float x=(i%3==0?191.f:i%3==1?457.f:605.f)+(rand2(i,81)-.5f)*96;
            const float y=shore+3+rand2(i,56)*58;
            dab(x+9*f,y,3+rand2(i,65)*10,1.25f,0xffdf8b,strength*std::sin(f*3.14159265f),Atlas::Lake);
        }
    }
    void village(const SkyWeights& w,const Light& l){
        const float warmth=(.3f+.46f*l.lamps+.19f*w[7])*(1-.6f*w[3]);
        for(int y=60;y<184;y++)for(int x=125;x<667;x++){
            if(mask[y*W+x]!=Atlas::Window || mask[(y-1)*W+x]==Atlas::Window ||
               mask[y*W+x-1]==Atlas::Window)continue;
            const float a=warmth*(.78f+.22f*std::sin(angle()*(2+x%3)+x));
            dab(x+.5f,y+1.5f,7,7,0xffad37,a*.33f);
            dab(x+.5f,y+1.5f,1.8f,2.8f,0xffefb9,a);
        }
        // Start from the actual roof positions used by the village generator.
        for(int house:{4,8,12}){
            const float x=130.f+int(rand2(house,101)*136);
            const float y=155.f+int(21*rand2(house,153))-(house==8?24:4+house%4);
            for(int i=0;i<18;i++){
                float f=loop(t*4+i/18.f+house*.127f);
                const float drift=power*47*f*f+f*4*std::sin(angle()*3+f*8+house);
                const float z=1.7f+f*6;
                dab(x+drift,y-f*(32-11*power),z*(1+power),z,0xdbe2cf,
                    .31f*(1-.51f*power)*ease(7*f)*sq(1-f));
            }
        }
    }
    void flock(const SkyWeights& w,const Light& l){
        const float opacity=(w[1]+.53f*w[2]+.55f*w[4])*l.day;
        if(opacity<.001f)return;
        for(int i=0;i<9;++i){
            const float u=loop(t+.12f);
            const float x=60+655*u-19*float((i+1)/2);
            const float y=67-39*std::sin(3.14159265f*u)+(i%2?1:-1)*i*3+3*std::sin(angle()*3+i);
            const float flap=std::sin(angle()*(35+i%3)+i)*(.61f+.39f*std::cos(angle()*4+i));
            for(int j=-7;j<=7;++j){
                const float s=std::abs(j)/7.f;
                dab(x+j,y-2*s-4*flap*s+2*s*s,1.3f,1.62f-.53f*s,0x0b201d,
                    opacity*ease(8*u)*ease(8*(1-u)),Atlas::Sky);
            }
        }
    }
    // Distant precipitation falls behind the ridge. Close streaks and flakes
    // may pass in front of the terrain. Only lake pixels receive impact rings.
    void rain(float amount){
        if(!(amount>0))return;
        for(int i=0;i<256;i++){
            const bool distant=i<112;
            const float f=loop(t*((distant?10:15)+i%5)+rand2(i,2));
            const float slope=.035f+power*(.18f+.12f*rand2(i,17));
            const float y=f*(distant?148.f:240.f)-12;
            const float x=rand2(i,3)*920-92+slope*y;
            const float opacity=amount*(distant?.31f:.52f)*ease(f*10)*ease((1-f)*10);
            const int length=distant?8:12+i%5;
            for(int j=0;j<length;j++){
                const float r=float(j)/length;
                dab(x+j*slope,y+j,distant?.89f:1.17f,1.2f,0xc2ecee,
                    opacity*(.16f+.84f*r),distant?int(Atlas::Sky):-1);
            }
        }
        for(int i=0;i<38;i++){
            const float f=loop(t*(11+i%5)+rand2(i,57));
            const float x=132+rand2(i,94)*560,y=shore+2+rand2(i,28)*50;
            const float fade=amount*.62f*ease(8*f)*sq(1-f);
            for(int j=0;j<20;j++){
                const float a=tau*j*.05f;
                dab(x+std::cos(a)*(1+14*f),y+std::sin(a)*(1+2*f),
                    1.7f,.95f,0xc2ecee,fade,Atlas::Lake);
            }
        }
    }
    void snow(float amount){
        if(!(amount>0))return;
        for(int i=0;i<213;i++){
            const int depth=i%3;
            const float f=loop(t*(2+depth)+rand2(i,19));
            const float radius=.92f+.81f*depth+.57f*rand2(i,22);
            const float sway=std::sin(angle()*(3+depth)+i);
            const float x=rand2(i,23)*954-113+(6+depth*3)*sway+power*f*(61+24*depth);
            const float y=242*f-6;
            const float alpha=amount*ease(f*9)*ease((1-f)*9)*(.54f+depth*.22f);
            const int clip=depth==0?int(Atlas::Sky):-1;
            dab(x,y,radius,radius,0xe5fffc,alpha,clip);
            if(depth==2 && i%5==0){
                dab(x,y,radius*1.73f,.98f,0xfff5c6,.82f*alpha);
                dab(x,y,1.02f,radius*1.94f,0xe5fffc,.91f*alpha);
            }
        }
    }
    void bolt(float strength){
        if(!(strength>0))return;
        // Fixed paths under a slow, single-peaked envelope. No global wash,
        // extra pulses, or triggers from the ambient wind or system clock.
        const float center=t<.4f?.184f:.667f;
        const float age=t-center;
        const float brightness=strength*(1-ease(std::abs(age)/(age<0?.019f:.042f)));
        if(!(brightness>0))return;
        const float origin=t<.4f?419.f:362.f;
        const float sign=t<.4f?-1.f:1.f;
        dab(origin,38,86,62,0x83d9db,.35f*brightness,Atlas::Sky);
        auto trace=[&](float x,float y,float side,float alpha,int count,int seed){
            for(int i=0;i<count;i++){
                const float width=side*(3+19*(rand2(i,seed)-.38f));
                const float drop=4+7*rand2(i,seed+1);
                if(i>0 && i%4==0)side=-side*.76f;
                const float fade=alpha*(1-.57f*i/count);
                for(int k=0;k<12;k++){
                    const float u=k/12.f;
                    const float xx=x+width*u,yy=y+drop*u;
                    dab(xx,yy,6,6,0x68bcc0,.086f*fade,Atlas::Sky);
                    dab(xx,yy,1.6f,1.6f,0xe2fff1,fade,Atlas::Sky);
                }
                x+=width;y+=drop;
            }
        };
        trace(origin,0,sign,brightness,15,63);
        const float startX=origin+sign*(3+19*(rand2(0,63)-.38f));
        trace(startX,4+7*rand2(0,64),-sign,.53f*brightness,7,11);
        dab(origin,shore+20,49,7,0x7ac2c1,.18f*brightness,Atlas::Lake);
    }
    void beacon(float amount){
        if(!(amount>0))return;
        const float pulse=.76f+.18f*std::sin(angle()*3)+.06f*std::sin(angle()*7);
        const float glow=amount*pulse;
        dab(600,18,24,20,0x82dcae,.31f*glow);
        dab(600,18,12,11,0xffcf66,.66f*glow);
        dab(600,18,2,10,0xfff6c4,glow);
        dab(600,18,8,2,0xfff6c4,glow);
        for(int i=0;i<12;i++){
            const float f=loop(t*2+i/12.f);
            const float x=600+(5+19*f)*std::sin(angle()*3+i*1.71f);
            dab(x,52-f*52,1.7f,1.7f,0xffde86,glow*std::sin(f*tau*.5f),Atlas::Sky);
        }
        for(int i=0;i<21;i++){
            const float f=loop(t*5+rand2(i,16));
            const float x=600+(rand2(i,91)-.5f)*41;
            dab(x,shore+rand2(i,8)*48,1+8*f,1.32f,0xa4f5d9,.54f*glow*std::sin(f*tau*.5f),Atlas::Lake);
        }
    }
    void pines(const SkyWeights& w,const Light& l){
        // Cantilever profile, fixed root and delayed, lighter outer tips.
        const unsigned needle=mix(0x041814,0x020d10,l.night).pack();
        for(int i=0;i<12;i++){
            const float x=((i&1)?W-17.f-11*(i-1):15.f+11*i)+12*(rand2(i,811)-.5f);
            const int height=112+int(rand2(i,73)*60)-4*i;
            const float lean=(rand2(i,17)-.5f)*14;
            const unsigned frost=mix(needle,0xc1e0d6,w[6]*.65f).pack();
            const int root=188+5*i;
            for(int j=0;j<height;j++){
                const float h=float(j)/height;
                const float bend=power*h*h*(6+5*std::sin(angle()*5-i*.56f+h*2)+2*std::sin(angle()*8+h*5+i));
                const float center=x+bend+lean*h;
                const float radius=(1-h)*height*.16f*(.68f+.31f*std::cos(j*(.48f+.014f*i)+i))+1;
                for(int side:{-1,1}){
                    const float reach=radius*(.72f+.3f*rand2(j,i+side));
                    for(int k=0;k<=int(reach);k++){
                        const float u=center+side*k;
                        const int ix=int(std::floor(u)),iy=root-j+int(k*.47f+rand2(j,k)*1.6f);
                        if(ix<0||ix>=W-1||iy<0||iy>=H)continue;
                        const unsigned color=(j%11<2 && k>2)?frost:needle;
                        const unsigned q=unsigned((u-ix)*256);
                        const int p=iy*W+ix;
                        pixels[p]=over(pixels[p],color,256-q);
                        pixels[p+1]=over(pixels[p+1],color,q);
                    }
                }
            }
        }
    }
};
}
// Reuse a separate per-thread destination, so cached plates remain immutable.
inline unsigned* living_landscape(const SkyWeights& w,const PanelFrame& frame,float phase,float power,bool active){
    const uint8_t* mask=nullptr;
    unsigned* base=landscape(w,frame,phase,&mask);
    if(!active || w[0]>=1.f)return base;
    thread_local auto output=std::make_unique<Plate>();
    std::memcpy(output->data(),base,sizeof(Plate));
    const auto light=light_at(frame.previewHour,w);
    ambient::Painter draw{*output,mask,ambient::loop(phase),sat(power)};
    draw.clouds(w,light);
    draw.lake(w,light);
    draw.village(w,light);
    draw.flock(w,light);
    draw.bolt(ValleyEffects::amount(frame.effects.lightning)*w[7]);
    draw.beacon(ValleyEffects::amount(frame.effects.aura));
    draw.pines(w,light);
    const float precipitation=ValleyEffects::amount(frame.effects.precipitation);
    draw.rain(precipitation*(w[5]+w[7]));
    draw.snow(precipitation*w[6]);
    return output->data();
}
}
