#pragma once
#include "settings.hpp"
#include "version.h"
#include <deque>
#include <mutex>
#include <sstream>
#include <iomanip>
namespace kilroy {
inline std::string json_string(const std::string& value){
    std::ostringstream out;out<<'"';
    for(unsigned char c:value){if(c=='"'||c=='\\')out<<'\\'<<c;
        else if(c=='\n')out<<"\\n";
        else if(c=='\r')out<<"\\r";
        else if(c=='\t')out<<"\\t";
        else if(c<32)out<<"\\u"<<std::hex<<std::setw(4)<<std::setfill('0')<<int(c)<<std::dec;else out<<c;}
    out<<'"';return out.str();
}
inline bool atomic_report(const fs::path& path,const std::string& data){
    const fs::path tmp=path.wstring()+L".tmp";std::ofstream f(tmp,std::ios::binary|std::ios::trunc);
    if(!f)return false;f<<data;f.close();if(!f||!MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){DeleteFileW(tmp.c_str());return false;}return true;
}
class Diagnostics {
    std::mutex mu;fs::path path;size_t limit;std::deque<std::string> recent;
    std::string previous;ULONGLONG last=0;unsigned repeats=0;
    void append(const std::string& line){
        std::error_code ec;
        if(fs::exists(path,ec)&&fs::file_size(path,ec)+line.size()>limit){
            auto old=path.wstring()+L".1",older=path.wstring()+L".2";
            if(GetFileAttributesW(old.c_str())!=INVALID_FILE_ATTRIBUTES && !MoveFileExW(old.c_str(),older.c_str(),MOVEFILE_REPLACE_EXISTING))return;
            if(!MoveFileExW(path.c_str(),old.c_str(),MOVEFILE_REPLACE_EXISTING))return;
        }
        std::ofstream output(path,std::ios::app|std::ios::binary);if(output)output<<line.substr(0,2048)<<'\n';
    }
public:
    Level minimum=Level::Info;
    explicit Diagnostics(fs::path p,size_t cap=512*1024):path(std::move(p)),limit(cap){}
    void write(Level level,const char* area,const char* code,const std::string& message,ULONGLONG now=GetTickCount64()) noexcept{
        try{if(level<minimum)return;std::lock_guard<std::mutex> guard(mu);
            std::string key=std::string(code)+" "+message.substr(0,1200);
            if(key==previous&&now-last<3000){++repeats;return;}
            SYSTEMTIME t{};GetLocalTime(&t);char ts[32];sprintf_s(ts,"[%02u:%02u:%02u.%03u] ",t.wHour,t.wMinute,t.wSecond,t.wMilliseconds);
            if(repeats){append(std::string(ts)+"[INFO] [LOG] KDW-I002 suppressed="+std::to_string(repeats));repeats=0;}
            previous=key;last=now;
            auto line=std::string(ts)+"["+levels[(unsigned)level]+"] ["+area+"] "+key;
            append(line);
            if(level>=Level::Warning){if(recent.size()==16)recent.pop_front();recent.push_back(std::string(code)+" "+area);}
        }catch(...){}
    }
    std::deque<std::string> issues(){std::lock_guard<std::mutex> guard(mu);return recent;}
};
}
