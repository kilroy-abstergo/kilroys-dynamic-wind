#pragma once
#include <windows.h>
#include "atmosphere.hpp"
#include "hotkeys.hpp"
#include "hud_options.hpp"
#include <filesystem>
#include <fstream>
#include <atomic>
#include <cwchar>
namespace kilroy {
namespace fs=std::filesystem;
enum class Level {Trace,Debug,Info,Warning,Error,Critical};
inline constexpr const char* levels[]={"TRACE","DEBUG","INFO","WARNING","ERROR","CRITICAL"};
struct Settings {
    WindSettings wind;
    Bindings keys=default_bindings();
    PadBindings pads{};
    bool automatic=true, hud=true, welcome=true, keysOn=true, legacy=false;
    bool valid=true, bindingsOK=true;
    bool needsSmartDefault=false; // transient, never a user-facing switch
    Level level=Level::Info;
    HudOptions displayOptions{};
};
inline Settings recommended(){Settings c;c.wind.mode=Mode::Manual;c.wind.manual=.15f;c.wind.curve.cooperate=2;return c;}
// An explicit selection leaves Auto. Comparing against Vanilla must be reversible.
inline void select_mode(Settings& c,Mode next){
    if(next==Mode::Vanilla && c.wind.mode!=Mode::Vanilla)c.wind.resumeAuto=c.automatic;
    switch_mode(c.wind,next);
    c.automatic=false;
}
inline void compare_native(Settings& c,bool& providerSeen){
    if(c.wind.mode!=Mode::Vanilla){select_mode(c,Mode::Vanilla);return;}
    const bool restoreAuto=c.wind.resumeAuto;
    toggle_native(c.wind);
    c.automatic=restoreAuto;
    providerSeen=restoreAuto && c.wind.mode==Mode::Adaptive;
}
inline bool observe_weather(Settings& c,bool& providerSeen,Weather kind){
    if(!c.automatic || providerSeen || kind==Weather::Unknown)return false;
    providerSeen=true;c.wind.mode=Mode::Adaptive;return true;
}
inline std::wstring field(const fs::path& file,const wchar_t* section,const wchar_t* key,const wchar_t* fallback){
    wchar_t value[256]{};
    auto n=GetPrivateProfileStringW(section,key,fallback,value,256,file.c_str());
    return n>=255?L"<invalid>":value;
}
inline const wchar_t* binding_key(size_t i){
    static constexpr const wchar_t* names[]={L"Decrease",L"Increase",L"Reload",L"Toggle",L"Panel",L"Cycle",L"Defaults"};
    return names[i];
}
inline bool chord_equal(const Hotkey& a,const Hotkey& b){return a.key && a.key==b.key && a.modifiers==b.modifiers;}
enum class SaveIssue { None, Invalid, Io, Conflict };
struct SettingsRevision {
    bool exists=false;
    std::string bytes;
    bool operator==(const SettingsRevision& b) const{return exists==b.exists && bytes==b.bytes;}
};
namespace settings_io {
// A single snapshot is both the parser input and the optimistic save guard.
// The limit bounds memory even when an unrelated file is dropped on this path.
constexpr size_t maxBytes=1024*1024;
#ifdef _WIN32
struct LocalFile {
    HANDLE h=INVALID_HANDLE_VALUE;
    LocalFile()=default;
    LocalFile(const LocalFile&)=delete;
    LocalFile& operator=(const LocalFile&)=delete;
    void close(){if(h!=INVALID_HANDLE_VALUE){CloseHandle(h);h=INVALID_HANDLE_VALUE;}}
    ~LocalFile(){close();}
};
inline bool read_bytes(HANDLE file,std::string& bytes,size_t limit){
    LARGE_INTEGER size{};
    if(!GetFileSizeEx(file,&size) || size.QuadPart<0 || size.QuadPart>static_cast<LONGLONG>(limit))return false;
    bytes.resize(static_cast<size_t>(size.QuadPart));
    DWORD got=0;
    return ReadFile(file,bytes.data(),static_cast<DWORD>(bytes.size()),&got,nullptr) && got==bytes.size();
}
inline bool open_revision(const fs::path& file,SettingsRevision& out,LocalFile& guard,bool replacing,size_t limit=maxBytes){
    out={};
    // Do not allow an in-place writer while reading or during promotion. A
    // concurrent editor can still replace the name with a different file.
    guard.h=CreateFileW(file.c_str(),GENERIC_READ|(replacing?DELETE:0),
        FILE_SHARE_READ|(replacing?FILE_SHARE_DELETE:0),nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(guard.h==INVALID_HANDLE_VALUE)return GetLastError()==ERROR_FILE_NOT_FOUND;
    out.exists=true;
    return read_bytes(guard.h,out.bytes,limit);
}
// A replacement guard must share deletes for the final rename. An editor may
// have moved the guarded file aside during the read. Check the name after the
// byte comparison, immediately before promotion. Windows offers no atomic
// compare-and-rename against an unrelated process changing the name later.
inline SaveIssue check_target(const fs::path& path,const LocalFile& guard){
    BY_HANDLE_FILE_INFORMATION original{},current{};
    if(!GetFileInformationByHandle(guard.h,&original))return SaveIssue::Io;
    LocalFile named;
    named.h=CreateFileW(path.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                        nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(named.h==INVALID_HANDLE_VALUE){
        const auto error=GetLastError();
        return error==ERROR_FILE_NOT_FOUND || error==ERROR_PATH_NOT_FOUND?SaveIssue::Conflict:SaveIssue::Io;
    }
    if(!GetFileInformationByHandle(named.h,&current))return SaveIssue::Io;
    return original.dwVolumeSerialNumber==current.dwVolumeSerialNumber &&
           original.nFileIndexHigh==current.nFileIndexHigh && original.nFileIndexLow==current.nFileIndexLow?
           SaveIssue::None:SaveIssue::Conflict;
}
#endif
inline bool snapshot(const fs::path& file,SettingsRevision& out,size_t limit=maxBytes) {
#ifdef _WIN32
    LocalFile guard;
    return open_revision(file,out,guard,false,limit);
#else
    out={};
    if(!fs::exists(file))return true;
    std::ifstream in(file,std::ios::binary);
    if(!in || fs::file_size(file)>limit)return false;
    out.bytes.assign(std::istreambuf_iterator<char>(in),{});
    if(in.bad() || out.bytes.size()>limit)return false;
    out.exists=true;return true;
#endif
}
// Validate a companion's source after the potentially slow stage flush. On
// Windows hold the primary open without sharing writes or deletes until the
// companion is promoted. The primary is never locked for the flush itself.
struct SourceRevision {
    const fs::path& path;
    const SettingsRevision& expected;
#ifdef _WIN32
    LocalFile guard{};
#endif
    bool current(){
        SettingsRevision live;
#ifdef _WIN32
        return guard.h==INVALID_HANDLE_VALUE && open_revision(path,live,guard,false) && live==expected;
#else
        return snapshot(path,live) && live==expected;
#endif
    }
};
// Edit only owned values. Preserve comments, extra keys, line endings, BOM,
// and opaque bytes in ANSI/UTF-8 files. All managed values are ASCII.
class Profile {
    std::wstring data;
    bool wide=false;
    size_t offset=0;
    const wchar_t* eol=L"\r\n";
    static std::wstring_view trim(std::wstring_view s){
        while(!s.empty() && (s.front()==L' ' || s.front()==L'\t'))s.remove_prefix(1);
        while(!s.empty() && (s.back()==L' ' || s.back()==L'\t'))s.remove_suffix(1);
        return s;
    }
    static bool same(std::wstring_view a,const wchar_t* b){
        // Section and key names are ASCII. Ignore the host's current locale.
        const auto fold=[](wchar_t ch){return ch>=L'A' && ch<=L'Z'?ch+(L'a'-L'A'):ch;};
        if(a.size()!=std::wcslen(b))return false;
        for(size_t i=0;i<a.size();++i)if(fold(a[i])!=fold(b[i]))return false;
        return true;
    }
    // Index the small, fixed set of managed fields once. Names, positions and
    // work per edit stay bounded even in a file full of comments or extra keys.
    static constexpr size_t absent=std::wstring::npos;
    struct Slot {const wchar_t* key=nullptr;size_t pos=absent,length=0;};
    struct Section {
        const wchar_t* name;
        Slot keys[(ActionCount+1>14)?ActionCount+1:14]{};
        size_t insert=absent;
        Slot* find(std::wstring_view key){
            for(auto& s:keys)if(s.key && same(key,s.key))return &s;
            return nullptr;
        }
    };
    Section sections[7]{
        {L"Wind",{{L"Enabled"},{L"Multiplier"}}},
        {L"Atmosphere",{{L"Schema"},{L"Mode"},{L"Calm"},{L"Resume"},{L"ResumeAuto"}}},
        {L"Response",{{L"Cloud"},{L"Fog"},{L"Rain"},{L"Snow"},{L"Pace"},{L"Yield"},{L"SmartYield"},{L"FollowClouds"},{L"CloudGust"},{L"RainGust"},{L"Breeze"},{L"WindOnly"},{L"GustGuard"},{L"SmartDefaultApplied"}}},
        {L"Hotkeys",{{L"Enabled"}}},{L"Gamepad"},
        {L"HUD",{{L"Enabled"},{L"StartupBanner"},{L"Scale"},{L"PositionX"},{L"PositionY"},{L"Opacity"},{L"Quality"},{L"Precipitation"},{L"Lightning"},{L"Aura"},{L"Cinematic"},{L"Profile"}}},{L"Diagnostics",{{L"Level"}}}
    };
    Section* group(std::wstring_view name){
        for(auto& g:sections)if(same(name,g.name))return &g;
        return nullptr;
    }
    bool schemaUnambiguous=false;
    void index(){
        schemaUnambiguous=true;
        auto* atmosphere=group(L"Atmosphere");
        auto* schema=atmosphere->find(L"Schema");
        auto& keys=*group(L"Hotkeys");
        auto& pads=*group(L"Gamepad");
        for(size_t i=0;i<ActionCount;++i)keys.keys[i+1].key=pads.keys[i].key=binding_key(i);
        Section* active=nullptr;
        std::wstring_view all=data;
        for(size_t i=offset;i<all.size();){
            auto end=all.find_first_of(L"\r\n",i);
            auto line=trim(all.substr(i,end-i));
            i=end==all.npos?all.size():end+1;
            if(i<all.size() && all[end]==L'\r' && all[i]==L'\n')++i;
            if(line.empty() || line.front()==L';' || line.front()==L'#')continue;
            if(line.front()==L'['){
                const auto close=line.find(L']');
                if(close==line.npos){valid=schemaUnambiguous=false;break;}
                const auto suffix=trim(line.substr(close+1));
                if(!suffix.empty() && suffix.front()!=L';' && suffix.front()!=L'#'){valid=schemaUnambiguous=false;break;}
                active=group(trim(line.substr(1,close-1)));
                if(active && active->insert!=absent){
                    if(active==atmosphere)schemaUnambiguous=false;
                    valid=false;
                }
                if(active)active->insert=i;
                continue;
            }
            if(!active)continue;
            active->insert=i;
            const auto eq=line.find(L'=');
            if(eq==line.npos || eq==0){
                if(active==atmosphere && same(line,L"Schema"))schemaUnambiguous=false;
                valid=false;continue;
            }
            auto* slot=active->find(trim(line.substr(0,eq)));
            // Even after a damaged line, check for a later version marker.
            // Do not expose later user settings from an invalid profile.
            if(!slot || (!valid && slot!=schema))continue;
            if(slot->pos!=absent){
                if(slot==schema)schemaUnambiguous=false;
                valid=false;continue;
            }
            // Managed values never contain ';' or '#'. Only a separate note
            // after whitespace is a comment. Keep malformed tokens invalid.
            auto raw=line.substr(eq+1);
            const auto note=raw.find_first_of(L";#");
            if(note!=raw.npos && note && (raw[note-1]==L' ' || raw[note-1]==L'\t'))
                raw=raw.substr(0,note);
            auto value=trim(raw);
            // Insert a newly bound button before any comment separator.
            if(value.empty())value=raw.substr(0,0);
            if(value.size()>=2 && (value.front()==L'"' || value.front()==L'\'') && value.back()==value.front())
                value=value.substr(1,value.size()-2);
            slot->pos=static_cast<size_t>(value.data()-all.data());slot->length=value.size();
        }
    }
public:
    bool valid=true,hasSetting=false;
    bool compatible_recovery_schema(){
        if(!schemaUnambiguous)return false;
        const auto* slot=group(L"Atmosphere")->find(L"Schema");
        return slot->pos==absent || (slot->length==1 && data[slot->pos]==L'2');
    }
    explicit Profile(const std::string& bytes){
        wide=bytes.compare(0,2,"\xff\xfe")==0;
        data.reserve(wide?bytes.size()/2:bytes.size());
        if(wide){
            if(bytes.size()%2){valid=false;return;}
            for(size_t i=0;i<bytes.size();i+=2)data+=wchar_t((unsigned char)bytes[i]+256*(unsigned char)bytes[i+1]);
            offset=1;
        }else{
            for(unsigned char b:bytes)data+=wchar_t(b);
            if(bytes.compare(0,3,"\xef\xbb\xbf")==0)offset=3;
        }
        valid=data.find(L'\0')==data.npos && bytes.compare(0,2,"\xfe\xff")!=0;
        if(data.find(L"\r\n")==data.npos){
            if(data.find(L'\n')!=data.npos)eol=L"\n";
            else if(data.find(L'\r')!=data.npos)eol=L"\r";
        }
        if(valid)index();
    }
    std::wstring get(const wchar_t* section,const wchar_t* key,const wchar_t* fallback){
        auto* g=group(section);
        const auto* slot=g?g->find(key):nullptr;
        if(!slot){valid=false;return fallback;}
        if(slot->pos==absent)return fallback;
        if(!same(key,L"Schema") && !same(key,L"SmartDefaultApplied"))hasSetting=true;
        else if(!slot->length)valid=false;
        if(slot->length>=255)return L"<invalid>";
        return data.substr(slot->pos,slot->length);
    }
    bool put(const wchar_t* section,const wchar_t* key,const std::wstring& value){
        auto* g=group(section);
        auto* slot=g?g->find(key):nullptr;
        if(!valid || !slot)return false;
        const bool add=slot->pos==absent;
        if(!add && data.compare(slot->pos,slot->length,value)==0)return true;
        const auto at=add?(g->insert==absent?data.size():g->insert):slot->pos;
        const bool endLine=add && at>offset && data[at-1]!=L'\n' && data[at-1]!=L'\r';
        std::wstring prefix;
        if(add){
            if(endLine)prefix=eol;
            if(g->insert==absent)prefix+=std::wstring(L"[")+section+L"]"+eol;
            prefix+=std::wstring(key)+L"=";
        }
        const auto old=slot->length;
        const auto replacement=add?prefix+value+eol:value;
        data.replace(at,old,replacement);
        // An empty final field and its section's insertion point may coincide.
        // When appending a new section after an unterminated line, only the
        // added line ending belongs to the previous section.
        if(old!=replacement.size())for(auto& owner:sections){
            if(owner.insert!=absent && (owner.insert>at || (&owner==g && owner.insert==at)))
                owner.insert=owner.insert-old+replacement.size();
            else if(owner.insert==at && endLine)
                owner.insert+=std::wcslen(eol);
            for(auto& s:owner.keys)if(s.pos!=absent && s.pos>at)s.pos=s.pos-old+replacement.size();
        }
        if(g->insert==absent)g->insert=at+replacement.size();
        slot->pos=at+prefix.size();
        slot->length=value.size();
        return true;
    }
    std::string encode() const {
        std::string bytes;
        bytes.reserve(data.size()*(wide?2:1));
        for(wchar_t ch:data){bytes+=static_cast<char>(ch&255);if(wide)bytes+=static_cast<char>(ch>>8);}
        return bytes;
    }
};
} // namespace settings_io
inline Settings parse_settings(settings_io::Profile& ini){
    auto c=recommended();
    auto version=ini.get(L"Atmosphere",L"Schema",L"");
    c.legacy=version.empty();
    if((!c.legacy && version!=L"2") || (c.legacy && ini.get(L"Wind",L"Multiplier",L"").empty()))c.valid=false;
    const auto boolean=[&](const wchar_t* group,const wchar_t* key,bool fallback){
        auto s=ini.get(group,key,fallback?L"1":L"0");
        if(s!=L"0" && s!=L"1")c.valid=false;
        return s==L"1";
    };
    const auto factor=[&](const wchar_t* group,const wchar_t* key,const wchar_t* fallback,float& dest){
        const auto v=ini.get(group,key,fallback);
        std::string ascii;
        for(auto ch:v){if(ch>127){c.valid=false;return;}ascii+=static_cast<char>(ch);}
        if(!parse_factor(ascii.c_str(),dest))c.valid=false;
    };
    factor(L"Wind",L"Multiplier",c.legacy?L"0.10":L"0.15",c.wind.manual);
    factor(L"Atmosphere",L"Calm",L"0.15",c.wind.calm);
    auto percent=[&](const wchar_t* key,int& target,int maximum=100){
        auto v=ini.get(L"Response",key,std::to_wstring(target).c_str());
        if(v.empty()||v.size()>3||v.find_first_not_of(L"0123456789")!=std::wstring::npos){c.valid=false;return;}
        const auto value=std::stoi(v);
        if(value>maximum)c.valid=false;else target=value;
    };
    auto& curve=c.wind.curve;
    percent(L"Cloud",curve.cloud);percent(L"Fog",curve.fog);percent(L"Rain",curve.rain);percent(L"Snow",curve.snow);
    percent(L"Pace",curve.pace,2);
    // A pre-054 Yield=0 cannot distinguish an inherited default from a saved
    // choice. Adopt Smart once per profile. Never key this to the build number.
    const bool hasPolicy=ini.get(L"Response",L"Yield",L"-")!=L"-";
    const bool hasSmart=ini.get(L"Response",L"SmartYield",L"-")!=L"-";
    const bool applied=boolean(L"Response",L"SmartDefaultApplied",false);
    int allModes=0;
    percent(L"Yield",allModes,1);
    const bool smart=boolean(L"Response",L"SmartYield",!hasPolicy);
    c.needsSmartDefault=!applied && (hasPolicy || hasSmart);
    curve.cooperate=!applied?2:allModes?1:smart?2:0;
    percent(L"FollowClouds",curve.followClouds,1);
    percent(L"Breeze",curve.breeze);
    percent(L"CloudGust",curve.cloudGust);
    percent(L"RainGust",curve.rainGust);
    percent(L"WindOnly",curve.windOnly);percent(L"GustGuard",curve.gustGuard);
    for(const auto& key:hudKeys){
        auto& fieldValue=c.displayOptions.*key.member;
        const auto digits=ini.get(L"HUD",key.name,std::to_wstring(fieldValue).c_str());
        if(digits.empty() || digits.size()>3 || digits.find_first_not_of(L"0123456789")!=std::wstring::npos){
            c.valid=false;continue;
        }
        const int value=std::stoi(digits);
        if(value<key.low || value>key.high)c.valid=false;else fieldValue=value;
    }
    const auto mode=ini.get(L"Atmosphere",L"Mode",c.legacy?L"Manual":L"Auto");
    c.automatic=_wcsicmp(mode.c_str(),L"Auto")==0;
    if(!c.automatic && !parse_mode(mode,c.wind.mode))c.valid=false;
    if(!parse_mode(ini.get(L"Atmosphere",L"Resume",L"Manual"),c.wind.resume)||c.wind.resume==Mode::Vanilla)c.valid=false;
    // Validate even a dormant flag before
    // accepting an external edit so malformed or duplicate data is not lost.
    const bool resumeAuto=boolean(L"Atmosphere",L"ResumeAuto",false);
    if(c.wind.mode==Mode::Vanilla && !c.legacy){
        c.wind.resumeAuto=resumeAuto;
        if(c.wind.resumeAuto && c.wind.resume==Mode::Serenity)c.valid=false;
    }
    if(!boolean(L"Wind",L"Enabled",true))select_mode(c,Mode::Vanilla);
    c.hud=boolean(L"HUD",L"Enabled",true);c.welcome=boolean(L"HUD",L"StartupBanner",true);
    c.keysOn=boolean(L"Hotkeys",L"Enabled",true);
    auto level=ini.get(L"Diagnostics",L"Level",L"INFO");bool found=false;
    for(int i=0;i<6;++i){std::string n=levels[i];if(!_wcsicmp(level.c_str(),std::wstring(n.begin(),n.end()).c_str())){c.level=static_cast<Level>(i);found=true;}}
    if(!found)c.valid=false;
    for(size_t i=0;i<c.keys.size();++i){
        auto v=ini.get(L"Hotkeys",binding_key(i),c.keys[i].label.c_str());
        if(c.legacy && i==Toggle && !_wcsicmp(v.c_str(),L"F10"))v=L"Ctrl+F10";
        if(!parse_hotkey(v,c.keys[i]))c.bindingsOK=false;
        // Retire the saved factory shortcut as well as the default. Do not
        // rewrite the INI on load or discard intentional alternative chords.
        if(i==Reload && retired_reload(c.keys[i]))c.keys[i]={};
        const auto pad=ini.get(L"Gamepad",binding_key(i),L"");
        if(!normalize_pad(binding_text(pad),c.pads[i]))c.bindingsOK=false;
        for(size_t j=0;j<i;++j)
            if(!c.pads[i].empty() && c.pads[i]==c.pads[j])c.bindingsOK=false;
    }
    // Retire only an implicit new default when it collides with a legacy
    // choice. Keep explicit duplicates visible to the conflict guard even
    // when the last key would otherwise be silently overwritten on save.
    if(c.legacy)for(size_t i=Panel;i<c.keys.size();++i){
        if(!ini.get(L"Hotkeys",binding_key(i),L"").empty())continue;
        for(size_t j=0;j<c.keys.size();++j)
            if(i!=j && chord_equal(c.keys[i],c.keys[j])){c.keys[i]={};break;}
    }
    c.bindingsOK=c.bindingsOK&&unique_bindings(c.keys);
    // A schema line alone is indistinguishable from an interrupted first
    // write. Accept partial profiles with at least one actual setting.
    c.valid=c.valid && ini.valid && ini.hasSetting;
    return c;
}
inline Settings read_settings(const fs::path& file,SettingsRevision* revision=nullptr,SaveIssue* issue=nullptr){
    SettingsRevision next;
    if(!settings_io::snapshot(file,next)){
        if(issue)*issue=SaveIssue::Io;
        auto c=recommended();c.valid=c.bindingsOK=false;return c;
    }
    settings_io::Profile ini(next.bytes);
    auto c=next.exists?parse_settings(ini):recommended();
    if(issue)*issue=c.valid?SaveIssue::None:SaveIssue::Invalid;
    if(revision && c.valid)*revision=std::move(next);
    return c;
}
namespace settings_io {
#ifdef _WIN32
// Keep one exclusive file handle from CREATE_NEW through verification and
// rename. No other path can be substituted for the staging file at commit.
struct StagedProfile:LocalFile {
    const size_t limit;
    explicit StagedProfile(size_t capacity=maxBytes):limit(capacity){}
    bool promoted=false,dispositionSet=false;
    ~StagedProfile(){
        if(!promoted && h!=INVALID_HANDLE_VALUE){
            FILE_DISPOSITION_INFO remove{TRUE};
            SetFileInformationByHandle(h,FileDispositionInfo,&remove,sizeof(remove));
        }
    }
    bool write(const fs::path& tmp,const std::string& bytes){
        if(h!=INVALID_HANDLE_VALUE || bytes.size()>limit)return false;
        h=CreateFileW(tmp.c_str(),GENERIC_READ|GENERIC_WRITE|DELETE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(h==INVALID_HANDLE_VALUE)return false;
        // Let Windows remove this exclusive staging file if the process exits
        // mid-write. Clear the disposition before promoting the verified handle.
        FILE_DISPOSITION_INFO provisional{TRUE};
        dispositionSet=SetFileInformationByHandle(h,FileDispositionInfo,&provisional,sizeof(provisional))!=0;
        DWORD put=0;
        return WriteFile(h,bytes.data(),static_cast<DWORD>(bytes.size()),&put,nullptr) && put==bytes.size();
    }
    SaveIssue commit(const fs::path& path,const SettingsRevision& before,const std::string& expected,
                     SourceRevision* source=nullptr){
        if(promoted || h==INVALID_HANDLE_VALUE)return SaveIssue::Io;
        std::string verified;
        if(!FlushFileBuffers(h) || !SetFilePointerEx(h,{},nullptr,FILE_BEGIN) ||
           !read_bytes(h,verified,limit) || verified!=expected)return SaveIssue::Io;
        if(source && !source->current())return SaveIssue::Conflict;
        std::error_code ec;
        auto target=fs::absolute(path,ec);
        if(ec || target.native().size()>32767)return SaveIssue::Io;
        const auto bytes=static_cast<DWORD>(target.native().size()*sizeof(wchar_t));
        std::vector<unsigned char> buffer(sizeof(FILE_RENAME_INFO)+bytes);
        auto* rename=reinterpret_cast<FILE_RENAME_INFO*>(buffer.data());
        if(before.exists)rename->Flags=FILE_RENAME_FLAG_REPLACE_IF_EXISTS|FILE_RENAME_FLAG_POSIX_SEMANTICS;
        rename->FileNameLength=bytes;
        std::memcpy(rename->FileName,target.c_str(),bytes);
        SettingsRevision now;
        LocalFile guard;
        if(!open_revision(target,now,guard,true,limit))return SaveIssue::Io;
        if(!(now==before))return SaveIssue::Conflict;
        if(before.exists){
            const auto issue=check_target(target,guard);
            if(issue!=SaveIssue::None)return issue;
        }
        if(dispositionSet){
            FILE_DISPOSITION_INFO keep{FALSE};
            if(!SetFileInformationByHandle(h,FileDispositionInfo,&keep,sizeof(keep)))return SaveIssue::Io;
            dispositionSet=false;
        }
        const auto length=static_cast<DWORD>(buffer.size());
        if(!SetFileInformationByHandle(h,before.exists?FileRenameInfoEx:FileRenameInfo,rename,length)){
            const auto error=GetLastError();
            if(!before.exists && (error==ERROR_ALREADY_EXISTS || error==ERROR_FILE_EXISTS))return SaveIssue::Conflict;
            if(!before.exists || (error!=ERROR_INVALID_PARAMETER && error!=ERROR_NOT_SUPPORTED &&
               error!=ERROR_INVALID_FUNCTION))return SaveIssue::Io;
            // Older volumes may lack POSIX rename. Retain 021's last-check
            // semantics on these only, still renaming the verified handle.
            guard.close();
            if(!snapshot(target,now,limit))return SaveIssue::Io;
            if(!(now==before))return SaveIssue::Conflict;
            rename->Flags=FILE_RENAME_FLAG_REPLACE_IF_EXISTS;
            if(!SetFileInformationByHandle(h,FileRenameInfo,rename,length))return SaveIssue::Io;
        }
        promoted=true;return SaveIssue::None;
    }
};
#else
inline bool write_new(const fs::path& tmp,const std::string& bytes){
    if(fs::exists(tmp))return false;
    std::ofstream out(tmp,std::ios::binary);
    if(!out)return false;
    out<<bytes;out.close();if(out)return true;
    DeleteFileW(tmp.c_str());return false;
}
#endif
inline SaveIssue replace_file(const fs::path& path,const fs::path& tmp,const SettingsRevision& before,const std::string& bytes,
                              size_t limit=maxBytes,SourceRevision* source=nullptr){
#ifdef _WIN32
    StagedProfile staging(limit);
    if(!staging.write(tmp,bytes))return SaveIssue::Io;
    return staging.commit(path,before,bytes,source);
#else
    // Portable fixture path for the Linux-only test shim.
    if(bytes.size()>limit || !write_new(tmp,bytes))return SaveIssue::Io;
    SettingsRevision staged,now;
    SaveIssue result=SaveIssue::Io;
    if(snapshot(tmp,staged,limit) && staged.exists && staged.bytes==bytes && snapshot(path,now,limit)){
        if(!(now==before) || (source && !source->current()))result=SaveIssue::Conflict;
        else if(MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH|(before.exists?MOVEFILE_REPLACE_EXISTING:0)))return SaveIssue::None;
    }
    DeleteFileW(tmp.c_str());return result;
#endif
}
inline bool matches(const Settings& c,const Settings& saved){
    const auto& a=c.wind;const auto& b=saved.wind;
    return saved.valid && saved.bindingsOK && !saved.legacy && saved.automatic==c.automatic && saved.displayOptions==c.displayOptions &&
        (c.automatic || a.mode==b.mode) && a.manual==b.manual && a.calm==b.calm && a.resume==b.resume &&
        (a.mode!=Mode::Vanilla || a.resumeAuto==b.resumeAuto) && c.keys==saved.keys && c.pads==saved.pads &&
        a.curve.cloud==b.curve.cloud && a.curve.fog==b.curve.fog && a.curve.rain==b.curve.rain &&
        a.curve.snow==b.curve.snow && a.curve.pace==b.curve.pace && a.curve.cooperate==b.curve.cooperate &&
           a.curve.followClouds==b.curve.followClouds && a.curve.cloudGust==b.curve.cloudGust &&
           a.curve.rainGust==b.curve.rainGust && a.curve.breeze==b.curve.breeze &&
           a.curve.windOnly==b.curve.windOnly && a.curve.gustGuard==b.curve.gustGuard;
}
} // namespace settings_io
// The passive upgrade may only patch the policy. No normalisation of other
// settings, new sections, default bindings, or changes to schema or game mode.
inline SaveIssue persist_smart_default(const fs::path& path,SettingsRevision& before){
    if(!before.exists)return SaveIssue::Conflict;
    settings_io::Profile ini(before.bytes);
    const auto source=parse_settings(ini);
    if(!source.valid || !source.bindingsOK || !source.needsSmartDefault)return SaveIssue::Invalid;
    if(!ini.put(L"Response",L"Yield",L"0") || !ini.put(L"Response",L"SmartYield",L"1") ||
       !ini.put(L"Response",L"SmartDefaultApplied",L"1"))return SaveIssue::Invalid;
    SettingsRevision next{true,ini.encode()};
    if(next.bytes.size()>settings_io::maxBytes)return SaveIssue::Invalid;
    settings_io::Profile verify(next.bytes);
    auto parsed=parse_settings(verify);
    if(parsed.legacy!=source.legacy || parsed.needsSmartDefault || parsed.wind.curve.cooperate!=2 ||
       parsed.hud!=source.hud || parsed.welcome!=source.welcome || parsed.keysOn!=source.keysOn ||
       parsed.level!=source.level)return SaveIssue::Invalid;
    parsed.legacy=false; // compare values only, the schema was checked above
    if(!settings_io::matches(source,parsed))return SaveIssue::Invalid;
    static std::atomic<unsigned long> seq{0};
    const fs::path tmp=path.wstring()+L".smart."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(++seq)+L".tmp";
    const auto result=settings_io::replace_file(path,tmp,before,next.bytes);
    if(result==SaveIssue::None)before=std::move(next);
    return result;
}
inline bool persist_settings(const fs::path& path,const Settings& c,SettingsRevision* revision=nullptr,SaveIssue* issue=nullptr){
    const auto fail=[&](SaveIssue error){if(issue)*issue=error;return false;};
    if(!valid_hud(c.displayOptions) || !c.valid || !c.bindingsOK || !valid_factor(c.wind.manual) || !valid_factor(c.wind.calm))return fail(SaveIssue::Invalid);
    SettingsRevision before;
    if(!settings_io::snapshot(path,before))return fail(SaveIssue::Io);
    if(revision && !(before==*revision))return fail(SaveIssue::Conflict);
    settings_io::Profile ini(before.bytes);
    const auto original=before.exists?parse_settings(ini):recommended();
    if(!original.valid)return fail(SaveIssue::Invalid);
    const auto put=[&](const wchar_t* group,const wchar_t* key,const std::wstring& value){return ini.put(group,key,value);};
    const auto number=[](float f){
        char buf[32];auto result=std::to_chars(buf,buf+sizeof(buf),f);
        return std::wstring(buf,result.ptr);
    };
    const auto wide=[](const char* s){return std::wstring(s,s+strlen(s));};
    // 034 and P09 templates omit this optional flag. Preserve the omission
    // on ordinary saves, even at the byte limit. Always clear a stored one.
    const bool resumeAuto=c.wind.mode==Mode::Vanilla && c.wind.resumeAuto;
    const bool needResumeAuto=resumeAuto || !before.exists || original.legacy ||
        ini.get(L"Atmosphere",L"ResumeAuto",L"0")!=L"0";
    bool ok=put(L"Wind",L"Multiplier",number(c.wind.manual)) && put(L"Wind",L"Enabled",c.wind.mode==Mode::Vanilla?L"0":L"1") &&
        put(L"Atmosphere",L"Schema",L"2") && put(L"Atmosphere",L"Mode",c.automatic?L"Auto":wide(mode_name(c.wind.mode))) &&
        put(L"Atmosphere",L"Calm",number(c.wind.calm)) && put(L"Atmosphere",L"Resume",wide(mode_name(c.wind.resume))) &&
        (!needResumeAuto || put(L"Atmosphere",L"ResumeAuto",resumeAuto?L"1":L"0"));
    const auto& curve=c.wind.curve;
    auto saveResponse=[&](const wchar_t* key,int value){return put(L"Response",key,std::to_wstring(value));};
    // Existing profiles may already be exactly at the byte limit. Do not
    // expand them just to spell out an absent, disabled opt-in. Real edits
    // (including turning an existing nonzero value off) still round-trip.
    const auto optionalResponse=[&](const wchar_t* key,int value){
        if(before.exists && value==0 && ini.get(L"Response",key,L"0")==L"0")return true;
        return saveResponse(key,value);
    };
    ok=ok && saveResponse(L"Cloud",curve.cloud) && saveResponse(L"Fog",curve.fog) && saveResponse(L"Rain",curve.rain)
        && saveResponse(L"Snow",curve.snow) && saveResponse(L"Pace",curve.pace) && saveResponse(L"Yield",curve.cooperate==1)
        && saveResponse(L"SmartYield",curve.cooperate==2) && saveResponse(L"SmartDefaultApplied",1)
       && optionalResponse(L"FollowClouds",curve.followClouds) && optionalResponse(L"CloudGust",curve.cloudGust)
       && optionalResponse(L"RainGust",curve.rainGust) && optionalResponse(L"Breeze",curve.breeze)
       && optionalResponse(L"GustGuard",curve.gustGuard)
       && ((before.exists && curve.windOnly==100 && ini.get(L"Response",L"WindOnly",L"100")==L"100") ||
           saveResponse(L"WindOnly",curve.windOnly));
    // Preserve missing defaults and numeric spelling on unrelated saves.
    // A profile exactly at the byte cap must not grow just by being read.
    for(const auto& key:hudKeys){
        const int value=c.displayOptions.*key.member;
        if(original.displayOptions.*key.member!=value)ok=ok && put(L"HUD",key.name,std::to_wstring(value));
    }
    for(size_t i=0;ok&&i<c.keys.size();++i)ok=put(L"Hotkeys",binding_key(i),c.keys[i].label);
    for(size_t i=0;ok&&i<c.pads.size();++i){
        const auto value=wide(c.pads[i].c_str());
        if(ini.get(L"Gamepad",binding_key(i),L"")!=value)
            ok=put(L"Gamepad",binding_key(i),value);
    }
    if(!ok)return fail(SaveIssue::Invalid);
    SettingsRevision next{true,ini.encode()};
    if(next.bytes.size()>settings_io::maxBytes)return fail(SaveIssue::Invalid);
    // Validate the serialized bytes independently of the edited positions.
    settings_io::Profile check(next.bytes);
    if(!settings_io::matches(c,parse_settings(check)))return fail(SaveIssue::Invalid);
    if(before==next){
        // A cancelled adjustment needs no replacement rights. Retain the
        // second revision check even when the final bytes are unchanged.
        SettingsRevision current;
        if(!settings_io::snapshot(path,current))return fail(SaveIssue::Io);
        if(!(current==before))return fail(SaveIssue::Conflict);
        if(issue)*issue=SaveIssue::None;
        return true;
    }
    static std::atomic<unsigned long> sequence{0};
    const fs::path tmp=path.wstring()+L"."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(++sequence)+L".tmp";
    const auto result=settings_io::replace_file(path,tmp,before,next.bytes);
    if(result!=SaveIssue::None)return fail(result);
    if(revision)*revision=std::move(next);
    if(issue)*issue=SaveIssue::None;
    return true;
}
}
