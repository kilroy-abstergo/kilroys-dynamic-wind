#pragma once
#include "settings.hpp"
#include "version.h"
#include <deque>
#include <mutex>
#include <memory>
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
    static std::atomic<unsigned long> sequence{0};
    const fs::path tmp=path.wstring()+L"."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(++sequence)+L".tmp";
    SettingsRevision before;
    return settings_io::snapshot(path,before) &&
           settings_io::replace_file(path,tmp,before,data)==SaveIssue::None;
}
// A worker captures one complete pair. The disk callback owns its data
// independently of the mod state. The core is pinned before it submits work.
struct ReportPair {
    fs::path folder;
    std::string text,json,incident;
    bool write() const noexcept {
        try{
            const bool plain=atomic_report(folder/L"KilroyDynamicWind-report.txt",text);
            const bool structured=atomic_report(folder/L"KilroyDynamicWind-report.json",json);
            const bool captured=incident.empty() || atomic_report(folder/L"KilroyDynamicWind-incident.txt",incident);
            return plain && structured && captured;
        }catch(...){return false;}
    }
};
enum class ReportProgress { Idle, Busy, Saved, Failed };
class ReportWriter {
    struct Job {
        ReportPair pair;
        std::atomic<ReportProgress> status{ReportProgress::Busy};
        explicit Job(ReportPair value):pair(std::move(value)){}
    };
    using Handle=std::shared_ptr<Job>;
    Handle active_;
    static void CALLBACK write_pair(PTP_CALLBACK_INSTANCE,void* data) noexcept {
        std::unique_ptr<Handle> owned(static_cast<Handle*>(data));
        auto& job=**owned;
        const auto status=job.pair.write()?ReportProgress::Saved:ReportProgress::Failed;
        job.status.store(status,std::memory_order_release);
    }
public:
    ReportWriter()=default;
    ReportWriter(const ReportWriter&)=delete;
    ReportWriter& operator=(const ReportWriter&)=delete;
    // Only the original worker calls poll/submit. While one pair is in
    // flight, new requests collapse into the worker's reportPending flag.
    ReportProgress poll() noexcept {
        if(!active_)return ReportProgress::Idle;
        const auto status=active_->status.load(std::memory_order_acquire);
        if(status!=ReportProgress::Busy)active_.reset();
        return status;
    }
    bool submit(ReportPair pair) {
        if(active_)return false;
        auto job=std::make_shared<Job>(std::move(pair));
        auto* context=new Handle(job);
        if(!TrySubmitThreadpoolCallback(write_pair,context,nullptr)){
            delete context;return false;
        }
        active_=std::move(job);
        return true;
    }
};
class Diagnostics {
    // A callback can outlive the logger. It owns only the destination and
    // pending lines and never holds the queue lock across filesystem calls.
    struct Sink {
        const fs::path path;
        const size_t limit;
        std::mutex lock;
        std::deque<std::string> lines;
        uint64_t dropped=0;
        bool active=false;
        Sink(fs::path p,size_t cap):path(std::move(p)),limit(cap){}
    };
    using SharedSink=std::shared_ptr<Sink>;
    using Submit=decltype(&TrySubmitThreadpoolCallback);
    SharedSink sink;
    Submit submit=nullptr;
    std::mutex mu;std::deque<std::string> recent;
    std::string previous;ULONGLONG last=0;unsigned repeats=0;
    static void store(const Sink& out,const std::string& line){
        const auto& path=out.path;
        if(!out.limit)return;
        const auto size=std::min(line.size(),out.limit-1);
        std::error_code ec;
        if(fs::exists(path,ec)&&fs::file_size(path,ec)>out.limit-1-size){
            if(ec)return;
            auto old=path.wstring()+L".1",older=path.wstring()+L".2";
            if(GetFileAttributesW(old.c_str())!=INVALID_FILE_ATTRIBUTES && !MoveFileExW(old.c_str(),older.c_str(),MOVEFILE_REPLACE_EXISTING))return;
            if(!MoveFileExW(path.c_str(),old.c_str(),MOVEFILE_REPLACE_EXISTING))return;
        }
        std::ofstream output(path,std::ios::app|std::ios::binary);
        if(output)output.write(line.data(),static_cast<std::streamsize>(size)).put('\n');
    }
    static void CALLBACK drain(PTP_CALLBACK_INSTANCE,void* data) noexcept {
        std::unique_ptr<SharedSink> owned(static_cast<SharedSink*>(data));
        auto& out=**owned;
        for(;;){
            std::string line;
            uint64_t dropped;
            {
                std::lock_guard<std::mutex> guard(out.lock);
                if(out.lines.empty()){out.active=false;return;}
                line=std::move(out.lines.front());out.lines.pop_front();
                dropped=out.dropped;out.dropped=0;
            }
            try{
                if(dropped)store(out,"[WARNING] [LOG] KDW-W003 dropped="+std::to_string(dropped));
                store(out,line);
            }catch(...){} // Optional logging must never stop the queue.
        }
    }
    void append(std::string line){
        if(line.size()>2048)line.resize(2048);
        if(!submit){store(*sink,line);return;}
        SharedSink* job;
        {
            std::lock_guard<std::mutex> guard(sink->lock);
            sink->lines.push_back(std::move(line));
            if(sink->lines.size()>128){sink->lines.pop_front();++sink->dropped;}
            if(sink->active)return;
            job=new SharedSink(sink);
            sink->active=true;
        }
        if(!submit(drain,job,nullptr)){
            delete job;
            // Preserve the bounded backlog. The next log event retries.
            std::lock_guard<std::mutex> guard(sink->lock);
            sink->active=false;
        }
    }
public:
    Level minimum=Level::Info;
    explicit Diagnostics(fs::path p,size_t cap=512*1024):sink(std::make_shared<Sink>(std::move(p),cap)){}
    // Enable once after pinning the core, before logging the first event.
    void enable_async(Submit schedule=TrySubmitThreadpoolCallback) noexcept {submit=schedule;}
    bool idle() const {
        std::lock_guard<std::mutex> guard(sink->lock);
        return !sink->active && sink->lines.empty();
    }
    void write(Level level,const char* area,const char* code,const std::string& message,ULONGLONG now=GetTickCount64()) noexcept{
        try{if(level<minimum)return;std::lock_guard<std::mutex> guard(mu);
            std::string key=std::string(code)+" "+message.substr(0,1200);
            if(key==previous&&now-last<3000){++repeats;return;}
            SYSTEMTIME t{};GetLocalTime(&t);char ts[32];sprintf_s(ts,"[%02u:%02u:%02u.%03u] ",t.wHour,t.wMinute,t.wSecond,t.wMilliseconds);
            if(repeats){append(std::string(ts)+"[INFO] [LOG] KDW-I002 suppressed="+std::to_string(repeats));repeats=0;}
            previous=key;last=now;
            auto line=std::string(ts)+"["+levels[(unsigned)level]+"] ["+area+"] "+key;
            if(level>=Level::Warning){if(recent.size()==16)recent.pop_front();recent.push_back(std::string(code)+" "+area);}
            append(std::move(line));
        }catch(...){}
    }
    std::deque<std::string> issues(){std::lock_guard<std::mutex> guard(mu);return recent;}
};
}
