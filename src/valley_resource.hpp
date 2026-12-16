#pragma once
#include "valley.hpp"
#include <cstring>
#include <memory>

namespace kilroy::valley::resource {
// Opaque RGB, then one shared region byte per coordinate. No struct padding,
// pointers or host-dependent integers. Only the default lighting is baked.
inline constexpr unsigned char signature[]={'K','D','W','V',1,8,W&255,W>>8,H&255,H>>8};
inline constexpr size_t bytes=sizeof(signature)+25u*W*H+4;
inline uint32_t checksum(const unsigned char* src,size_t n) noexcept {
    uint32_t hash=2166136261u;
    for(size_t i=0;i<n;i++)hash=(hash^src[i])*16777619u;
    return hash;
}
inline std::vector<unsigned char> encode(const Atlas& atlas){
    std::vector<unsigned char> data(bytes);
    std::memcpy(data.data(),signature,sizeof(signature));
    auto* p=data.data()+sizeof(signature);
    for(const auto& plate:atlas.maps)for(unsigned c:plate){
        *p++=static_cast<unsigned char>(c>>16);
        *p++=static_cast<unsigned char>(c>>8);
        *p++=static_cast<unsigned char>(c);
    }
    std::memcpy(p,atlas.regions.data(),atlas.regions.size());
    const auto hash=checksum(data.data(),bytes-4);
    for(unsigned j=0;j<4;j++)data[bytes-4+j]=static_cast<unsigned char>(hash>>(8*j));
    return data;
}
inline bool decode(Atlas& target,const unsigned char* data,size_t size) noexcept {
    if(!data || size!=bytes || std::memcmp(data,signature,sizeof(signature)))return false;
    const auto hash=checksum(data,bytes-4);
    for(unsigned j=0;j<4;j++)
        if(data[bytes-4+j]!=static_cast<unsigned char>(hash>>(8*j)))return false;
    const auto* mask=data+bytes-4-target.regions.size();
    for(size_t i=0;i<target.regions.size();i++)if(mask[i]>Atlas::Forest)return false;
    // Validate the entire input before modifying the destination.
    const auto* p=data+sizeof(signature);
    for(auto& plate:target.maps)for(auto& c:plate){
        c=0xff000000u|(unsigned(p[0])<<16)|(unsigned(p[1])<<8)|p[2];p+=3;
    }
    std::memcpy(target.regions.data(),mask,target.regions.size());
    return true;
}
#ifdef KDW_PACKED_VALLEY
// Linked from the owning module. The Linux benchmark supplies an isolated
// fixture adapter instead. No profile, external artwork or runtime cache file.
bool load(Atlas& target);
#endif
inline Atlas& original(){
#ifdef KDW_PACKED_VALLEY
    static const auto normal=[](){
        auto plates=std::make_unique<Atlas>(Atlas::Empty{});
        if(!load(*plates))plates->generate(false);
        return plates;
    }();
    return *normal;
#else
    static Atlas normal;
    return normal;
#endif
}
}
