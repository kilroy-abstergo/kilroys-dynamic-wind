/* Layout only. This stub does not test Windows x64 calling conventions. */
#ifndef _WIN32
#define __cdecl
#endif
#include "kilroy_wind_api.h"
#include <stddef.h>
_Static_assert(sizeof(KilroyWindV1)==48,"V1 size");
_Static_assert(offsetof(KilroyWindV1,published_ms)==16,"time");
_Static_assert(offsetof(KilroyWindV1,weather_mask)==24,"mask");
_Static_assert(offsetof(KilroyWindV1,mode)==32,"mode");
_Static_assert(offsetof(KilroyWindV1,target)==40,"target");
_Static_assert(offsetof(KilroyWindV1,applied)==44,"applied");
_Static_assert((KDW_RAIN|KDW_SNOW|KDW_WIND|KDW_FOG|KDW_CLOUD|KDW_SUN|KDW_STORM)==KDW_KNOWN_WEATHER,"mask bits");
