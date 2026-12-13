#pragma once
#include <stdint.h>
/* Kilroy's Dynamic Wind | public read-only Windows x64 API. Resolve
   KilroyReadWindV1 from the loaded KilroyDynamicWind.asi on a normal worker.
   Pass a caller-owned struct and its size. Zero = absent, stale or invalid.
   No pointers, callbacks, game addresses or ownership cross this boundary. */
#define KDW_API_V1 1u
#define KDW_MAX_AGE_MS 500u
/* READY means the wind filter is operational. FIELD_LIVE means a safe field
   sample was available. A zero or unrecognized mask still has weather=0.
   Interpret override_count only with CONTROLLER. It never identifies an owner.
   SETTLING means a pending classification, independent of multiplier easing.
   On read failure discard prior data. The export leaves the buffer untouched. */
#define KDW_READY 1u
#define KDW_FIELD_LIVE 2u
#define KDW_BYPASS 4u
#define KDW_CONTROLLER 8u
#define KDW_YIELDING 16u
#define KDW_SETTLING 32u
#define KDW_AUTO 64u
/* Multiple bits may coexist. The category below is the primary observation,
   not necessarily the class currently driving a delayed response. */
#define KDW_RAIN 1u
#define KDW_SNOW 2u
#define KDW_WIND 4u
#define KDW_FOG 8u
#define KDW_CLOUD 16u
#define KDW_SUN 32u
#define KDW_STORM 64u
#define KDW_KNOWN_WEATHER 127u
typedef struct KilroyWindV1 {
    uint32_t size, api, build, flags;
    uint64_t published_ms; /* GetTickCount64 */
    uint32_t weather_mask, override_count;
    uint32_t mode; /* 0 adaptive, 1 manual, 2 serenity, 3 vanilla */
    uint32_t weather; /* 0 unknown, 1 sun, 2 cloud, 3 fog, 4 wind, 5 rain, 6 snow, 7 storm */
    float target, applied; /* native strength multipliers in [0,1], not velocities */
} KilroyWindV1;
typedef int (__cdecl *KilroyReadWindV1Fn)(KilroyWindV1*,uint32_t);
