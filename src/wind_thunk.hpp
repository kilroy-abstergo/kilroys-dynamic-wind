#pragma once
#include <atomic>
#include <cstdint>
extern "C" {
    extern void* g_kilroy_next;
    extern std::atomic<float> g_kilroy_factor;
    extern std::atomic<std::uint64_t> g_kilroy_hits;
    extern std::atomic<std::uint64_t> g_kilroy_sample;
    float KilroyWindThunk(void* weather);
}
