#pragma once
// Windows-only test seams. Delay an actual INI flush, or the next scheduled
// callback. No global OS settings, external processes or profile locations.
#include <windows.h>
#include <atomic>
#include <memory>
#include <stdexcept>

namespace disk_fixture {
enum class Fault { None, Flush, Callback, Reject };
inline std::atomic<Fault> fault{Fault::None};
inline HANDLE entered=nullptr,release=nullptr;
inline bool take(Fault expected){return fault.compare_exchange_strong(expected,Fault::None);}
inline void arm(Fault next){
    ResetEvent(entered);ResetEvent(release);
    fault.store(next);
}
inline void wait(){
    if(WaitForSingleObject(entered,6000)!=WAIT_OBJECT_0)throw std::runtime_error("expected disk gate");
}
inline void resume(){SetEvent(release);}
inline bool stop(){
    SetEvent(entered);
    return WaitForSingleObject(release,8000)==WAIT_OBJECT_0;
}
inline BOOL WINAPI flush(HANDLE h){
    if(take(Fault::Flush) && !stop())return FALSE;
    return FlushFileBuffers(h);
}
struct Start { PTP_SIMPLE_CALLBACK fn; void* data; };
inline void CALLBACK delayed(PTP_CALLBACK_INSTANCE instance,void* ptr){
    std::unique_ptr<Start> start(static_cast<Start*>(ptr));
    stop();
    start->fn(instance,start->data);
}
inline BOOL WINAPI schedule(PTP_SIMPLE_CALLBACK fn,void* arg,PTP_CALLBACK_ENVIRON env){
    if(take(Fault::Reject))return FALSE;
    if(!take(Fault::Callback))return TrySubmitThreadpoolCallback(fn,arg,env);
    auto* p=new Start{fn,arg};
    if(TrySubmitThreadpoolCallback(delayed,p,env))return TRUE;
    delete p;
    return FALSE;
}
}
