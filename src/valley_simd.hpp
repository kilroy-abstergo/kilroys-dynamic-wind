#pragma once
#include "valley.hpp"

// Standard x64 SSE2 only. Keep the reference path on other architectures.
// Four neighbours share the same region. Edges use the scalar lighting code.
#if !defined(KDW_SCALAR_VALLEY) && (defined(_M_X64) || defined(__SSE2__))
#define KDW_VALLEY_SSE2 1
#include <emmintrin.h>
namespace kilroy::valley::lanes {
struct F {
    __m128 v;
    F(float f):v(_mm_set1_ps(f)){}
    F(__m128 x):v(x){}
    friend F operator+(F a,F b){return _mm_add_ps(a.v,b.v);}
    friend F operator-(F a,F b){return _mm_sub_ps(a.v,b.v);}
    friend F operator*(F a,F b){return _mm_mul_ps(a.v,b.v);}
    friend F operator/(F a,F b){return _mm_div_ps(a.v,b.v);}
};
inline F square(F a){return a*a;}
inline F clamp(F a,float upper){return _mm_min_ps(_mm_max_ps(a.v,_mm_setzero_ps()),_mm_set1_ps(upper));}
inline F curve(F a){F t=clamp(a,1);return t*t*(3-2*t);}
inline __m128i rounded(F a){return _mm_cvttps_epi32(clamp(a+.5f,255).v);}
struct Rgb4 {
    F r,g,b;
    Rgb4(F red,F green,F blue):r(red),g(green),b(blue){}
    Rgb4(Shade c):r(c.r),g(c.g),b(c.b){}
    Rgb4(unsigned c):Rgb4(Shade(c)){}
    Rgb4 operator+(Rgb4 c)const{return {r+c.r,g+c.g,b+c.b};}
    Rgb4 operator*(F k)const{return {r*k,g*k,b*k};}
    static Rgb4 read(const unsigned* p){
        auto x=_mm_loadu_si128(reinterpret_cast<const __m128i*>(p));
        auto channel=[](__m128i c){return F(_mm_cvtepi32_ps(_mm_and_si128(c,_mm_set1_epi32(255))));};
        return {channel(_mm_srli_epi32(x,16)),channel(_mm_srli_epi32(x,8)),channel(x)};
    }
    void write(unsigned* p)const{
        auto rb=_mm_or_si128(_mm_slli_epi32(rounded(r),16),rounded(b));
        auto ag=_mm_or_si128(_mm_set1_epi32(-16777216),_mm_slli_epi32(rounded(g),8));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(p),_mm_or_si128(rb,ag));
    }
};
inline Rgb4 blend(Rgb4 from,Rgb4 to,F t){
    t=clamp(t,1);return from*(1-t)+to*t;
}
}
#else
#define KDW_VALLEY_SSE2 0
#endif
