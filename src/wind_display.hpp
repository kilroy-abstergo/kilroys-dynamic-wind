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
    if (world_paused(sample,now)) return {FieldStatus::Paused, 0, Weather::Unknown};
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
inline int whole_percent(float factor) { return valid_factor(factor)?static_cast<int>(std::lround(factor * 100)):100; }

// Profile warnings are independent of engine readiness: a failed write must
// never imply a successful save or force otherwise valid wind back to native.
enum class ProfileNotice { None, Retry, Conflict, ReloadFailed, Bindings, InvalidSave, StartupRetry, StartupInvalid, Saving, BackupAvailable, Recovered };
inline bool startup_notice(ProfileNotice n){
    return n==ProfileNotice::StartupRetry || n==ProfileNotice::StartupInvalid || n==ProfileNotice::BackupAvailable;
}
struct ProfileAdvice {const char* code; const wchar_t* brief; const char* detail;};
inline ProfileAdvice profile_advice(ProfileNotice notice){
    switch(notice){
    case ProfileNotice::BackupAvailable:return {"recovery_available",L"Invalid INI. Session backup available.","Invalid INI. Follow the HUD to use a verified backup for this session, or repair the file for automatic retry."};
    case ProfileNotice::Recovered:return {"recovered_session",L"Backup active. Session only.","Backup active for this session. Repair the INI and reload or restart to resume saving. Session edits will be lost."};
    case ProfileNotice::Saving:return {"saving",L"Still saving. Keep the game open.","The INI write is still in progress. Keep the game open until it finishes."};
    case ProfileNotice::Retry:return {"retrying",L"Not saved. Retrying the INI write.","Settings apply this session. Retrying the INI write. Check folder permissions."};
    case ProfileNotice::Conflict:return {"external_change",L"INI changed. Saving paused. Check file.","Unsaved changes. The INI changed elsewhere. Restart or use an assigned Reload key to load the file and discard session edits."};
    case ProfileNotice::ReloadFailed:return {"reload_failed",L"Reload failed. Kept active settings.","Reload failed. Kept your settings. Check the INI and shortcuts, then restart or use an assigned Reload key."};
    case ProfileNotice::Bindings:return {"invalid_bindings",L"Check shortcuts. Settings not saved.","Check for invalid or duplicate shortcuts in the INI. Correct them before saving."};
    case ProfileNotice::InvalidSave:return {"invalid_save",L"Not saved. Check the INI.","Settings could not be verified. Check the INI. Restart or use an assigned Reload key to use the file and discard unsaved edits."};
    case ProfileNotice::StartupRetry:return {"read_retry",L"Cannot read INI. Retrying.","Cannot read the INI. Native wind until the file can be read."};
    case ProfileNotice::StartupInvalid:return {"invalid_ini",L"Fix the INI. Retrying in 10 seconds.","Invalid INI. Restore a valid copy. Wind stays native and checks for a correction every 10 seconds."};
    default:return {"ok",nullptr,""};
    }
}
inline const wchar_t* sky_hint(const CloudTrack& sky) noexcept {
    if(sky.gustLift>=.005f)return sky.edge.receding?L"Front gust easing.":L"Front gust active.";
    if(sky.trend.direction>0)return L"Cloud cover increasing.";
    if(sky.trend.direction<0)return L"Cloud cover decreasing.";
    if(sky.active())return L"Following measured cloud cover";
    return sky.samples?L"Checking cloud cover":nullptr;
}
enum class SkyState { None, Warming, Tracking, Gust, Clearing, RainCheck, StormCheck, Flags, Controlled, Rising, Falling, Easing, DryCheck, RainGust };
inline const wchar_t* sky_status(SkyState state) noexcept {
    switch(state){
    case SkyState::Warming:return L"Checking cloud cover.";
    case SkyState::Tracking:return L"Following measured cloud cover.";
    case SkyState::Gust:return L"Front gust active.";
    case SkyState::Easing:return L"Front gust easing.";
    case SkyState::Rising:return L"Cloud cover increasing.";
    case SkyState::Falling:return L"Cloud cover decreasing.";
    case SkyState::Clearing:return L"Clearing. Checking fresh cover.";
    case SkyState::RainCheck:return L"Checking rain. Holding steady wind.";
    case SkyState::RainGust:return L"Rain gust active.";
    case SkyState::DryCheck:return L"Checking if rain has stopped.";
    case SkyState::StormCheck:return L"Checking if the storm has passed.";
    case SkyState::Flags:return L"Cloud data missing. Using field flags.";
    case SkyState::Controlled:return L"Override detected. Using field flags.";
    default:return L"";
    }
}
enum class FullTarget { None, Calm, Storm, StormExit, Handoff, WindOnly, Response, Rounded };
inline const wchar_t* full_target_hint(FullTarget reason) noexcept {
    switch(reason){
    case FullTarget::Calm:return L"Calm is 100%. Lower Calm for less wind.";
    case FullTarget::Storm:return L"Storms keep full native gust strength";
    case FullTarget::StormExit:return L"Checking if the storm has passed.";
    case FullTarget::Handoff:return L"Holding 100% during a weather change.";
    case FullTarget::WindOnly:return L"Wind-only setting keeps full wind.";
    case FullTarget::Response:return L"Weather response targets full wind.";
    case FullTarget::Rounded:return L"Target rounds up to 100%.";
    default:return nullptr;
    }
}
struct WindDisplay {
    Mode mode = Mode::Manual, resume = Mode::Manual;
    FieldState field;
    int actual = 10, target = 10, preference = 10;
    bool operational = true, automatic = false;
    int pace=0;
    bool yielding=false,transition=false,resumeAuto=false;
    WindIssue issue=WindIssue::None;
    const wchar_t* weather_hint=nullptr; // Static strings, safe to reuse between frames.
    ProfileNotice notice=ProfileNotice::None;
    SkyState skyState=SkyState::None;
    int observedCover=-1;
    const wchar_t* smartHint=nullptr;
    bool checkingOverride=false,guardActive=false,smartProbing=false,smartScaling=false;
    FullTarget full=FullTarget::None;
    const wchar_t* travel_hint=nullptr; // Read-only pause panel only.
    bool operator==(const WindDisplay& b) const {
        return smartHint==b.smartHint && smartProbing==b.smartProbing && smartScaling==b.smartScaling &&
               full==b.full && guardActive==b.guardActive && checkingOverride==b.checkingOverride && skyState==b.skyState && observedCover==b.observedCover && notice==b.notice && travel_hint==b.travel_hint && weather_hint==b.weather_hint && issue==b.issue && mode == b.mode && resume == b.resume && field == b.field && actual == b.actual &&
               target == b.target && preference == b.preference && operational == b.operational && automatic == b.automatic && pace==b.pace && yielding==b.yielding && transition==b.transition && resumeAuto==b.resumeAuto;
    }
};
inline FullTarget full_target(const WindDisplay& v,const WindSettings& settings,
                              const Front& front,Response command) noexcept {
    if(!v.operational || v.mode!=Mode::Adaptive || command.bypass || v.yielding ||
       v.field.status!=FieldStatus::Live || v.field.kind==Weather::Unknown || v.target!=100)
        return FullTarget::None;
    if(command.target<1.f)return FullTarget::Rounded;
    if(front.current==Weather::Storm)
        return v.field.kind==Weather::Storm?FullTarget::Storm:FullTarget::StormExit;
    if(v.transition)return FullTarget::Handoff;
    if(front.current==Weather::Windy && settings.curve.windOnly==100)return FullTarget::WindOnly;
    // Lowering Calm cannot lower a fully lifted snow/rain/fog target.
    // During cloud tracking the cover can still leave room below the cap.
    if(settings.calm==1.f && (adaptive_target(front.current,0.f,settings.curve)<1.f ||
       (front.sky.active() && v.observedCover>=0 && v.observedCover<100)))return FullTarget::Calm;
    return FullTarget::Response;
}
// Derive labels only from a live worker snapshot. A sunny field bit is
// not proof of zero cloud. Never show an estimate as a raw measurement.
inline void describe_sky(WindDisplay& v,const WindSettings& s,const Front& f,const WeatherSample& w) noexcept {
    v.observedCover=-1;v.skyState=SkyState::None;
    if(!v.operational || v.yielding || v.mode!=Mode::Adaptive || v.field.status!=FieldStatus::Live ||
       v.field.kind==Weather::Unknown || v.weather_hint || s.curve.followClouds!=1)return;
    if(f.current==Weather::Storm && v.field.kind!=Weather::Storm){
        v.skyState=SkyState::StormCheck;return;
    }
    if(f.crossing==Front::Crossing::IntoDry){
        v.skyState=SkyState::DryCheck;return;
    }
    if(f.rain.holding || (f.clearing.active() && v.field.kind==Weather::Rain)){
        v.skyState=SkyState::RainCheck;return;
    }
    // Report measured cover alongside confirmed precipitation, separately
    // from the wind command. It never seeds the dry filter or estimates rain.
    if(f.current==v.field.kind && (f.current==Weather::Rain || f.current==Weather::Snow ||
       f.current==Weather::Storm) && w.hasController && !w.overrides && valid_factor(w.cover)){
        v.observedCover=whole_percent(w.cover);
        if(f.current==Weather::Rain && f.arrival.lift>=.005f)v.skyState=SkyState::RainGust;
        return;
    }
    if(w.mask!=16 && w.mask!=32 && w.mask!=48)return;
    if(w.hasController && w.overrides){v.skyState=SkyState::Controlled;return;}
    if(!usable_sky(w)){v.skyState=SkyState::Flags;return;}
    if(!f.sky.samples)return;
    v.observedCover=whole_percent(w.cover);
    v.skyState=f.clearing.active()?SkyState::Clearing:!f.sky.active()?SkyState::Warming:
               f.sky.gustLift>=.005f?(f.sky.edge.receding?SkyState::Easing:SkyState::Gust):
               f.sky.trend.direction>0?SkyState::Rising:f.sky.trend.direction<0?SkyState::Falling:SkyState::Tracking;
    v.weather_hint=sky_hint(f.sky);
}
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
