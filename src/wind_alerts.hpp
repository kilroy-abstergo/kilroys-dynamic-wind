#pragma once
#include "wind_monitor.hpp"
#include "weather_diagnostics.hpp"
namespace kilroy {
inline HudAlert core_alert(WindIssue issue) noexcept {
    const wchar_t* title=L"Wind filter unavailable";
    switch(issue){
    case WindIssue::Missing:title=L"CDAL not found";break;
    case WindIssue::Version:case WindIssue::Interface:title=L"CDAL incompatible";break;
    case WindIssue::Database:title=L"Game data mismatch";break;
    case WindIssue::Conflict:title=L"Wind filter conflict";break;
    case WindIssue::Health:title=L"Invalid wind readings";break;
    case WindIssue::Stalled:title=L"Wind readings stopped";break;
    case WindIssue::Settings:title=L"Settings unavailable";break;
    case WindIssue::None:case WindIssue::Disabled:return {};
    default:break;
    }
    const bool retry=issue==WindIssue::Stalled || issue==WindIssue::Health;
    return {Severity::Error,title,issue_hint(issue),retry?
        L"Native wind until 3 valid readings arrive.":L"Native wind. Check the setup and restart."};
}
inline bool switch_issue(Gate gate) noexcept {
    return gate==Gate::Fault || gate==Gate::Unsupported || gate==Gate::NoSignals ||
        gate==Gate::NoActivity || gate==Gate::Guarded || gate==Gate::SameActor ||
        gate==Gate::NotReady || gate==Gate::Controls || gate==Gate::Settling || gate==Gate::Changing;
}
inline bool switch_timeout(const Monitor& m,Gate gate,uint64_t now) noexcept {
    return m.switchSince && switch_issue(gate) && (gate==Gate::Fault ||
        (now>=m.switchSince && now-m.switchSince>=10000));
}
// Require evidence of play, never a boot timeout. A playable snapshot with
// an empty weather mask is still proof of play: the weather itself may fail.
// A missed pause or stale load message must not arm a later service gap.
inline bool can_warn(Monitor& m,const WeatherMessage& w,uint64_t now,bool missedPause) noexcept {
    const bool serviceReady=w.gate==Gate::ReadyGap && w.unavailable && fresh(w,now);
    if(w.gate==Gate::ReadyGap && !serviceReady){m.entered=0;return false;}
    const bool blocked=w.history.pauseAt && !serviceReady;
    const bool switching=switch_issue(w.gate) && w.gate!=Gate::NotReady && w.gate!=Gate::NoSignals;
    if(now<m.entered || (!switching && (missedPause || !w.safe || blocked ||
       w.gate==Gate::Closed || w.gate==Gate::Loading || w.gate==Gate::NotReady)))m.entered=0;
    if(!w.safe || blocked){
        // Only a verified in-session switch watchdog can report a stuck
        // handoff. Loading and unknown readiness have no timeout escape.
        return switching && fresh(w,now) && m.entered && switch_timeout(m,w.gate,now);
    }
    if(serviceReady && !m.entered)m.entered=now;
    if(!m.entered && fresh(w,now) && !w.unavailable && !w.conflict &&
       (w.gate==Gate::Normal || w.gate==Gate::ProviderField || bridged(w.gate) ||
        w.gate==Gate::Recovered || w.gate==Gate::NoField))m.entered=now;
    return m.entered && now-m.entered>=Monitor::entryMs;
}
inline HudAlert alert_for(Monitor& m,const WindDisplay& v,ReaderState reader,Gate gate,
                          uint64_t now,bool reportFailed,bool backupFailed,uint64_t observed=0) noexcept {
    const bool readyGap=gate==Gate::ReadyGap && recent_weather(observed,now);
    // Auto without the optional reader is a supported core-only install.
    // A misplaced reader or broken dependency warrants a visible explanation.
    const bool partial=v.automatic && v.mode==Mode::Manual && (reader==ReaderState::Misplaced ||
        reader==ReaderState::Duplicate || reader==ReaderState::HostMissing || reader==ReaderState::LuaMissing ||
        reader==ReaderState::LuaMisplaced || reader==ReaderState::NotLoaded || reader==ReaderState::Conflict ||
        reader==ReaderState::SafeMode || reader==ReaderState::Configured || reader==ReaderState::Marker ||
        reader==ReaderState::HostInactive || reader==ReaderState::BuildPending ||
        reader==ReaderState::WorldOff || reader==ReaderState::SnapshotsOff ||
        (readyGap && reader==ReaderState::NoSnapshot) || m.silent.failed);
    const bool lost=partial || (v.mode==Mode::Adaptive && reader!=ReaderState::Live && reader!=ReaderState::Paused);
    if(readyGap || reader==ReaderState::Live || reader==ReaderState::Empty || reader==ReaderState::UnknownFlags || gate==Gate::NoField)m.played=true;
    if(gate==Gate::Closed || gate==Gate::Loading)m.played=false;
    // A loaded provider may return no snapshot for the entire title screen.
    // No active field has been lost yet. Missing files, incompatible data,
    // clock conflicts and faults after play still follow normal detection.
    const bool waiting=!m.played && !m.silent.failed && (reader==ReaderState::NoSnapshot || reader==ReaderState::NoFrames ||
        reader==ReaderState::Empty || reader==ReaderState::Unverified);
    m.reader.observe(now,!waiting && (v.mode==Mode::Adaptive || partial) && reader!=ReaderState::Paused,lost,observed);
    if(reader!=ReaderState::Paused || !switch_issue(gate) || (gate==Gate::NotReady && !m.played))m.switchSince=0;
    else if(!m.switchSince || now<m.switchSince)m.switchSince=now;
    if(v.issue!=WindIssue::Settings && v.issue!=WindIssue::None)return core_alert(v.issue);
    if(v.notice!=ProfileNotice::None && v.notice!=ProfileNotice::Saving){
        if(v.notice==ProfileNotice::Recovered)return {Severity::Info,L"Backup in use",
            L"Settings apply for this session only.",L"Repair the INI and restart to save changes."};
        if(startup_notice(v.notice))return {Severity::Error,L"Wind settings unavailable",
            profile_advice(v.notice).brief,L"Native wind. Checking the INI every 10 s."};
        return {Severity::Warning,L"Check wind settings",profile_advice(v.notice).brief,
            v.notice==ProfileNotice::Retry?L"Check folder access. Retrying automatically.":
            L"Check KilroyDynamicWind.ini before restarting."};
    }
    if(v.issue==WindIssue::Settings)return core_alert(v.issue);
    if(switch_timeout(m,gate,now))
        return {Severity::Error,L"Character switch on hold",
            gate==Gate::Fault?L"Actor read failed. Recovery stopped for safety.":
            gate==Gate::Unsupported?L"Waiting for BSX to confirm player control.":
            gate==Gate::NoSignals?L"BSX load events are unavailable.":
            L"Waiting for confirmed player control.",
            L"Native wind. If stuck, reload your save."};
    if(m.meter.mismatch && reader!=ReaderState::Paused && !v.yielding && v.mode!=Mode::Vanilla)
        return {Severity::Error,L"Wind output mismatch",L"The measured scale differs from the request.",
            L"Check other wind mods and the incident report."};
    if(m.reader.unstable && (reader==ReaderState::SafeMode || reader==ReaderState::Configured))
        return {Severity::Warning,L"BSX Safe Mode",reader==ReaderState::SafeMode?
            L"Plugin loading stopped. Check BSX/bsx.log.":L"SafeMode=1 in BSX/bsx.ini.",
            L"Use Manual while you check BSX."};
    if(m.reader.unstable && (reader==ReaderState::WorldOff || reader==ReaderState::SnapshotsOff))
        return {Severity::Warning,L"BSX readings disabled",reader_advice(reader).brief,
                L"Check the setting with the game closed."};
    if(m.reader.unstable && reader==ReaderState::BuildPending)
        return {Severity::Warning,L"BSX patch check pending",L"Check for new CDAL game data.",
                L"Use Manual until BSX confirms support."};
    if(m.silent.failed && m.reader.unstable)
        return {Severity::Warning,L"No weather frames",L"Wind calls are active. The reader has sent no frames.",
                L"Check the BSX log and weather plugin."};
    if(readyGap && m.reader.unstable && reader==ReaderState::NoSnapshot)
        return {Severity::Warning,L"Weather provider unavailable",L"World ready. No weather data from BSX.",
                L"Check BSX.Lua. Retrying automatically."};
    if(partial && m.reader.unstable)
        return {Severity::Warning,L"Auto is using Manual",reader_advice(reader).brief,
            L"Check the weather reader and BSX files."};
    if(m.reader.unstable && m.reader.breaks>=2)
        return {Severity::Warning,L"Weather reader unstable",L"Repeated gaps in field weather.",
            L"Native wind during gaps. Check the BSX log."};
    if(m.reader.unstable && !lost)
        return {Severity::Warning,L"Checking weather stability",L"Waiting for three fresh field readings.",
            L"Monitoring the weather reader."};
    if(m.reader.unstable)
        return {Severity::Warning,gate==Gate::NoField?L"No field after switch":
            reader==ReaderState::Conflict?L"Weather readings disagree":
            reader==ReaderState::Stale?L"Weather reading expired":L"Adaptive wind on hold",
            reader_advice(reader).brief,
            v.automatic && v.mode==Mode::Manual?L"Auto is using Manual.":L"Native wind. Retrying while you play."};
    if(backupFailed)return {Severity::Warning,L"Backup failed",L"Settings saved. Recovery copy unavailable.",
        L"Check write access to the settings folder."};
    if(reportFailed)return {Severity::Warning,L"Wind report unavailable",L"Could not save the diagnostic report.",
        L"Check folder access. Retrying in 10 s."};
    return {};
}
// Replace the introductory card only for a diagnosed setup fault. Lack of
// world data is normal while waiting at the title screen or loading a save.
inline HudAlert boot_diagnosis(const Monitor& m,const WindDisplay& v,ReaderState r,
                                const WeatherMessage& w,HudAlert alert,uint64_t now) noexcept {
    if(m.everPlayed || m.played || w.at || !w.safe || w.history.pauseAt || w.gate==Gate::Loading ||
       w.gate==Gate::Closed || v.issue==WindIssue::Disabled)return {};
    if(v.issue!=WindIssue::None && v.issue!=WindIssue::Stalled && v.issue!=WindIssue::Health)
        return alert;
    if(v.mode!=Mode::Adaptive && !v.automatic)return {};
    if(v.automatic && v.mode==Mode::Manual && r==ReaderState::Missing)return {};
    switch(r){
    case ReaderState::Missing:case ReaderState::Misplaced:case ReaderState::HostMissing:
    case ReaderState::LuaMissing:case ReaderState::LuaMisplaced:case ReaderState::Duplicate:
    case ReaderState::SafeMode:case ReaderState::Configured:case ReaderState::WorldOff:
    case ReaderState::SnapshotsOff:
        return {Severity::Error,r==ReaderState::SafeMode || r==ReaderState::Configured?
            L"BSX Safe Mode":L"Weather reader unavailable",reader_advice(r).brief,
            v.automatic?L"Auto is using Manual. Check the wind report.":L"Use Manual or check the wind report."};
    case ReaderState::NotLoaded:case ReaderState::HostInactive:case ReaderState::BuildPending:
        // Module startup and patch checks can legitimately be late.
        if(m.reader.unstable && m.reader.last && m.reader.debt>=5000)
            return {Severity::Warning,L"Weather reader not ready",reader_advice(r).brief,L"Check the BSX log if this persists."};
        break;
    case ReaderState::NoFrames:
        if(m.silent.failed && m.silent.since && now>=m.silent.since && now-m.silent.since>=60000)
            return {Severity::Warning,L"No weather frames",L"Wind is active. No reader frames for 60 s.",L"Check the reader and BSX log."};
        break;
    default:break;
    }
    return {};
}
inline Monitor::Family fault_family(const WindDisplay& v,const Monitor& m,bool boot) noexcept {
    if(boot)return Monitor::Setup;
    if(v.issue==WindIssue::Settings || v.notice!=ProfileNotice::None)return Monitor::Storage;
    if(v.issue!=WindIssue::None || m.meter.mismatch || m.repeats.active==RepeatWatch::Invalid ||
       m.repeats.active==RepeatWatch::Mismatch)return Monitor::Wind;
    return m.reader.unstable || m.repeats.active==RepeatWatch::Reader || m.switchSince?
        Monitor::Weather:Monitor::Storage;
}
inline uint32_t fault_bits(const WindDisplay& v,ReaderState state,const Monitor& m,
                           bool invalid,bool backup,bool report) noexcept {
    using R=RepeatWatch;
    uint32_t mask=0;
    if((v.mode==Mode::Adaptive || (v.automatic && m.played)) &&
       state!=ReaderState::Live && state!=ReaderState::Paused)mask|=1u<<R::Reader;
    if(!v.yielding && v.mode!=Mode::Vanilla){
        if(invalid)mask|=1u<<R::Invalid;
        if(m.meter.state==Signal::Mismatch)mask|=1u<<R::Mismatch;
    }
    if(backup)mask|=1u<<R::Backup;
    if(report)mask|=1u<<R::Report;
    if(v.notice!=ProfileNotice::None && v.notice!=ProfileNotice::Saving && v.notice!=ProfileNotice::Recovered)
        mask|=1u<<(R::Settings+unsigned(v.notice));
    return mask;
}
inline HealthView health_view(const Monitor& m,const WindDisplay& v,bool bypass) noexcept {
    const auto& f=m.meter;
    HealthView h{};
    if(f.ratio>=0){h.input=f.input;h.output=f.output;h.ratio=f.ratio;h.expected=f.expected;}
    if(is_problem(m.current)){
        h.status=m.current.level==Severity::Error?Health::Fault:Health::Problem;
        h.reason=m.current.title;
    }else if(!v.operational || bypass){
        h.status=Health::Paused;
        h.reason=v.yielding?L"Override / native":v.field.status==FieldStatus::Paused?
            L"Waiting for play":v.mode==Mode::Vanilla?L"Vanilla selected":L"Native wind";
    }else if(m.recovery.pending){
        h.status=Health::Checking;
        h.reason=f.state==Signal::Quiet?L"Quiet / awaiting wind":L"Verifying recovery";
    }else if(f.state==Signal::Match && f.good>=3){
        h.status=Health::Verified;h.reason=L"Filter verified";
    }else if(f.state==Signal::Invalid || f.state==Signal::Mismatch){
        h.status=Health::Problem;h.reason=L"Rechecking output";
    }else if(f.state==Signal::Quiet)h.reason=L"Quiet / no ratio";
    else if(f.state!=Signal::Waiting){h.reason=L"Sampling output";h.status=Health::Checking;}
    return h;
}
inline bool suppress_overlay(const WeatherSample& w,uint64_t now,const Monitor& m) noexcept {
    // Keep errors available if the switch guard itself has failed.
    return world_paused(w,now) && !(m.current && switch_timeout(m,w.gate,now));
}
}
