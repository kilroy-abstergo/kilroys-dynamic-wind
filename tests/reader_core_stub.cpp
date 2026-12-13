// Test-only stand-in for the core. Built in a separate fixture directory.
static unsigned calls;
extern "C" __declspec(dllexport) void KilroyPublishWorldV1(unsigned, unsigned) { ++calls; }
extern "C" __declspec(dllexport) unsigned ReceivedCalls() { return calls; }

#ifdef CHECK_V2
static unsigned kind=0; // 1 = live, 2 = unavailable, 3 = unexpected state
extern "C" __declspec(dllexport) void KilroyPublishWorldV2(unsigned mask,unsigned state,unsigned valid,unsigned count){
    ++calls;kind=(mask==17 && state==1 && valid && count==3)?1:state==2&&!mask&&!valid&&!count?2:3;
}
extern "C" __declspec(dllexport) unsigned ReceivedKind(){return kind;}
#endif
