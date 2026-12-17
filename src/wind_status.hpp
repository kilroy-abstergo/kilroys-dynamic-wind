#pragma once
namespace kilroy {
enum class WindIssue { None, Missing, Version, Interface, Database, Conflict, Filter, Settings, Health, Stalled, Disabled };
inline const char* issue_name(WindIssue issue){
    switch(issue){
    case WindIssue::None:return "none";
    case WindIssue::Missing:return "cdal_missing_or_unloadable";
    case WindIssue::Version:return "cdal_version";
    case WindIssue::Interface:return "cdal_api_or_exports";
    case WindIssue::Database:return "cdal_database_or_ids";
    case WindIssue::Conflict:return "wind_conflict";
    case WindIssue::Settings:return "invalid_settings";
    case WindIssue::Stalled:return "wind_calls_idle";
    case WindIssue::Health:return "invalid_samples";
    case WindIssue::Disabled:return "menu_disabled";
    default:return "wind_filter";
    }
}
inline const wchar_t* issue_hint(WindIssue issue){
    switch(issue){
    case WindIssue::Missing:return L"Check cdal.dll beside the ASI";
    case WindIssue::Version:return L"Check CDAL runtime metadata";
    case WindIssue::Interface:return L"Check CDAL files and API 10+";
    case WindIssue::Database:return L"Close game. Run CDAL/Update CDAL.cmd";
    case WindIssue::Conflict:return L"Check for another wind mod";
    case WindIssue::Settings:return L"Check KilroyDynamicWind.ini";
    case WindIssue::Stalled:return L"No new readings for 12 seconds.";
    case WindIssue::Health:return L"Waiting for valid wind samples";
    case WindIssue::Disabled:return L"Enable wind in Crimson Mod Menu";
    default:return L"Check KilroyDynamicWind-report.txt";
    }
}
}
