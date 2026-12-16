// Abrupt exit in a dedicated test child. No gameplay, no host APIs, no
// process termination by the parent. This tests process loss, not power loss.
#include <windows.h>
#include <iostream>
#include <string_view>
#include <stdexcept>
namespace cuts {
enum Stage { None, Opened, Half, Written, Flushed, BeforeRename, Promoted };
static int stage=None;
static HANDLE staged=INVALID_HANDLE_VALUE;
static void (*afterFlush)()=nullptr;
static void stop(int here){if(stage==here)ExitProcess(100u+unsigned(here));}
static BOOL WINAPI write(HANDLE file,LPCVOID data,DWORD bytes,LPDWORD count,LPOVERLAPPED ov){
    // Identify the new test payload, not any saved copy of the previous INI.
    if(stage && std::string_view(static_cast<const char*>(data),bytes).find("0.73")!=std::string_view::npos){
        staged=file;stop(Opened);
        if(stage==Half){
            if(WriteFile(file,data,bytes/2,count,ov) && *count==bytes/2)stop(Half);
            return FALSE;
        }
    }
    const BOOL ok=WriteFile(file,data,bytes,count,ov);
    if(ok && file==staged && *count==bytes)stop(Written);
    return ok;
}
static BOOL WINAPI flush(HANDLE file){
    const BOOL ok=FlushFileBuffers(file);
    if(ok && afterFlush){
        const auto edit=afterFlush;
        afterFlush=nullptr;
        edit();
    }
    if(ok && file==staged)stop(Flushed);
    return ok;
}
static BOOL WINAPI set_info(HANDLE file,FILE_INFO_BY_HANDLE_CLASS kind,LPVOID data,DWORD size){
    const bool rename=file==staged && (kind==FileRenameInfo || kind==FileRenameInfoEx);
    if(rename)stop(BeforeRename);
    const BOOL ok=SetFileInformationByHandle(file,kind,data,size);
    if(rename && ok)stop(Promoted);
    return ok;
}
}
#define WriteFile cuts::write
#define FlushFileBuffers cuts::flush
#define SetFileInformationByHandle cuts::set_info
#include "profile_recovery.hpp"
#undef WriteFile
#undef FlushFileBuffers
#undef SetFileInformationByHandle

using namespace kilroy;
static void check(bool value,const char* text){if(!value)throw std::runtime_error(text);}
static const wchar_t* leaf=L"KilroyDynamicWind.ini";
static fs::path edited;
static void change_primary(){
    std::ofstream out(edited,std::ios::binary|std::ios::trunc);
    out<<"[Wind]\nMultiplier=.84\n";
    out.close();
    check(out.good(),"external edit during companion flush");
}
static const char* original="[Wind]\r\nMultiplier=.31\r\n; preserved\r\n[Other]\r\nExtra=untouched\r\n";
static void save(const fs::path& path,float value){
    SettingsRevision before;
    auto cfg=read_settings(path,&before);
    check(cfg.valid && cfg.bindingsOK,"fixture read");
    select_mode(cfg,Mode::Manual);
    cfg.wind.manual=value;
    check(persist_settings(path,cfg,&before),"fixture save");
}
static void child(const fs::path& folder,int stage,bool backup=false){
    wchar_t exe[32768]{};
    const DWORD n=GetModuleFileNameW(nullptr,exe,32768);
    check(n>0 && n<32768,"test path");
    auto command=L"\""+std::wstring(exe)+L"\" --cut "+std::to_wstring(stage+(backup?10:0));
    STARTUPINFOW startup{};startup.cb=sizeof(startup);
    PROCESS_INFORMATION process{};
    check(CreateProcessW(exe,command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,
                         folder.c_str(),&startup,&process)!=0,"test child");
    CloseHandle(process.hThread);
    DWORD code=0;
    const bool done=WaitForSingleObject(process.hProcess,15000)==WAIT_OBJECT_0 &&
                    GetExitCodeProcess(process.hProcess,&code);
    CloseHandle(process.hProcess);
    check(done && code==100u+unsigned(stage),"interruption point not reached");
}
static SettingsRevision snapshot_ini(const fs::path& path){
    SettingsRevision r;
    check(settings_io::snapshot(path,r),"profile snapshot");
    return r;
}
int wmain(int argc,wchar_t** argv) try{
    if(argc==3 && std::wstring_view(argv[1])==L"--cut"){
        const auto dir=fs::current_path();
        check(dir.parent_path().filename().wstring().rfind(L"KDW-cut-",0)==0 &&
              fs::is_regular_file(dir/L"isolated.fixture"),"child outside fixture");
        int stage=std::stoi(argv[2]);
        const bool backup=stage>10;
        if(backup)stage-=10;
        check(stage>=cuts::Opened && stage<=cuts::Promoted,"cut range");
        if(!backup)cuts::stage=stage;
        save(dir/leaf,.73f);
        if(backup){
            auto primary=snapshot_ini(dir/leaf);
            cuts::stage=stage;
            recovery::checkpoint(dir/leaf,primary);
        }
        return 2;
    }
    check(argc==1,"arguments");
    const auto root=fs::temp_directory_path()/(L"KDW-cut-"+std::to_wstring(GetCurrentProcessId())+
        L"-"+std::to_wstring(GetTickCount64()));
    check(fs::create_directory(root),"fresh test folder");
    unsigned leftovers=0;
    for(int initial=0;initial<2;++initial){
        const auto make=[&](int stage){
            const auto dir=root/(std::to_wstring(initial)+L"-"+std::to_wstring(stage));
            check(fs::create_directory(dir),"fresh scenario");
            std::ofstream(dir/L"isolated.fixture")<<"test";
            if(initial)std::ofstream(dir/leaf,std::ios::binary)<<original;
            return dir;
        };
        const auto reference=make(0)/leaf;
        const auto old=snapshot_ini(reference);
        save(reference,.73f);
        const auto next=snapshot_ini(reference);
        check(next.exists && !(old==next) && read_settings(reference).wind.manual==.73f,"reference");
        for(int i=cuts::Opened;i<=cuts::Promoted;i++){
            const auto dir=make(i),path=dir/leaf;
            child(dir,i);
            const auto& expected=i==cuts::Promoted?next:old;
            check(snapshot_ini(path)==expected,"partial or wrong primary");
            SettingsRevision after;
            const auto cfg=read_settings(path,&after);
            check(cfg.valid && cfg.bindingsOK && after==expected,"restart snapshot");
            check(cfg.wind.manual==(i==cuts::Promoted?.73f:initial?.31f:recommended().wind.manual),"restart value");
            for(const auto& entry:fs::directory_iterator(dir))
                if(entry.path().extension()==L".tmp")++leftovers;
            save(path,.58f);
            check(read_settings(path).wind.manual==.58f,"next save after interruption");
        }
    }
    const auto primaryRemnants=leftovers;
    // Repeat all six cut points on the independent companion. The primary
    // must already hold the complete latest value even if backup was torn.
    for(int initial=0;initial<2;++initial){
        for(int i=cuts::Opened;i<=cuts::Promoted;++i){
            const auto dir=root/(L"backup-"+std::to_wstring(initial)+L"-"+std::to_wstring(i));
            check(fs::create_directory(dir),"fresh companion folder");
            std::ofstream(dir/L"isolated.fixture")<<"test";
            const auto path=dir/leaf,copy=recovery::file(path);
            if(initial){
                save(path,.31f);
                check(recovery::checkpoint(path,snapshot_ini(path)),"old backup");
            }
            const auto old=snapshot_ini(copy);
            child(dir,i,true);
            auto live=read_settings(path);
            check(live.valid && live.wind.manual==.73f,"interrupted backup changed primary");
            auto after=snapshot_ini(copy);
            Settings recovered;
            if(i==cuts::Promoted)
                check(recovery::decode(after,recovered) && recovered.wind.manual==.73f,"final backup");
            else check(old==after,"partial backup promoted");
            for(const auto& entry:fs::directory_iterator(dir))
                if(entry.path().extension()==L".tmp")++leftovers;
            save(path,.58f);
            check(recovery::checkpoint(path,snapshot_ini(path)) &&
                  recovery::decode(snapshot_ini(copy),recovered) && recovered.wind.manual==.58f,
                  "backup repair after child loss");
        }
    }
    std::cout<<"PASS 12 companion interruptions, primary intact, verified backup refresh. Companion remnants: "
             <<leftovers-primaryRemnants<<"\n";
    // Another editor repairs the primary while the backup is flushing. Never
    // claim the old revision is current, nor displace the preceding backup.
    edited=root/leaf;
    save(edited,.31f);
    check(recovery::checkpoint(edited,snapshot_ini(edited)),"companion race baseline");
    const auto before=snapshot_ini(recovery::file(edited));
    save(edited,.73f);
    cuts::afterFlush=change_primary;
    check(!recovery::checkpoint(edited,snapshot_ini(edited)) && !cuts::afterFlush &&
          read_settings(edited).wind.manual==.84f && snapshot_ini(recovery::file(edited))==before,
          "stale companion after primary edit during backup flush");
    save(edited,.42f);
    Settings recovered;
    check(recovery::checkpoint(edited,snapshot_ini(edited)) &&
          recovery::decode(snapshot_ini(recovery::file(edited)),recovered) && recovered.wind.manual==.42f,
          "companion catches up after a competing edit");
    std::cout<<"PASS external primary edit during companion flush and follow-up checkpoint\n";
    // The parent created every directory under this exclusive test root.
    fs::remove_all(root);
    std::cout<<"PASS 12 abrupt process exits, 6 points each on absent and existing INIs, exact old/new bytes, "
             <<"12 successful follow-up saves. Staging remnants observed before follow-up: "<<primaryRemnants<<"\n";
    return 0;
}catch(const std::exception& ex){std::cerr<<ex.what()<<"\n";return 1;}
