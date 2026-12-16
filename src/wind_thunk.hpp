#pragma once
#include <atomic>
#include <cstdint>
extern "C" {
    extern void* g_kilroy_next;
    extern std::atomic<float> g_kilroy_factor;
    extern std::atomic<float> g_kilroy_rise_limit;
    extern std::atomic<float> g_kilroy_peak_input;
    extern std::atomic<std::uint64_t> g_kilroy_hits;
    extern std::atomic<std::uint64_t> g_kilroy_sample;
    float KilroyWindThunk(void* weather);
}
