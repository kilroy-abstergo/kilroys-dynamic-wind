// Build-host tool only. No weather services or runtime code are started.
#include <windows.h>
#include "valley_resource.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
using namespace kilroy::valley;
namespace fs=std::filesystem;

static bool same_output(const fs::path& a,const fs::path& b){
    if(fs::exists(a) && fs::exists(b) && fs::equivalent(a,b))return true;
    const auto x=fs::weakly_canonical(fs::absolute(a));
    const auto y=fs::weakly_canonical(fs::absolute(b));
#ifdef _WIN32
    return CompareStringOrdinal(x.c_str(),-1,y.c_str(),-1,TRUE)==CSTR_EQUAL;
#else
    return x==y;
#endif
}

// Keep Windows build paths in UTF-16 until emitting the UTF-8 resource text.
#ifdef _WIN32
int wmain(int argc,wchar_t** argv)try{
#else
int main(int argc,char** argv)try{
#endif
    if(argc<2 || argc>3)return 2;
    const fs::path binary=argv[1];
    const auto reference=fs::absolute(binary).generic_u8string();
    if(argc==3 && (same_output(binary,argv[2]) ||
                  reference.find_first_of("\"\r\n")!=std::string::npos)){
        std::cerr<<"Expected separate binary and RC outputs and a single quoted resource path\n";
        return 2;
    }
    const auto src=std::make_unique<Atlas>();
    const auto data=resource::encode(*src);
    std::ofstream out(binary,std::ios::binary);
    out.write(reinterpret_cast<const char*>(data.data()),data.size());out.close();
    if(!out)return 5;
    // Decode the bytes on disk. A successful in-memory round trip alone
    // cannot detect a truncated file or colliding build outputs.
    std::vector<unsigned char> stored(data.size());
    std::ifstream in(binary,std::ios::binary);
    if(!in.read(reinterpret_cast<char*>(stored.data()),stored.size()) ||
       in.peek()!=std::char_traits<char>::eof() || in.bad() || stored!=data)return 5;
    const auto copy=std::make_unique<Atlas>(Atlas::Empty{});
    if(!resource::decode(*copy,stored.data(),stored.size()) || copy->regions!=src->regions)return 3;
    for(int k=0;k<8;++k)if(src->maps[k]!=copy->maps[k])return 4;
    if(argc==3){
        if(same_output(binary,argv[2]))return 2;
        std::ofstream rc{fs::path(argv[2])};
        rc<<"#pragma code_page(65001)\n351 RCDATA \""<<reference<<"\"\n";
        rc.close();if(!rc)return 6;
    }
    std::cerr<<"PASS build-time disk round trip, 8 plates + region map, "<<data.size()<<" bytes\n";
    return 0;
}catch(const fs::filesystem_error& error){
    std::cerr<<error.what()<<"\n";
    return 7;
}
