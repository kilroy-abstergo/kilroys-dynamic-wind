#pragma once
#include "wind_status.hpp"
#include "atmosphere.hpp"
#include <sstream>
#include <iomanip>

namespace kilroy {
enum class FieldStatus { Waiting, Live, Stale, Paused };
struct FieldState {
    FieldStatus status = FieldStatus::Waiting;
    unsigned mask = 0;
    Weather kind = Weather::Unknown;
    bool operator==(const FieldState& b) const {
        return status == b.status && mask == b.mask && kind == b.kind;
    }
};
inline FieldState field_state(WeatherSample sample, uint64_t now) {
    if (!sample.at) return {};
    if (!fresh(sample, now)) return {FieldStatus::Stale, sample.mask, Weather::Unknown};
    if (!sample.safe) return {FieldStatus::Paused, 0, Weather::Unknown};
    return {FieldStatus::Live, sample.mask, classify(sample.mask)};
}
inline const char* field_status_name(FieldStatus status) {
    switch (status) {
    case FieldStatus::Live: return "fresh";
    case FieldStatus::Paused: return "world-unavailable";
    case FieldStatus::Stale: return "stale";
    default: return "waiting";
    }
}
inline std::string mask_text(const FieldState& f) {
    if (f.status == FieldStatus::Waiting || f.status == FieldStatus::Paused) return "n/a";
    std::ostringstream out;
    out << "0x" << std::uppercase << std::hex << std::setw(2) << std::setfill('0') << f.mask;
    return out.str();
}
inline int whole_percent(float factor) { return static_cast<int>(std::lround(factor * 100)); }

struct WindDisplay {
    Mode mode = Mode::Manual, resume = Mode::Manual;
    FieldState field;
    int actual = 10, target = 10, preference = 10;
    bool operational = true, automatic = false;
    int pace=0;
    bool yielding=false,transition=false,resumeAuto=false;
    WindIssue issue=WindIssue::None;
    bool operator==(const WindDisplay& b) const {
        return issue==b.issue && mode == b.mode && resume == b.resume && field == b.field && actual == b.actual &&
               target == b.target && preference == b.preference && operational == b.operational && automatic == b.automatic && pace==b.pace && yielding==b.yielding && transition==b.transition && resumeAuto==b.resumeAuto;
    }
};
inline WindDisplay wind_display(const WindSettings& settings, FieldState field, Response command,
                                float applied, bool operational, bool automatic) {
    return {settings.mode, settings.resume, field, whole_percent(applied), whole_percent(command.target),
            whole_percent(settings.mode == Mode::Adaptive ? settings.calm : settings.manual), operational, automatic,settings.curve.pace,false,false,settings.resumeAuto};
}
inline std::string weather_event(const WindDisplay& view) {
    return std::string("field=") + field_status_name(view.field.status) + " mask=" + mask_text(view.field) +
           " weather=" + weather_name(view.field.kind) + " mode=" + mode_name(view.mode) +
           " target=" + std::to_string(view.target) + "% applied=" + std::to_string(view.actual) + "%";
}
}
