#pragma once
#include <windows.h>
#include "kilroy_wind_api.h"
#include "wind_display.hpp"
#include "version.h"
namespace kilroy {
static_assert(sizeof(KilroyWindV1)==48,"Windows x64 ABI layout");
struct WindFeed {
    SRWLOCK lock=SRWLOCK_INIT;
    KilroyWindV1 latest{};
    uint64_t fieldAt=0; // Same lock as latest. Private, never part of V1.
    // A clock collision has no coherent V1 representation. Retire the
    // last publication atomically until the next unambiguous update.
    void invalidate() noexcept {
        AcquireSRWLockExclusive(&lock);
        latest={};fieldAt=0;
        ReleaseSRWLockExclusive(&lock);
    }
    void update(uint64_t now,const WindDisplay& v,WeatherSample sample,Response command,float factor) noexcept {
        const bool live=v.field.status==FieldStatus::Live;
        const bool ctrl=live && sample.hasController;
        const unsigned flags=(v.operational?KDW_READY:0u)|(live?KDW_FIELD_LIVE:0u)|(command.bypass?KDW_BYPASS:0u)|
            (ctrl?KDW_CONTROLLER:0u)|(v.yielding?KDW_YIELDING:0u)|(v.transition?KDW_SETTLING:0u)|(v.automatic?KDW_AUTO:0u);
        const KilroyWindV1 next={sizeof(KilroyWindV1),KDW_API_V1,KILROY_BUILD,flags,now,live?v.field.mask:0,
            ctrl?sample.overrides:0,unsigned(v.mode),unsigned(v.field.kind),command.target,factor};
        AcquireSRWLockExclusive(&lock);
        latest=next;
        fieldAt=live?sample.at:0;
        ReleaseSRWLockExclusive(&lock);
    }
    int read(KilroyWindV1* out,unsigned size,uint64_t now) noexcept {
        if(!out || size<sizeof(KilroyWindV1))return 0;
        AcquireSRWLockShared(&lock);
        const auto snap=latest;
        const auto observed=fieldAt;
        ReleaseSRWLockShared(&lock);
        if(!snap.published_ms||snap.published_ms>now||now-snap.published_ms>KDW_MAX_AGE_MS)return 0;
        // A new worker publication must not extend the reader's original lease.
        // Reject the whole record: target and yield may also depend on the field.
        if((snap.flags & KDW_FIELD_LIVE) && !fresh(WeatherSample{observed},now))return 0;
        *out=snap;return 1;
    }
};
}
