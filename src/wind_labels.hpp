#pragma once
#include "wind_display.hpp"
namespace kilroy {
// Presentation only. Leave the field classification and public feed intact.
inline Weather panel_weather(const WindDisplay& v) noexcept {
    if(v.mode!=Mode::Adaptive || !v.operational || v.yielding ||
       v.field.status!=FieldStatus::Live)return Weather::Unknown;
    if(v.field.kind==Weather::Sunny || v.field.kind==Weather::Cloudy){
        if(v.observedCover>=65 && v.observedCover<=100)return Weather::Cloudy;
        if(v.observedCover>=0 && v.observedCover<=15)return Weather::Sunny;
    }
    return v.field.kind;
}
inline std::wstring wind_headline(const WindDisplay& v) {
    if (!v.operational) return L"Wind inactive";
    if(v.yielding)return L"Native wind";
    if (v.field.status==FieldStatus::Paused) return L"World paused";
    switch(v.mode) {
    case Mode::Manual: return L"Wind control";
    case Mode::Serenity: return L"Quiet air";
    case Mode::Vanilla: return L"Native wind";
    default: {
        if(v.field.status==FieldStatus::Live && v.observedCover>=0 && v.observedCover<=100 &&
           (v.field.kind==Weather::Sunny || v.field.kind==Weather::Cloudy))
            return L"Cover "+std::to_wstring(v.observedCover)+L"%";
        if(v.skyState==SkyState::StormCheck)return L"Storm check";
        if(v.skyState==SkyState::DryCheck || v.skyState==SkyState::RainCheck)return L"Rain check";
        if(v.skyState==SkyState::Controlled || v.skyState==SkyState::Flags)return L"Field flags";
        const wchar_t* weather[]={L"Awaiting weather",L"Clear skies",L"Cloud cover",L"Fog",L"Windy",L"Rain",L"Snow",L"Storm"};
        return weather[static_cast<unsigned>(v.field.kind)];
    }}
}
inline const wchar_t* wind_detail(const WindDisplay& v) {
    if(v.field.status==FieldStatus::Paused && v.travel_hint)return v.travel_hint;
    if(v.issue==WindIssue::Settings && startup_notice(v.notice))
        return profile_advice(v.notice).brief;
    if (!v.operational) return issue_hint(v.issue);
    if(v.notice!=ProfileNotice::None)return profile_advice(v.notice).brief;
    if(v.smartHint)return v.smartHint;
    if(v.checkingOverride)return L"Checking for a stable return to field weather.";
    if(v.smartProbing)return L"Smart checking one override for steady weather.";
    if(v.yielding)return L"Weather override active. Scaling paused.";
    if(v.guardActive)return L"Gust Guard is softening a sustained gust";
    if(const auto hint=full_target_hint(v.full))return hint;
    if(v.smartScaling)return L"Smart scaling with one steady override.";
    if(v.field.status==FieldStatus::Live && v.skyState!=SkyState::None)
        return sky_status(v.skyState);
    if(v.transition)return L"Waiting for a stable weather reading.";
    if (v.field.status==FieldStatus::Paused) return L"Native wind until play resumes";
    if ((v.mode==Mode::Adaptive || v.automatic) && v.weather_hint) return v.weather_hint;
    switch(v.mode) {
    case Mode::Manual: return v.automatic?L"Auto is waiting for field weather":L"Player-set strength";
    case Mode::Serenity: return L"Gentle gusts at a fixed strength";
    case Mode::Vanilla: return L"The game controls the wind";
    default:
        if (v.field.status==FieldStatus::Stale) return L"Reading expired. Using native wind.";
        switch(v.field.kind) {
        case Weather::Sunny: return L"Using your calm wind preference";
        case Weather::Cloudy: return L"Cloud lift from your Response settings";
        case Weather::Fog: return L"Fog lift from your Response settings";
        case Weather::Rain: return L"Rain lift from your Response settings";
        case Weather::Storm: return L"Storms keep full native gust strength";
        case Weather::Snow: return L"Snow lift from your Response settings";
        case Weather::Windy: return v.target==100?L"Wind-only weather keeps full native wind":L"Wind-only lift from your Response settings";
        default: return v.field.mask?L"Unknown flags. Using native wind.":L"No reading. Using native wind.";
        }
    }
}
inline std::wstring wind_detail_line(const WindDisplay& v) {
    if((v.full==FullTarget::None || v.full==FullTarget::Storm) &&
       v.operational && !v.yielding && !v.transition && v.mode==Mode::Adaptive &&
       v.issue==WindIssue::None && v.notice==ProfileNotice::None && v.field.status==FieldStatus::Live &&
       (v.skyState==SkyState::None || v.skyState==SkyState::RainGust) && v.observedCover>=0 && v.observedCover<=100){
        const auto kind=v.field.kind;
        if(kind==Weather::Rain || kind==Weather::Snow || kind==Weather::Storm){
            const auto label=v.skyState==SkyState::RainGust?L"Rain gust":kind==Weather::Rain?L"Rain lift":kind==Weather::Snow?L"Snow lift":L"Native storm wind";
            return L"Cloud cover "+std::to_wstring(v.observedCover)+L"%  \u00b7  "+label;
        }
    }
    return wind_detail(v);
}
}
