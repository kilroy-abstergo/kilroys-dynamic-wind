#pragma once
#include "valley_resource.hpp"
#include "valley_simd.hpp"
#include <memory>
#include <cstring>

namespace kilroy::valley {
// Coordinates are 2x design pixels. This is an illustrated cycle, with
// no assumptions about the location, calendar or clock of a live world.
struct Light {
    float day=1,amber=0,night=0,sun=0,moon=0,stars=0,lamps=0;
    float sx=340,sy=75,mx=360,my=65;
};
inline Light light_at(float hour,const SkyWeights& w) noexcept {
    Light l;
    if(!(hour>=0 && hour<24))return l;
    const float angle=(hour-6.f)*(tau/24.f);
    const float height=std::sin(angle),azimuth=std::cos(angle);
    l.day=ease((height+.24f)/.53f);
    l.night=1-ease((height+.32f)/.35f);
    l.amber=1-ease(std::abs(height)/.45f);
    const float opening=sat(w[1]+.35f*w[2]+.14f*w[3]+.74f*w[4]+.04f*w[5]+.22f*w[6]);
    l.sun=opening*ease((height+.12f)/.23f);
    l.moon=opening*ease((-height-.12f)/.23f);
    l.stars=l.night*opening*opening;
    l.lamps=1-ease((height+.12f)/.38f);
    l.sx=390-89*azimuth;l.sy=125-87*height;
    l.mx=390+89*azimuth;l.my=120+78*height;
    return l;
}
struct TimedAtlas {
    Atlas atlas;
#if KDW_VALLEY_SSE2
    // Only timed previews need sky grain. The untimed HUD never constructs this object.
    std::array<float,W*shore> grainMap;
#endif
    TimedAtlas():atlas(true){
#if KDW_VALLEY_SSE2
        for(int y=0;y<shore;y++)for(int x=0;x<W;x++)grainMap[y*W+x]=rand2(x,y)-.5f;
#endif
    }
    TimedAtlas(const TimedAtlas&)=delete;
    TimedAtlas& operator=(const TimedAtlas&)=delete;
    struct Still {
        Plate pixels;
        SkyWeights weights{};
        float hour=-1;
    };
    void illuminate(const unsigned* src,Plate& dst,const Light& l,float phase,
                    Still* still=nullptr,bool reuse=false)const{
        const auto& regions=atlas.regions;
        const float d=l.day,a=l.amber,n=l.night;
        const Shade warm=mix(0xffcf75,0xff8934,a);
        // For a fixed time and one confirmed sky, only water and stars
        // depend on phase. Start from the immutable pre-star frame.
        if(reuse)std::memcpy(dst.data(),still->pixels.data(),sizeof(Plate));
        for(int y=reuse?shore:0;y<H;++y){
            const float v=float(y),h=ease(v/140.f);
            const float beam=1/(1+sq((v-l.sy)/41));
            const float ripple=.55f+.38f*std::sin(.8f*v+phase*tau*3.f);
            const float drift=y>=shore?6*std::sin(.31f*v+phase*tau*2):0.f;
            const float strip=ripple*(1-ease((v-shore)/118));
            for(int x=0;x<W;++x){
#if KDW_VALLEY_SSE2
                // The input can alias the output. Each batch reads its channels
                // before writing, and never touches another row.
                static_assert(W%4==0);
                if((x&3)==0){
                    using namespace lanes;
                    const int index=y*W+x;
                    uint32_t ids;
                    std::memcpy(&ids,regions.data()+index,sizeof(ids));
                    const auto region=regions[index];
                    if(ids==0x01010101u*region){
                        x+=3;
                        if(reuse && region!=Atlas::Lake)continue;
                        const auto raw=Rgb4::read(src+index);
                        const Rgb4 dim(raw.r*.105f,raw.g*.272f,raw.b*.358f);
                        Rgb4 col=blend(dim+Rgb4(2,7,10),raw,d);
                        const F u=_mm_add_ps(_mm_set1_ps(float(x-3)),_mm_setr_ps(0,1,2,3));
                        if(region==Atlas::Sky){
                            const F grain=_mm_loadu_ps(grainMap.data()+index);
                            if(n>0)col=blend(col,Rgb4(mix(0x02131e,0x17605c,h))+dim*.33f,n*.81f);
                            if(a>0){
                                const F heat=a*(.24f+.57f*h)*(.31f+.69f/(1+square((u-l.sx)/227)));
                                col=blend(col,mix(0x884525,0xffbd5a,h),heat);
                            }
                            if(l.sun>0){
                                const F r2=square(u-l.sx)+sq(v-l.sy);
                                col=col+Rgb4(warm)*(l.sun*(.58f/(1+r2/1900)+.17f*beam/(1+square((u-l.sx)/155))));
                                if(_mm_movemask_ps(_mm_cmplt_ps(r2.v,_mm_set1_ps(324))))
                                    col=blend(col,0xfff8cb,l.sun*curve((324-r2)/60));
                            }
                            if(l.moon>0){
                                const F m2=square(u-l.mx)+sq(v-l.my);
                                col=col+Rgb4(0xa2e5dd)*(l.moon*.43f/(1+m2/830));
                                if(_mm_movemask_ps(_mm_cmplt_ps(m2.v,_mm_set1_ps(324)))){
                                    const F inner=square(u-l.mx-9)+sq(v-l.my+5);
                                    const F rim=curve((324-m2)/60)*curve((inner-240)/57);
                                    col=blend(col,0xfff1bd,l.moon*rim*(.97f+grain*.06f));
                                }
                            }
                            col=col+Rgb4(1,1,1)*(grain*(2+3*n));
                        }else if(region==Atlas::Window){
                            col=Rgb4(mix(0xe4ac54,0xffdf86,.34f+.66f*l.lamps));
                        }else if(region==Atlas::Lake){
                            if(l.sun>0 || a>0)col=col+Rgb4(warm)*(strip*(l.sun+.36f*a)/(1+square((u-l.sx+drift)/32)));
                            if(l.moon>0)col=col+Rgb4(0xa6d9cd)*(strip*l.moon*.71f/(1+square((u-l.mx+drift)/21)));
                            if(l.lamps>0)for(float lamp:{191.f,457.f,605.f})
                                col=col+Rgb4(0xffbb4f)*(.41f*strip*l.lamps/(1+square((u-lamp+drift)/19)));
                        }else if(region==Atlas::Terrain && a>0){
                            col=col+Rgb4(0xff9f48)*(a*.25f*(raw.g/255.f)*(1-h*.5f));
                        }
                        col.write(dst.data()+index);
                        continue;
                    }
                }
#endif
                const int i=y*W+x;
                if(reuse && regions[i]!=Atlas::Lake)continue;
                const float u=float(x);
                const Shade raw(src[i]&0xffffffu);
                const Shade dim(raw.r*.105f,raw.g*.272f,raw.b*.358f);
                Shade col=mix(dim+Shade(2,7,10),raw,d);
                switch(regions[i]){
                case Atlas::Sky:{
                    const float r2=sq(u-l.sx)+sq(v-l.sy),m2=sq(u-l.mx)+sq(v-l.my);
                    const float grain=rand2(x,y)-.5f;
                    const float heat=a*(.24f+.57f*h)*(.31f+.69f/(1+sq((u-l.sx)/227)));
                    const Shade deep=mix(0x02131e,0x17605c,h);
                    col=mix(col,deep+dim*.33f,n*.81f);
                    col=mix(col,mix(0x884525,0xffbd5a,h),heat);
                    col=col+warm*(l.sun*(.58f/(1+r2/1900)+.17f*beam/(1+sq((u-l.sx)/155))));
                    if(r2<324)col=mix(col,0xfff8cb,l.sun*ease((324-r2)/60));
                    col=col+Shade(0xa2e5dd)*(l.moon*.43f/(1+m2/830));
                    if(m2<324){
                        // A shaded lunar limb reveals the same sky behind it.
                        const float inner=sq(u-l.mx-9)+sq(v-l.my+5);
                        const float rim=ease((324-m2)/60)*ease((inner-240)/57);
                        col=mix(col,0xfff1bd,l.moon*rim*(.97f+grain*.06f));
                    }
                    col=col+Shade(1,1,1)*(grain*(2+3*n));
                    break;
                }
                case Atlas::Window:
                    col=mix(0xe4ac54,0xffdf86,.34f+.66f*l.lamps);
                    break;
                case Atlas::Lake:{
                    if(l.sun>0 || a>0)col=col+warm*(strip*(l.sun+.36f*a)/(1+sq((u-l.sx+drift)/32)));
                    if(l.moon>0)col=col+Shade(0xa6d9cd)*(strip*l.moon*.71f/(1+sq((u-l.mx+drift)/21)));
                    if(l.lamps>0)for(float lamp:{191.f,457.f,605.f})
                        col=col+Shade(0xffbb4f)*(.41f*strip*l.lamps/(1+sq((u-lamp+drift)/19)));
                    break;
                }
                case Atlas::Terrain:
                    col=col+Shade(0xff9f48)*(a*.25f*(raw.g/255.f)*(1-h*.5f));
                    break;
                default:break;
                }
                dst[i]=col.pack();
            }
        }
        if(still && !reuse)std::memcpy(still->pixels.data(),dst.data(),sizeof(Plate));
        if(l.stars>.001f)for(int j=0;j<232;++j){
            const int x=2+int(rand2(j,901)*(W-5)),y=2+int(rand2(j,902)*125);
            const float f=phase*tau*(1+j%3)+j*1.67f;
            const float glow=l.stars*(.43f+.27f*std::sin(f)+.24f*rand2(j,903));
            auto dot=[&](int u,int v,float power){
                int i=v*W+u;
                if(regions[i]==Atlas::Sky)
                    dst[i]=mix(Shade(dst[i]&0xffffffu),j%4?0xffedbf:0xbce6e3,glow*power).pack();
            };
            dot(x,y,1.f);
            if(j%4==0)for(int k:{-1,1}){dot(x+k,y,.41f);dot(x,y+k,.71f);dot(x,y+2*k,.2f);}
        }
    }
};

// Let the compiler vectorize across pixels even for rapidly interrupted
// transitions. Rounding is identical to the packed integer reference.
template<int N> inline void blend_layers(Plate& dest,const Atlas& atlas,const int* ids,const unsigned* weights){
    const unsigned* layers[N];unsigned gain[N];
    for(int j=0;j<N;++j){layers[j]=atlas.maps[ids[j]].data();gain[j]=weights[ids[j]];}
    for(int i=0;i<W*H;++i){
        unsigned rb=0x800080,gr=0x8000;
        for(int j=0;j<N;++j){
            const auto u=layers[j][i];
            rb+=(u&0xff00ff)*gain[j];gr+=(u&0xff00)*gain[j];
        }
        dest[i]=0xff000000|((rb>>8)&0xff00ff)|((gr>>8)&0xff00);
    }
}
// Shared by the Windows panel and the portable renderer. The returned view
// lasts until the next draw on this thread. Never mutate an atlas plate.
inline unsigned* landscape(const SkyWeights& w,const PanelFrame& frame,float phase,const uint8_t** mask=nullptr){
    const bool timed=frame.timed() && w[0]<1.f;
    const auto preview=[]()->TimedAtlas&{static const auto clocked=std::make_unique<TimedAtlas>();return *clocked;};
    auto& atlas=timed?preview().atlas:resource::original();
    if(mask)*mask=atlas.regions.data();
    thread_local std::unique_ptr<Plate> temp;
    unsigned a=0,second=0,n=0,weights[8]{};
    for(unsigned i=0;i<8;++i)if(w[i]>0){if(n++)second=i;else a=i;}
    unsigned* px=atlas.maps[a].data();
    if(n>1){
        if(!temp)temp=std::make_unique<Plate>();
        if(n==2){
            const unsigned q=unsigned(w[second]*256+.5f),p=256-q;
            for(int i=0;i<W*H;++i){
                const unsigned u=px[i],h=atlas.maps[second][i];
                const unsigned rb=((u&0xff00ff)*p+(h&0xff00ff)*q+0x800080)>>8;
                const unsigned gr=((u&0xff00)*p+(h&0xff00)*q+0x8000)>>8;
                (*temp)[i]=0xff000000|(rb&0xff00ff)|(gr&0xff00);
            }
        }else{
            int count=0,ids[8]{};unsigned sum=0;
            for(unsigned k=0;k<8;++k)if(w[k]>0){
                ids[count++]=k;weights[k]=unsigned(256*w[k]);sum+=weights[k];
            }
            // Put the rounding remainder on the largest layer. A fading
            // sliver must not receive several extra levels of brightness.
            const auto major=std::max_element(w.begin(),w.end())-w.begin();
            weights[major]+=256-sum;
            switch(count){
                case 3:blend_layers<3>(*temp,atlas,ids,weights);break;
                case 4:blend_layers<4>(*temp,atlas,ids,weights);break;
                case 5:blend_layers<5>(*temp,atlas,ids,weights);break;
                case 6:blend_layers<6>(*temp,atlas,ids,weights);break;
                case 7:blend_layers<7>(*temp,atlas,ids,weights);break;
                case 8:blend_layers<8>(*temp,atlas,ids,weights);break;
            }
        }
        px=temp->data();
    }
    if(timed){
        if(!temp)temp=std::make_unique<Plate>();
        // Mixed frames can alias temp. Cache only a single original plate,
        // never a blend, and allocate nothing here on the normal untimed path.
        thread_local std::unique_ptr<TimedAtlas::Still> cached;
        if(n==1 && !cached)cached=std::make_unique<TimedAtlas::Still>();
        auto* still=n==1?cached.get():nullptr;
        const bool reuse=still && still->hour==frame.previewHour && still->weights==w;
        preview().illuminate(px,*temp,light_at(frame.previewHour,w),phase,still,reuse);
        if(still && !reuse){still->weights=w;still->hour=frame.previewHour;}
        px=temp->data();
    }
    return px;
}
}
