// Consumer example. No dependency on the game, CDAL, or a running wind mod.
#include <windows.h>
#include "field_observer.hpp"
#include <cstdio>
bool query_wind(KilroyWindV1& data) {
    data={}; // A failed poll must not leave the previous storm in a reused buffer.
    HMODULE core=nullptr;
    if(!GetModuleHandleExW(0,L"KilroyDynamicWind.asi",&core))return false;
    auto read=reinterpret_cast<KilroyReadWindV1Fn>(GetProcAddress(core,"KilroyReadWindV1"));
    KilroyWindV1 next{};
    const bool valid=read && read(&next,sizeof next) && wind_example::valid(next,GetTickCount64());
    FreeLibrary(core);
    if(valid)data=next;
    return valid;
}
std::optional<wind_example::Observation> poll_field() {
    KilroyWindV1 raw{};
    if(!query_wind(raw))return std::nullopt;
    return wind_example::observe(raw,GetTickCount64());
}
#ifdef KDW_TEST_CONSUMER
int main() {
    KilroyWindV1 state{};
    if(query_wind(state))return 1;
    auto library=LoadLibraryW(L"KilroyDynamicWind.asi");
    if(!library)return 2;
    bool stale=query_wind(state);
    FreeLibrary(library);
    if(stale)return 3;
    std::puts("PASS: independent client tolerates absent and dormant ASI");
    return 0;
}
#endif
