#pragma once
#include "switch_state.hpp"
namespace kilroy {
inline constexpr uint64_t directDryMs=425; // 250 ms FRAME cadence plus bounded jitter
// Bound a single late FRAME at two nominal 250 ms intervals plus 25 ms.
// Only an established, directly agreeing player/controller pair is eligible.
inline constexpr uint64_t sceneDryMs=525;
// This longer interval is for recognising a successor and releasing
// the old multiplier. It does not make a stale reading or vector fresh.
inline constexpr uint64_t releaseDryMs=750;
// V5 adds value-only evidence. No player or service identities leave the reader.
enum class Proof : uint32_t {
    Legacy,Barrier,Blank,Malformed,Unsafe,NoController,NoMask,InvalidMask,Conflict,
    Primary,Missing,ClearBackup,Multi,NotDry,Training,Agreement,Brief,Confirmed,Unproven,Start,DryChange
};
struct Evidence {
    unsigned player=0,controller=0;
    Proof state=Proof::Legacy;
    bool operator==(const Evidence& b)const noexcept {
        return player==b.player && controller==b.controller && state==b.state;
    }
};
inline const char* evidence_name(Proof proof) noexcept {
    switch(proof){
    case Proof::Barrier:return "lifecycle_barrier";
    case Proof::Blank:return "explicit_zero";
    case Proof::Malformed:return "invalid_player_flags";
    case Proof::Unsafe:return "player_not_confirmed";
    case Proof::NoController:return "controller_unavailable";
    case Proof::NoMask:return "controller_field_absent";
    case Proof::InvalidMask:return "invalid_controller_flags";
    case Proof::Conflict:return "masks_disagree";
    case Proof::Primary:return "player_field";
    case Proof::Missing:return "waiting_for_confirmation";
    case Proof::ClearBackup:return "zero_override_backup";
    case Proof::Multi:return "multiple_overrides";
    case Proof::NotDry:return "unsafe_weather_for_bridge";
    case Proof::Training:return "checking_agreement";
    case Proof::DryChange:return "continuous_dry_change";
    case Proof::Start:return "new_dry_sequence";
    case Proof::Agreement:return "sources_agree";
    case Proof::Brief:return "single_missing_field";
    case Proof::Confirmed:return "continuous_controller";
    case Proof::Unproven:return "no_recent_agreement";
    default:return "legacy_or_unavailable";
    }
}
inline bool dry_evidence(unsigned mask) noexcept {
    // The wind bit is additive in 0x34 (cloudy) and 0x3c (fog).
    // Wind alone, wet weather, storms and unknown flags never qualify.
    return (mask&(8u|16u|32u)) && !(mask&~(4u|8u|16u|32u));
}
inline bool bridged(Gate g) noexcept {return g==Gate::Bridge || g==Gate::Corroborated;}
}
