#pragma once
#include "profile_recovery.hpp"
#include "weather_diagnostics.hpp"
#include <memory>
#include <utility>

namespace kilroy {
// One independent request per channel. Only the wind worker may submit or
// poll. The callback never borrows the state, menu or any mutable settings.
// The production ASI is pinned before any asynchronous dispatch.
enum class Dispatch { Background, Inline };
template<class Request> class DiskTask {
    struct Job {
        Request data;
        std::atomic<bool> done{false};
        explicit Job(Request request):data(std::move(request)){}
    };
    using Handle=std::shared_ptr<Job>;
    Handle job_;
    static void CALLBACK run(PTP_CALLBACK_INSTANCE,void* context) noexcept {
        std::unique_ptr<Handle> owner(static_cast<Handle*>(context));
        Job& job=**owner;
        job.data.execute();
        job.done.store(true,std::memory_order_release);
    }
public:
    DiskTask()=default;
    DiskTask(const DiskTask&)=delete;
    DiskTask& operator=(const DiskTask&)=delete;
    bool busy() const noexcept {return bool(job_);}
    bool submit(Request request) noexcept {
        if(job_)return false;
        try {
            auto job=std::make_shared<Job>(std::move(request));
            auto* owner=new Handle(job);
            if(!TrySubmitThreadpoolCallback(run,owner,nullptr)){
                delete owner;return false;
            }
            job_=std::move(job);
            return true;
        }catch(...){return false;}
    }
    std::shared_ptr<Request> poll() noexcept {
        if(!job_ || !job_->done.load(std::memory_order_acquire))return {};
        std::shared_ptr<Request> result(job_,&job_->data);
        job_.reset();
        return result;
    }
};

enum class ProfileOp { Startup, Recover, Reload, Save };
struct ProfileRequest {
    ProfileOp op;
    uint64_t edit;
    fs::path path;
    Settings settings;
    SettingsRevision disk;
    SaveIssue issue=SaveIssue::Io;
    bool allowRecovery=false,offer=false,recovered=false,backupOK=true;
    bool policyOnly=false;
    void execute() noexcept {
        try {
            if(op==ProfileOp::Save){
                if(policyOnly){
                    issue=persist_smart_default(path,disk);
                    if(issue==SaveIssue::None && !settings.legacy)backupOK=recovery::checkpoint(path,disk);
                }else if(persist_settings(path,settings,&disk,&issue))
                    backupOK=recovery::checkpoint(path,disk);
            }else{
                settings=read_settings(path,&disk,&issue);
                if(issue==SaveIssue::Invalid){
                    Settings saved;
                    offer=recovery::available(path,saved);
                    if(offer && allowRecovery){
                        recovered=true;
                        settings=std::move(saved);
                        issue=SaveIssue::None;
                    }
                }
            }
        }catch(...){issue=SaveIssue::Io;}
        if(issue==SaveIssue::Io)settings.valid=settings.bindingsOK=false;
    }
};

struct ReaderCheck {
    fs::path folder;
    ReaderFiles files{};
    bool ok=false;
    std::string (*version)(const wchar_t*)=nullptr;
    std::string found="unknown";
    void execute() noexcept {
        try {files=reader_files(folder);
            if(version && files.reader==Presence::Found)
                found=version((folder/L"BSX"/L"plugins"/L"KilroyWindWeather.dll").c_str());
            ok=true;}catch(...){}
    }
};
}
