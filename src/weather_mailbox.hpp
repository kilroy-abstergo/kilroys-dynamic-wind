#pragma once
#include "atmosphere.hpp"
#include <mutex>
namespace kilroy {
// The game frame bridge writes at most four snapshots per second. The existing
// result filter never takes this lock or calls a weather API.
class WeatherMailbox {
    std::mutex lock_; WeatherSample latest_{};
public:
    void put(WeatherSample sample){std::lock_guard<std::mutex> guard(lock_);latest_=sample;}
    WeatherSample get(){std::lock_guard<std::mutex> guard(lock_);return latest_;}
};
}
