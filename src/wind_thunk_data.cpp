#include "wind_thunk.hpp"
static_assert(std::atomic<float>::is_always_lock_free && sizeof(std::atomic<float>) == 4);
static_assert(std::atomic<std::uint64_t>::is_always_lock_free && sizeof(std::atomic<std::uint64_t>) == 8);
extern "C" {
    void* g_kilroy_next = nullptr;
    alignas(4) std::atomic<float> g_kilroy_factor{1.0f};
    alignas(8) std::atomic<std::uint64_t> g_kilroy_hits{0};
    alignas(8) std::atomic<std::uint64_t> g_kilroy_sample{0};
}
