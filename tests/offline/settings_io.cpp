// Isolated Windows settings regression tests. All writes stay under one new temporary directory.
#include "profile_recovery.hpp"
#include <iostream>
#include <stdexcept>
using namespace kilroy;
static unsigned checks;
static void require(bool condition,const char* why){
    if(!condition)throw std::runtime_error(why);
    ++checks;
}
static std::string read_bytes(const fs::path& path){
    std::ifstream in(path,std::ios::binary);return {std::istreambuf_iterator<char>(in),{}};
}
static void write_bytes(const fs::path& path,const std::string& bytes){
    std::ofstream out(path,std::ios::binary|std::ios::trunc);
    out<<bytes;out.close();require(out.good(),"fixture write");
}
int main() try{
    const auto dir=fs::temp_directory_path()/(L"Wind-io-\u96ea-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    require(fs::create_directory(dir),"fresh fixture");
    const auto path=dir/L"Wind [profile].ini";
    SettingsRevision rev;SaveIssue issue{};
    auto read=[&]{return read_settings(path,&rev,&issue);};
    auto c=read();
    require(c.valid && !rev.exists && issue==SaveIssue::None && !fs::exists(path),"missing profile defaults");
    auto save=[&]{return persist_settings(path,c,&rev,&issue);};
    require(c.wind.curve.cooperate==2,"new profiles use Smart");
    const auto overridePath=dir/L"controller.ini";
    for(int setting:{0,1,2}){
        const std::string legacy="[Atmosphere]\nSchema=2\n[Response]\nYield="+std::to_string(setting==1)+"\n";
        write_bytes(overridePath,legacy);
        SettingsRevision old{};auto profile=read_settings(overridePath,&old);
        require(profile.valid && profile.wind.curve.cooperate==2 && profile.needsSmartDefault,"upgrade starts Smart");
        for(int policy:{setting,2,1,0}){
            profile.wind.curve.cooperate=policy;
            require(persist_settings(overridePath,profile,&old),"save handoff");
            profile=read_settings(overridePath,&old);
            require(profile.valid && profile.wind.curve.cooperate==policy && read_bytes(overridePath).find("Yield=2")==std::string::npos,"rollback compatible");
        }
    }
    write_bytes(overridePath,"[Atmosphere]\nSchema=2\n[Response]\nSmartYield=3\n");
    require(!read_settings(overridePath).valid,"invalid Smart option");
    for(const auto* damaged:{"SmartDefaultApplied=3","SmartDefaultApplied=1\nsmartdefaultapplied=0",
                             "SmartDefaultApplied=0\nYield=bad","SmartDefaultApplied=1\nSmartYield=3"}){
        const auto input=std::string("[Atmosphere]\nSchema=2\nMode=Auto\n[Response]\n")+damaged+"\n";
        write_bytes(overridePath,input);
        SettingsRevision revBad{true,input};
        require(!read_settings(overridePath).valid &&
                persist_smart_default(overridePath,revBad)==SaveIssue::Invalid &&
                read_bytes(overridePath)==input,"malformed upgrade data is never rewritten");
    }
    for(const auto* policy:{"Yield=1","Yield=0","Yield=0\nSmartYield=0","Yield=0\nSmartYield=1","SmartYield=0"}){
        const auto plain=std::string("[Wind]\nMultiplier=0.37\n[Response]\n")+policy;
        write_bytes(overridePath,plain);
        SettingsRevision old{};
        auto legacy=read_settings(overridePath,&old);
        require(legacy.valid && legacy.legacy && legacy.needsSmartDefault && legacy.wind.curve.cooperate==2 &&
            persist_smart_default(overridePath,old)==SaveIssue::None,"unversioned Smart migration");
        auto after=read_settings(overridePath);
        require(after.valid && after.legacy && after.wind.manual==.37f && !after.needsSmartDefault &&
            after.wind.curve.cooperate==2 && read_bytes(overridePath).find("Schema=")==std::string::npos,
            "unversioned profile retains mode and structure");
    }
    {
        const std::string exact="[Atmosphere]\nSchema=2\nMode=Adaptive\n[Response]\nYield=1\nSmartYield=0\n;";
        const auto input=exact+std::string(settings_io::maxBytes-exact.size(),'x');
        write_bytes(overridePath,input);
        SettingsRevision revFull{};
        require(read_settings(overridePath,&revFull).wind.curve.cooperate==2 &&
                persist_smart_default(overridePath,revFull)==SaveIssue::Invalid &&
                read_bytes(overridePath)==input,"capacity guard never truncates a full profile");
    }
    fs::remove(overridePath);
    const std::string original="\xef\xbb\xbf[Atmosphere]\nSchema=2\nMode=Manual\nCalm = '0.146'\n"
        "[Wind]\n  MULTIPLIER = \"0.2345\"  \n; player note\nExtra = \xe9\x9b\xaa!\n[Hotkeys]\nPanel=HOME\n"
        "[HUD]\nEnabled=0\n[Unrelated]\nKey=keep\nKey=also keep";
    write_bytes(path,original);
    require(!save() && issue==SaveIssue::Conflict && !rev.exists && read_bytes(path)==original,"new external profile");
    c=read();
    require(c.valid && c.bindingsOK && !c.hud && c.keys[Panel].key==VK_HOME &&
            c.wind.calm==.146f && c.wind.manual==.2345f && rev.bytes==original,"UTF-8 BOM and quoted values");
    c.wind.curve.rain=77;
    require(save() && issue==SaveIssue::None && rev.exists && rev.bytes==read_bytes(path),"revision after save");
    require(rev.bytes.find("; player note\nExtra = \xe9\x9b\xaa!\n")!=std::string::npos &&
            rev.bytes.find("[Unrelated]\nKey=keep\nKey=also keep")!=std::string::npos &&
            rev.bytes.find("  MULTIPLIER = \"0.2345\"  \n")!=std::string::npos &&
            rev.bytes.substr(0,3)==original.substr(0,3),"comments, extra objects and encoding");
    c=read();
    require(c.valid && !c.hud && c.wind.curve.rain==77 && c.wind.calm==.146f && c.wind.manual==.2345f,"fractional strengths survive");
    const auto last=rev;
    c.wind.manual=.35f;
    HANDLE lock=CreateFileW(path.c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,0,nullptr);
    require(lock!=INVALID_HANDLE_VALUE,"exclusive lock");
    auto failed=read();
    require(!failed.valid && !failed.bindingsOK && issue==SaveIssue::Io && rev==last,"read error preserves revision");
    require(!save() && issue==SaveIssue::Io && rev==last,"locked save postponed");
    CloseHandle(lock);
    require(read_bytes(path)==last.bytes,"locked destination intact");
    const auto edited=last.bytes+"\n; external note\n";
    write_bytes(path,edited);
    require(!save() && issue==SaveIssue::Conflict && rev==last && read_bytes(path)==edited,"edit between retries");
    c=read();c.wind.manual=.35f;
    require(save() && rev.bytes.find("; external note")!=std::string::npos && read_settings(path).wind.manual==.35f,
            "deliberate reload then save");
    const auto baseline=rev;
    for(const auto& broken:std::vector<std::string>{"","[Atmosphere]\nSchema=3\n","[Wind]\nMultiplier=abc\n",
            "[Atmosphere]\nSchema=2\n","[Atmosphere]\nSchema=2\nOther=1\n",
            "[Atmosphere]\nSchema=\n[Wind]\nMultiplier=0.5\n",
            "[Atmosphere]\nSchema=2\nMode=Manual\nResumeAuto=bad\n",
            "[Wind]oops\nMultiplier=0.5\n","[Wind]\nMultiplier=0.5\nMul",
            "[Wind]\nMultiplier=0.5\n=oops\n","[Wind]\nMultiplier=0.5\n[wind]\n",
            "[Wind]\nMultiplier=0.5bad ; malformed\n","[Wind]\nMultiplier='0.5 ; missing quote\n",
            "[Wind]\nMultiplier=0.5\nMultiplier=0.8\n",original+std::string(1,'\0'),"\xff\xfe\x01"}){
        write_bytes(path,broken);
        require(!read().valid && issue==SaveIssue::Invalid && rev==baseline,"reject damaged profile");
        require(!save() && issue==SaveIssue::Conflict && read_bytes(path)==broken,"prior view cannot replace changed file");
        require(!persist_settings(path,c) && read_bytes(path)==broken,"reject unguarded overwrite of damaged profile");
    }
    fs::remove(path);
    require(!save() && issue==SaveIssue::Conflict && !fs::exists(path),"external deletion");
    c=read();
    require(save() && read_settings(path).valid,"fresh create");
    write_bytes(path,"[Atmosphere]\nSchema=2\n[Wind]\nMultiplier=0.10\n[Hotkeys]\nPanel=F7\n");
    c=read();
    require(c.valid && !c.bindingsOK && !save() && issue==SaveIssue::Invalid,"invalid shortcuts protected");
    c.keys=default_bindings();c.bindingsOK=true;
    require(save() && read_settings(path).bindingsOK,"shortcut repair");
    c.wind.manual=.45f;
    const auto copy=rev;
    lock=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    require(lock!=INVALID_HANDLE_VALUE,"replacement lock");
    require(!save() && issue==SaveIssue::Io && rev==copy,"failed replacement");
    CloseHandle(lock);
    require(read_bytes(path)==copy.bytes && save() && read_settings(path).wind.manual==.45f,"replacement retry");
    write_bytes(path,"[Atmosphere] ; keep\rSchema=2  # format\rMode='Manual' ; choice\r"
                     "[Wind]\rMultiplier = \"0.025\"  ; low\r[Gamepad]\rPanel=  # unbound\r");
    c=read();
    require(c.valid && c.bindingsOK && !c.automatic && c.wind.manual==.025f,"commented partial profile");
    c.wind.manual=.125f;c.pads[Panel]="Back,A";
    require(save() && rev.bytes.find("Multiplier = \"0.125\"  ; low\r")!=std::string::npos &&
            rev.bytes.find("Panel=Back,A  # unbound\r")!=std::string::npos &&
            rev.bytes.find('\n')==std::string::npos,"preserve inline notes, empty bindings and CR endings");
    c=read();
    require(c.valid && c.bindingsOK && c.wind.manual==.125f && c.pads[Panel]=="Back,A","annotated values reload");
    const auto tmp=dir/L"guard.tmp";
    const auto next=rev.bytes+"; proposed\r";
    write_bytes(tmp,"unrelated temporary file");
    require(settings_io::replace_file(path,tmp,rev,next)==SaveIssue::Io &&
            read_bytes(tmp)=="unrelated temporary file" && read_bytes(path)==rev.bytes,"staging collision preserved");
    fs::remove(tmp);
    {
        settings_io::StagedProfile stage;
        require(stage.write(tmp,next),"stage without promotion");
        require(!DeleteFileW(tmp.c_str()),"staged path cannot be replaced");
        require(stage.commit(path,rev,next+"x")==SaveIssue::Io,"verification mismatch");
    }
    require(!fs::exists(tmp) && read_bytes(path)==rev.bytes,"failed verification cleans only staging");
    const auto outside=rev.bytes+"; external\r";
    {
        settings_io::StagedProfile stage;
        require(stage.write(tmp,next),"stage prior to conflict");
        write_bytes(path,outside);
        require(stage.commit(path,rev,next)==SaveIssue::Conflict,"changed during staging");
    }
    require(!fs::exists(tmp) && read_bytes(path)==outside,"external edit survives final revision check");
    write_bytes(path,rev.bytes);
    {
        settings_io::LocalFile guard;SettingsRevision active;
        require(settings_io::open_revision(path,active,guard,true) && active==rev,"replacement guard");
        settings_io::LocalFile writer;
        writer.h=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                            nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        require(writer.h==INVALID_HANDLE_VALUE && GetLastError()==ERROR_SHARING_VIOLATION,"in-place edit blocked");
        require(settings_io::check_target(path,guard)==SaveIssue::None,"guard still covers the named profile");
        // Simulate an editor saving via a rename after the last profile read.
        // The bytes already read still match even when the name no longer does.
        const auto backup=dir/L"editor-backup.ini",incoming=dir/L"editor-new.ini";
        write_bytes(incoming,outside);
        require(MoveFileW(path.c_str(),backup.c_str())!=0,"editor renames the guarded file");
        require(active==rev && settings_io::check_target(path,guard)==SaveIssue::Conflict,
                "disappeared name conflicts after the final read");
        require(MoveFileW(incoming.c_str(),path.c_str())!=0,"editor promotes its own profile");
        require(active==rev && settings_io::check_target(path,guard)==SaveIssue::Conflict &&
                read_bytes(path)==outside,"do not overwrite replacement with a stale guard");
        guard.close();
        require(fs::remove(path) && MoveFileW(backup.c_str(),path.c_str())!=0,"restore original fixture");
    }
    require(SetFileAttributesW(path.c_str(),FILE_ATTRIBUTE_READONLY)!=0,"mark profile read only");
    require(save() && issue==SaveIssue::None && read_bytes(path)==rev.bytes,"unchanged settings need no write access");
    c.wind.manual=.375f;
    const bool protectedFile=!save() && issue==SaveIssue::Io && read_bytes(path)==rev.bytes;
    require(SetFileAttributesW(path.c_str(),FILE_ATTRIBUTE_NORMAL)!=0 && protectedFile,"read-only file survives save");
    c.wind.manual=.25f;
    require(save() && issue==SaveIssue::None,"retry after restoring write access");
    c=read();
    const auto stable=rev;
    lock=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    require(lock!=INVALID_HANDLE_VALUE,"reader blocks replacement");
    for(unsigned i=0;i<32;++i){
        adjust(c.wind,1);
        adjust(c.wind,-1);
        require(save() && issue==SaveIssue::None && rev==stable,"cancelled adjustment needs no replacement");
    }
    CloseHandle(lock);
    write_bytes(path,outside);
    require(!save() && issue==SaveIssue::Conflict && rev==stable && read_bytes(path)==outside,
            "no-op still detects a competing edit");
    std::string filler;
    for(int i=0;i<60000;++i)filler+=";\r\nx=abc\r\n";
    write_bytes(path,"[Wind]\r\nMultiplier=.2\r\n"+filler+"[Gamepad]\r\nPanel=");
    c=read();
    require(c.valid && c.bindingsOK && c.legacy && c.wind.manual==.2f,"many comments and unrelated keys");
    c.pads[Less]="X";c.pads[Panel]="Back,Y";c.pads[Defaults]="RightTrigger";
    require(save() && rev.bytes.find(filler)!=std::string::npos &&
            rev.bytes.find("Defaults=RightTrigger\r\n[Atmosphere]")!=std::string::npos,
            "retain unrelated lines and only terminate the last line once during migration");
    c=read();
    require(c.valid && c.bindingsOK && !c.legacy && c.pads[Less]=="X" && c.pads[Panel]=="Back,Y" &&
            c.pads[Defaults]=="RightTrigger","empty last value and inserted bindings stay distinct");
    write_bytes(path,"[gamePAD]\nPanel=Back,A ; keep\n[Wind]\nMultiplier=0.1\n[Unrelated]\nExtra=unchanged");
    c=read();
    for(unsigned i=0;i<24;++i){
        c.wind.manual=i%2?.123456f:1.0f;
        c.pads[Panel]=i%2?"Back,A":"";
        c.pads[Toggle]=i%3?"RightTrigger":"LeftShoulder,B";
        require(save() && rev.bytes.find(" ; keep\n")!=std::string::npos &&
                rev.bytes.find("Extra=unchanged")!=std::string::npos &&
                settings_io::matches(c,read_settings(path)),"alternating long and empty values round trip");
    }
    const auto limit=rev.bytes+";"+std::string(settings_io::maxBytes-rev.bytes.size()-1,'x');
    write_bytes(path,limit);
    require(read().valid && rev.bytes==limit,"maximum size accepted");
    const auto companion=recovery::file(path);
    const auto wrapped=recovery::header(limit)+limit;
    require(wrapped.size()==recovery::maxCopy && recovery::checkpoint(path,rev) &&
            read_bytes(companion)==wrapped,"maximum payload keeps a full recovery copy");
    require(recovery::checkpoint(path,rev),"unchanged maximum companion verified");
    SettingsRevision ordinary;
    require(!settings_io::snapshot(companion,ordinary),"header allowance confined to recovery");
    Settings recovered;
    write_bytes(path,"[Wind]\nMultiplier=NaN\n");
    require(recovery::available(path,recovered) && settings_io::matches(c,recovered),
            "maximum recovery copy loads after primary corruption");
    require(!recovery::checkpoint(path,rev) && read_bytes(companion)==wrapped,
            "identical companion never confirms a stale primary");
    require(fs::remove(path) && !recovery::checkpoint(path,rev) && !recovery::available(path,recovered),
            "identical companion never confirms a missing primary");
    write_bytes(path,limit);
    lock=CreateFileW(path.c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,0,nullptr);
    require(lock!=INVALID_HANDLE_VALUE && !recovery::checkpoint(path,rev),"locked primary cannot confirm companion");
    CloseHandle(lock);
    const auto smaller=limit.substr(0,limit.size()-100);
    write_bytes(path,smaller);
    require(recovery::checkpoint(path,{true,smaller}) && read_bytes(companion)==recovery::header(smaller)+smaller,
            "maximum companion replaces cleanly with a smaller one");
    const auto oversized=recovery::header(limit+"x")+limit+"x";
    write_bytes(companion,oversized);
    require(!recovery::decode({true,oversized},recovered) && !recovery::checkpoint(path,{true,smaller}) &&
            read_bytes(companion)==oversized,"oversized checksummed companion rejected and preserved");
    require(fs::remove(companion),"fixture companion cleanup");
    write_bytes(path,limit+"x");
    require(!read().valid && issue==SaveIssue::Io && rev.bytes==limit && !save() &&
            read_bytes(path)==limit+"x","oversized profile never replaced");
    fs::remove(path);
    require(fs::is_empty(dir) && fs::remove(dir),"no stale temporary files");
    std::cout<<"PASS "<<checks<<" profile IO checks including guarded staging, unchanged saves, partial and large profiles\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<" check "<<checks<<"\n";return 1;}
