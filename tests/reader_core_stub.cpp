#ifdef CHECK_V4
#include "../src/switch_state.hpp"
constexpr auto expected=4;
#else
constexpr auto expected=3;
#endif
// Test-only stand-in for the core. Built in a separate fixture directory.
static unsigned calls, mask, state, ctrl, count, version;
extern "C" __declspec(dllexport) void KilroyPublishWorldV1(unsigned m,unsigned s) {
    ++calls;version=1;mask=m;state=s;ctrl=count=0;
}
extern "C" __declspec(dllexport) unsigned ReceivedCalls() { return calls; }
extern "C" __declspec(dllexport) int Received(unsigned m,unsigned s,unsigned c,unsigned n) {
#ifdef CHECK_V2
#ifdef CHECK_V3
    return version==expected && mask==m && state==s && ctrl==c && count==n;
#else
    return version==2 && mask==m && state==s && ctrl==c && count==n;
#endif
#else
    return version==1 && mask==m && state==s && !ctrl && !count;
#endif
}
#ifdef CHECK_V3
static float lastCover;
static unsigned long long lastStamp;
extern "C" __declspec(dllexport) void KilroyPublishWorldV3(unsigned m,unsigned s,unsigned c,unsigned n,float value,unsigned long long stamp){
    ++calls;version=3;mask=m;state=s;ctrl=c;count=n;lastCover=value;lastStamp=stamp;
}
extern "C" __declspec(dllexport) int SkyMatches(float value,unsigned long long ceiling){
    return version==expected && lastCover==value && lastStamp && lastStamp<=ceiling;
}
#endif
#ifdef CHECK_V2
extern "C" __declspec(dllexport) void KilroyPublishWorldV2(unsigned m,unsigned s,unsigned c,unsigned n){
    ++calls;version=2;mask=m;state=s;ctrl=c;count=n;
}
#endif

#ifdef CHECK_V4
using namespace kilroy;
static Gate lastGate=Gate::Normal;
extern "C" __declspec(dllexport) unsigned ReceivedGate(){return unsigned(lastGate);}
extern "C" __declspec(dllexport) Gate __cdecl KilroySwitchSampleV1(
    SwitchStability* chain,unsigned long long now,unsigned long long generation,SwitchReading* s){
    auto g=chain->confirm(now,generation,20,10,now);
    if(g!=Gate::Change)return g;
    *s={16,1,0,.25f};return Gate::Recovered;
}
extern "C" __declspec(dllexport) void __cdecl KilroyPublishWorldV4(unsigned m,unsigned s,unsigned c,unsigned n,
        float cover,unsigned long long stamp,Gate g){
    KilroyPublishWorldV3(m,s,c,n,cover,stamp);
    lastGate=g;
    version=(m==16 && s==1 && g!=Gate::Recovered)?0:4;
}
#ifdef CHECK_V5
#include "../src/weather_evidence.hpp"
static Evidence seen{};
static unsigned bsxMode=0,detail=0,events=0,joins=0,streak=0;
extern "C" __declspec(dllexport) void ReaderBSXMode(unsigned n){bsxMode=n;}
extern "C" __declspec(dllexport) unsigned TravelObserved(unsigned field){
    return field==0?detail:field==1?events:field==2?joins:streak;
}
extern "C" __declspec(dllexport) void KilroyTravelNoteV1(unsigned n,unsigned e,unsigned j,unsigned k){
    detail=n;events=e;joins=j;streak=k;
}
extern "C" __declspec(dllexport) unsigned ReceivedProof(){
    return seen.controller==32 && !seen.player?unsigned(seen.state):0;
}
extern "C" __declspec(dllexport) unsigned __cdecl KilroyPublishWorldV5(unsigned m,unsigned s,unsigned c,unsigned n,
        float cover,unsigned long long stamp,Gate g,unsigned player,unsigned ctl,Proof proof){
    seen={player,ctl,proof};
    KilroyPublishWorldV4(m,s,c,n,cover,stamp,g);
    return bsxMode; // run both switch-capable and BSX-only paths
}
#endif
#endif

#ifdef CHECK_V6
static float wetValue=-1;
extern "C" __declspec(dllexport) float ReceivedPrecip(){return wetValue;}
extern "C" __declspec(dllexport) unsigned __cdecl KilroyPublishWorldV6(unsigned m,unsigned s,unsigned c,unsigned n,
        float cover,unsigned long long stamp,Gate g,unsigned player,unsigned ctl,Proof proof,float wet){
    wetValue=wet;
    return KilroyPublishWorldV5(m,s,c,n,cover,stamp,g,player,ctl,proof);
}
#endif
