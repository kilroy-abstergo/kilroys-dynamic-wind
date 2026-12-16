#ifdef _WIN32
#include <windows.h>
#include <thread>
namespace {
HANDLE enteredRead=nullptr,releaseRead=nullptr;
bool timedOut=false;
DWORD fixture_field(LPCWSTR section,LPCWSTR key,LPCWSTR fallback,LPWSTR output,DWORD count,LPCWSTR file) {
    if(enteredRead && !std::wcscmp(key,L"ToggleKey")){
        SetEvent(enteredRead);
        timedOut=WaitForSingleObject(releaseRead,4000)!=WAIT_OBJECT_0;
    }
    return GetPrivateProfileStringW(section,key,fallback,output,count,file);
}
}
#define GetPrivateProfileStringW fixture_field
#endif
#include "cmm_menu.hpp"
#ifdef _WIN32
#undef GetPrivateProfileStringW
#endif
#include <iostream>
#include <stdexcept>
#include <map>

using namespace kilroy;
namespace {
CrimsonModRegistration registration{};
CrimsonModDiscardChangesFn rollback=nullptr;
int hostEnabled=1, unregisterCount=0;
int windRefresh=0, responseRefresh=0;
std::map<std::string,CrimsonHotkeyListener> listeners;
std::string toastText;
int iconCount=0;
int hostOpen=0;
CrimsonModEnabledChangedFn enabledCallback=nullptr;
void* enabledUser=nullptr;
void require(bool result,const char* name){if(!result) throw std::runtime_error(name);}
CrimsonModMenuApiV1 host() {
    CrimsonModMenuApiV1 api{};
    api.struct_size=sizeof(api);
    api.register_mod=[](const CrimsonModRegistration* r){registration=*r; return 1;};
    api.unregister_mod=[](const char*){++unregisterCount; return 1;};
    api.set_discard_callback=[](const char*,CrimsonModDiscardChangesFn fn,void*){rollback=fn; return 1;};
    api.is_mod_enabled=[](const char*){return hostEnabled;};
    api.is_menu_open=[]()->int{return hostOpen;};
    api.refresh=[](const char*,const char* tab,CrimsonRefreshScope scope){
        require(scope==CRIMSON_REFRESH_TAB,"scoped refresh");
        if(!std::strcmp(tab,"Wind")) ++windRefresh;
        if(!std::strcmp(tab,"Response")) ++responseRefresh;
        return 1;
    };
    api.set_hotkey_listener=[](const char*,const char* id,const CrimsonHotkeyListener* listener){
        if(listener) listeners[id]=*listener; else listeners.erase(id);
        return 1;
    };
    api.set_item_icon=[](const char*,const char* tab,const char* id,const CrimsonItemIcon* icon){
        require(!std::strcmp(tab,"Wind") && icon && icon->width==40 && icon->height==40,"icon placement");
        const bool gust=!std::strcmp(id,"ManualWind");
        require(gust || !std::strcmp(id,"CalmWind"),"slider icon key");
        const auto& expected=gust?gustPixels:calmPixels;
        require(icon->byte_count==expected.size() && icon->stride_bytes==4*icon->width &&
                !std::memcmp(expected.data(),icon->pixels_rgba8,expected.size()),"RGBA icon identity");
        size_t solid=0,partial=0;
        for(size_t i=3;i<expected.size();i+=4) {
            solid+=expected[i]==255; partial+=expected[i]>0 && expected[i]<255;
        }
        require(solid>50 && partial>40 && expected[3]==0 && gustPixels!=calmPixels,"transparent antialiased art");
        ++iconCount; return 1;
    };
    api.show_toast=[](const char*,const CrimsonToast* toast)->CrimsonToastHandle{
        if(toast->style==CRIMSON_TOAST_SHORT &&
           ((toast->title && *toast->title) || (toast->subtitle && *toast->subtitle))) return 0;
        toastText=toast->message; return 1;
    };
    return api;
}
void edit(const char* key,int n) {
    CrimsonSettingValue v{}; v.type=CRIMSON_VALUE_INT; v.int_val=n;
    registration.on_setting_changed("Wind",key,&v,registration.user_data);
}
CrimsonModTabContent page(){
    CrimsonModTabContent p{};
    require(registration.get_tab_content("Wind","en",&p,registration.user_data)!=0,"page");
    return p;
}
void status_row(WindMenu& menu,Settings& cfg,bool& seen) {
    menu.refresh(1000);
    windRefresh=responseRefresh=0;
    char message[]="Weather live. Rain.";
    menu.set_status(message); message[0]='X';
    menu.refresh(1200);
    auto wind=page().sections[0];
    require(wind.item_count==4 && !std::strcmp(wind.title,"Atmosphere"),"preserve Atmosphere");
    auto row=wind.items[3];
    require(row.read_only && row.control_type==CRIMSON_CONTROL_LONG_TEXT &&
            !std::strcmp(row.description,"Weather live. Rain."),"status copies caller text");
    menu.set_status("Weather live. Rain."); menu.refresh(1400);
    require(windRefresh==1 && responseRefresh==0,"refresh Wind only on status change");
    menu.set_status("Check KilroyDynamicWind.ini");
    require(!std::strcmp(row.description,"Weather live. Rain."),"worker leaves borrowed text intact");
    require(!std::strcmp(page().sections[0].items[3].description,"Check KilroyDynamicWind.ini"),"updated status");
    edit("Status",1);
    registration.on_save_config(nullptr,0,registration.user_data);
    require(!menu.sync(cfg,seen),"status never saved");
    menu.refresh(1600);
    windRefresh=responseRefresh=0;
    edit("CalmWind",45); menu.refresh(1800);
    require(!windRefresh && responseRefresh==1,"refresh preview only for calm draft");
    rollback(nullptr,0,registration.user_data); menu.refresh(2000);
    require(responseRefresh==2 && !menu.sync(cfg,seen),"discard refreshes preview without applying");
}
void edit_key(const char* id,const char* chord) {
    CrimsonSettingValue v{}; v.type=CRIMSON_VALUE_STRING; v.str_val=chord;
    registration.on_setting_changed(shortcutTab,id,&v,registration.user_data);
}
void menu_controls(WindMenu& menu,Settings& cfg,bool& seen) {
    CrimsonModTabList tabs{};
    require(registration.get_tabs("en",&tabs,registration.user_data) && tabs.tab_count==4,"four menu tabs");
    CrimsonModTabContent controls{};
    auto rows=[&]{
        require(registration.get_tab_content(shortcutTab,"en",&controls,registration.user_data)!=0,"hotkey page");
        return controls.sections;
    };
    auto sections=rows();
    require(controls.section_count==2 && sections[0].item_count==7 && sections[1].item_count==7,"keyboard and pad rows");
    require(sections[0].items[Panel].control_type==CRIMSON_CONTROL_KEYBIND &&
            !std::strcmp(sections[0].items[Panel].current_value.str_val,"F10") &&
            sections[1].items[Panel].control_type==CRIMSON_CONTROL_GAMEPAD_BIND &&
            !*sections[1].items[Panel].current_value.str_val,"defaults");
    auto save=[&]{registration.on_save_config(nullptr,0,registration.user_data);return menu.sync(cfg,seen);};
    require(!*sections[0].items[Reload].current_value.str_val &&
            !*sections[0].items[Reload].default_value.str_val,"reload starts clear in the menu");
    edit_key("Reload","F09");
    require(!save() && !cfg.keys[Reload].key,"menu cannot reinstate the retired factory key by alias");
    edit_key("Panel","Alt+F10"); edit_key("PadPanel","Y,RightShoulder");
    require(!menu.sync(cfg,seen) && cfg.keys[Panel].label==L"F10","draft stays inactive");
    require(save() && menu.shortcuts_changed() && cfg.keys[Panel].label==L"Alt+F10" &&
            cfg.pads[Panel]=="RightShoulder,Y","save both devices");
    require(hud_bindings(cfg.keys,cfg.pads,true)[Panel].label==L"RB+Y" &&
            hud_bindings(cfg.keys,cfg.pads,false)[Panel].label==L"Alt+F10","device-specific HUD hints");
    require(listeners.size()==ActionCount && menu.icons_ready() && iconCount==2,"registered listeners and icons");
    auto& listener=listeners.at("PadPanel");
    require(listener.flags==CRIMSON_HOTKEY_EXACT_GAMEPAD,"exact gamepad chord");
    CrimsonHotkeyEvent event{}; event.struct_size=sizeof(event); event.mod_id=registration.mod_id;
    event.listener_id="PadPanel"; event.tab_key=shortcutTab; event.gamepad_index=0; event.item_key="PadPanel"; event.binding="Gamepad:RightShoulder,Y";
    listener.on_triggered(&event,listener.user_data);
    require(menu.take_pad_events()==(1u<<Panel) && !menu.take_pad_events(),"one controller press");
    for(unsigned i=0;i<6;++i) {
        auto bad=event;
        if(i==0) bad.struct_size=sizeof(event)-1;
        if(i==1) bad.tab_key="Other";
        if(i==2) bad.mod_id="Other";
        if(i==3) bad.listener_id="PadCycle";
        if(i==4) bad.gamepad_index=CRIMSON_HOTKEY_KEYBOARD_INDEX;
        if(i==5) bad.binding=nullptr;
        listener.on_triggered(&bad,listener.user_data);
        require(!menu.take_pad_events(),"foreign or incomplete controller event");
    }
    hostOpen=true; require(menu.menu_open(),"capture suppresses gameplay input"); hostOpen=false;
    edit_key("PadPanel","A"); event.binding="Gamepad:A"; listener.on_triggered(&event,listener.user_data);
    require(!menu.take_pad_events(),"unsaved controller shortcut ignored");
    const char* tab=shortcutTab;
    edit("CalmWind",19); rollback(&tab,1,registration.user_data);
    require(save() && cfg.wind.calm==.19f && cfg.pads[Panel]=="RightShoulder,Y","discard scoped to hotkeys");
    edit_key("Panel","F7"); edit("CalmWind",33);
    require(!save() && cfg.keys[Panel].label==L"Alt+F10" && cfg.wind.calm==.19f,"atomic duplicate rejection");
    menu.refresh(500); require(toastText.find("share a shortcut")!=std::string::npos,"conflict notification");
    edit_key("PadReload","Y,RightShoulder"); require(!save() && cfg.pads[Reload].empty(),"controller duplicate");
    edit_key("Panel","F5"); require(!save(),"reserved menu key");
    edit_key("PadPanel","RightShoulder,Back"); require(!save(),"reserved wheel chord");
    edit_key("Panel","Alt+F4"); require(!save(),"invalid keyboard shortcut");
    edit_key("Decrease","F8"); edit_key("Increase","F7");
    require(save() && cfg.keys[Less].label==L"F8" && cfg.keys[More].label==L"F7","swap in a single save");
    event.binding="Gamepad:RightShoulder,Y";
    listener.on_triggered(&event,listener.user_data);
    edit_key("Panel",""); edit_key("PadPanel","");
    registration.on_save_config(nullptr,0,registration.user_data);
    listener.on_triggered(&event,listener.user_data);
    require(!menu.take_pad_events(),"clearing controller binding retires queued and stale triggers");
    require(menu.sync(cfg,seen) && !cfg.keys[Panel].key && cfg.pads[Panel].empty(),"clear");
    const auto file=fs::temp_directory_path()/(L"Kilroy-CMM-test-"+std::to_wstring(GetCurrentProcessId())+L".ini");
    edit_key("PadPanel","Back,X"); require(save() && persist_settings(file,cfg),"save INI");
    const auto reloaded=read_settings(file); fs::remove(file);
    require(reloaded.bindingsOK && reloaded.keys==cfg.keys && reloaded.pads==cfg.pads,"both devices survive restart");
    registration.reset_defaults(shortcutTab,registration.user_data);
    require(save() && cfg.keys==default_bindings() && cfg.pads==PadBindings{} && cfg.wind.calm==.19f,"hotkey-only defaults");
    edit("ManualWind",70); edit_key("Panel","Alt+F9");
    CrimsonModConfigEntry badValue{"Wind","ManualWind",{}};
    badValue.value.type=CRIMSON_VALUE_INT; badValue.value.int_val=170;
    registration.on_save_config(&badValue,1,registration.user_data);
    require(!menu.sync(cfg,seen) && cfg.wind.manual==.15f && cfg.keys==default_bindings(),"invalid final slider rolls back transaction");
    edit_key("PadPanel","A"); edit("CalmWind",61);
    CrimsonModConfigEntry badChord{shortcutTab,"PadPanel",{}};
    badChord.value.type=CRIMSON_VALUE_STRING;badChord.value.str_val=nullptr;
    registration.on_save_config(&badChord,1,registration.user_data);
    require(!menu.sync(cfg,seen) && cfg.wind.calm==.19f && cfg.pads==PadBindings{},"invalid final key rolls back transaction");
    edit("ManualWind",65); edit_key("PadPanel","A");
    registration.on_save_config(nullptr,0,registration.user_data);
    edit("Mode",3); edit_key("Increase","Alt+F8");
    auto reloadedCfg=recommended(); reloadedCfg.wind.manual=.37f; reloadedCfg.pads[Panel]="Back,X";
    require(!menu.sync(reloadedCfg,seen,true),"reload supersedes previous menu session");
    registration.on_save_config(nullptr,0,registration.user_data);
    require(!menu.sync(reloadedCfg,seen) && reloadedCfg.automatic && reloadedCfg.wind.manual==.37f &&
            reloadedCfg.keys==default_bindings() && reloadedCfg.pads[Panel]=="Back,X","stale save after reload");
    menu.sync(cfg,seen);
}
void save_faults() {
    WindMenu menu;
    auto cfg=recommended();
    bool seen=false;
    menu.sync(cfg,seen);
    require(menu.attach(host()),"start save faults");
    auto save=[] {registration.on_save_config(nullptr,0,registration.user_data);};
    edit("ManualWind",55);edit_key("Panel","F11");
    CrimsonModConfigEntry row[2]={{"Wind","ManualWind",{}},{"Wind","ManualWind",{}}};
    row[0].value.type=row[1].value.type=CRIMSON_VALUE_INT;
    row[0].value.int_val=55;row[1].value.int_val=5;
    registration.on_save_config(row,2,registration.user_data);
    require(!menu.sync(cfg,seen) && cfg.wind.manual==.15f && cfg.keys==default_bindings(),
            "conflicting slider duplicates reject entire batch");
    edit("ManualWind",55);row[1].value.int_val=55;
    registration.on_save_config(row,2,registration.user_data);
    require(menu.sync(cfg,seen) && cfg.wind.manual==.55f,"identical slider duplicates are harmless");
    edit("ManualWind",33);edit("ManualWind",-1);save();
    require(!menu.sync(cfg,seen) && cfg.wind.manual==.55f,"invalid last capture cannot resurrect a slider");
    edit("CalmWind",77);save(); // This accepted edit must survive a later rejected transaction.
    edit("ManualWind",30);edit_key("Panel","F11");edit_key("Panel",nullptr);save();
    require(menu.sync(cfg,seen) && cfg.wind.calm==.77f && cfg.wind.manual==.55f && cfg.keys==default_bindings(),
            "null chord rejects only the active transaction");
    edit_key("Panel",nullptr);edit_key("Panel","F11");save();
    require(menu.sync(cfg,seen) && cfg.keys[Panel].key==VK_F11,"correct an invalid capture before Save");
    CrimsonModConfigEntry bind[2]={{shortcutTab,"PadPanel",{}},{shortcutTab,"PadPanel",{}}};
    bind[0].value.type=bind[1].value.type=CRIMSON_VALUE_STRING;
    bind[0].value.str_val="B";bind[1].value.str_val="X";
    edit_key("PadPanel","B");edit("CalmWind",57);
    registration.on_save_config(bind,2,registration.user_data);
    require(!menu.sync(cfg,seen) && cfg.wind.calm==.77f && cfg.pads[Panel].empty(),
            "ambiguous gamepad snapshot rolls back percentages too");
    edit_key("PadPanel","B");bind[1].value.str_val="B";
    registration.on_save_config(bind,2,registration.user_data);
    edit("ManualWind",41);edit_key("Panel","Alt+F11");save();
    edit("CalmWind",30);edit_key("PadReload","X");
    require(!rollback(nullptr,1,registration.user_data),"discard cannot claim a missing tab array");
    menu.discard_drafts();
    auto loaded=recommended();
    require(parse_hotkey(L"F3",loaded.keys[Reload]),"fixture F3");
    loaded.pads[Cycle]="Back,X";loaded.wind.calm=.32f;
    require(menu.sync(loaded,seen) && loaded.wind.manual==.41f && loaded.wind.calm==.32f &&
            loaded.keys[Panel].label==L"Alt+F11" && loaded.keys[Reload].key==VK_F3 &&
            loaded.pads[Panel]=="B" && loaded.pads[Cycle]=="Back,X" && loaded.pads[Reload].empty(),
            "two committed saves merge only touched fields into reloaded values");
    save();
    require(!menu.sync(loaded,seen),"discarded draft cannot return via stale save");
    edit("ManualWind",85);edit_key("Panel","F2");save();
    require(parse_hotkey(L"F2",loaded.keys[Reload]),"fixture F2");
    menu.discard_drafts();
    require(!menu.sync(loaded,seen) && loaded.wind.manual==.41f &&
            loaded.keys[Reload].key==VK_F2 && loaded.keys[Panel].label==L"Alt+F11",
            "concurrent rebind conflict preserves external profile atomically");
    menu.refresh(500);
    require(toastText.find("share a shortcut")!=std::string::npos,"merge conflict visible to user");
}
void drafts_during_reload() {
    WindMenu menu;
    auto cfg=recommended();bool seen=false;
    menu.sync(cfg,seen);
    require(menu.attach(host()),"draft reload fixture");
    auto save=[] {registration.on_save_config(nullptr,0,registration.user_data);};
    edit("ManualWind",48);edit("CalmWind",23);edit("Mode",2);
    edit_key("Panel","F11");edit_key("PadPanel","Y");edit_key("Cycle",nullptr);
    menu.mark_reload();
    edit("ManualWind",48);edit_key("Panel","F11");edit_key("PadReload","X");
    menu.finish_reload();
    cfg.wind.calm=.31f;cfg.wind.manual=.20f;
    require(!menu.sync(cfg,seen) && page().sections[0].items[1].current_value.int_val==48,
            "new drafts remain visible and inactive through reload");
    save();
    require(menu.sync(cfg,seen) && cfg.wind.manual==.48f && cfg.wind.calm==.31f && cfg.automatic &&
            cfg.keys[Panel].key==VK_F11 && cfg.pads[Panel].empty() && cfg.pads[Reload]=="X",
            "same-value recaptures survive while old drafts and old invalid inputs retire");
    menu.mark_reload();
    edit("CalmWind",61);edit_key("PadCycle","B");save();
    edit("ManualWind",72);edit_key("Panel","F3");
    menu.finish_reload();
    require(menu.sync(cfg,seen) && cfg.wind.calm==.61f && cfg.wind.manual==.48f &&
            cfg.pads[Cycle]=="B" && cfg.keys[Panel].key==VK_F11,
            "accepted save survives separately from later drafts");
    save();
    require(menu.sync(cfg,seen) && cfg.wind.manual==.72f && cfg.keys[Panel].key==VK_F3,
            "save after completion accepts the later drafts");
    menu.mark_reload();
    edit_key("Panel",nullptr);edit("CalmWind",32);
    menu.finish_reload();save();
    require(!menu.sync(cfg,seen) && cfg.wind.calm==.61f,"new invalid input still rejects the batch");
    menu.mark_reload();registration.reset_defaults(nullptr,registration.user_data);
    menu.finish_reload();save();
    require(menu.sync(cfg,seen) && cfg.keys==default_bindings() && cfg.pads==PadBindings{} &&
            cfg.wind.manual==.15f && cfg.wind.calm==.15f,"new reset survives reload");
#ifdef _WIN32
    // Hold the host's shortcut lookup while the worker completes a reload.
    menu.game_directory(fs::temp_directory_path()/(L"KDW-missing-"+std::to_wstring(GetCurrentProcessId())));
    enteredRead=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    releaseRead=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    require(enteredRead && releaseRead,"shortcut read events");
    edit("ManualWind",38);edit_key("Panel","F11");menu.mark_reload();
    std::thread saving(save);
    const bool started=WaitForSingleObject(enteredRead,4000)==WAIT_OBJECT_0;
    edit_key("Panel","F2");edit("ManualWind",47);
    menu.finish_reload();
    cfg.wind.calm=.22f;
    const bool changed=menu.sync(cfg,seen);
    SetEvent(releaseRead);saving.join();
    CloseHandle(enteredRead);CloseHandle(releaseRead);
    enteredRead=releaseRead=nullptr;
    require(started && !timedOut && !changed,"worker keeps running during reserved key lookup");
    require(menu.sync(cfg,seen) && cfg.wind.calm==.22f && cfg.wind.manual==.38f && cfg.keys[Panel].key==VK_F11,
            "in-flight save owns its original transaction");
    save();
    require(menu.sync(cfg,seen) && cfg.wind.manual==.47f && cfg.keys[Panel].key==VK_F2,
            "late captures protected from previous shortcut lookup");
#endif
}
void hud_previews(){
    WindMenu menu;auto cfg=recommended();bool seen=false;
    cfg.wind.curve.pace=2;cfg.wind.curve.cloudGust=68;cfg.wind.curve.rainGust=51;
    cfg.displayOptions={126,13,83,0,1,42,0,78,0,0};
    const auto saved=cfg;
    menu.sync(cfg,seen);require(menu.attach(host()),"preview host");
    hostOpen=-1;bool confirmed=true;
    require(menu.menu_open(&confirmed) && !confirmed,"ambiguous menu suppresses input without preview");
    hostOpen=true;
    auto change=[](const char* key,int value){
        CrimsonSettingValue v{};v.type=CRIMSON_VALUE_INT;v.int_val=value;
        registration.on_setting_changed("HUD",key,&v,registration.user_data);
    };
    auto rows=[]{
        CrimsonModTabContent out{};
        require(registration.get_tab_content("HUD","en",&out,registration.user_data) &&
            out.sections[0].item_count==10,"preview rows");
        return out.sections[0].items;
    };
    const char* hud="HUD";const char* wind="Wind";
    auto cancel=[&]{rollback(&hud,1,registration.user_data);};
    auto save=[](){registration.on_save_config(nullptr,0,registration.user_data);};
    HudPreview session;
    auto view=[&](bool pinned=false,bool eligible=true){
        return session.view(cfg.displayOptions,pinned,menu.hud_preview(menu.menu_open(),eligible));
    };
    require(!view().preview && !view().panel,"no initial preview");
    edit("ManualWind",68);
    require(!view().preview,"wind draft never opens HUD");
    change("Opacity",63);change("Profile",2);
    auto current=view();
    require(current.panel && current.preview && current.options.opacity==63 && current.options.scale==110 &&
            current.options.cinematic && !current.options.lightning,"zero opacity recovery and effect preference");
    require(rows()[0].current_value.int_val==2 && rows()[1].read_only && rows()[1].current_value.int_val==110 &&
            !rows()[4].read_only && rows()[5].read_only && rows()[9].read_only,"resolved preset rows");
    change("Scale",150);
    require(view().options.scale==110,"ignore edit to locked preset value");
    rollback(&wind,1,registration.user_data);
    require(view().preview && !menu.sync(cfg,seen) && settings_io::matches(saved,cfg),"mixed discard stays isolated");
    cancel();current=view();
    require(current.dismiss && !current.panel && current.options==saved.displayOptions && !view().dismiss,"dismiss once");
    for(bool pinned:{false,true})for(int reason=0;reason<6;++reason){
        change("Opacity",50);require(view(pinned).preview,"start preview");
        if(reason==0)cancel();
        if(reason==1)hostOpen=false;
        if(reason==2){menu.mark_reload();menu.finish_reload();}
        if(reason==3)change("Opacity",101);
        if(reason==4)menu.sync(cfg,seen,true);
        current=view(pinned,reason!=5);
        require(!current.preview && current.panel==pinned && current.dismiss!=pinned &&
                current.options==saved.displayOptions,"preview restores original state");
        hostOpen=true;
        require(!view(pinned).preview,"no stale preview after reopen");
        cancel();
    }
    change("Opacity",78);hostEnabled=0;
    require(!menu.enabled(1000) && !view().preview,"disabled");
    hostEnabled=1;require(menu.enabled(1300) && !view().preview,"disable drops preview");
    cancel();
    change("Scale",133);change("Opacity",60);change("Profile",2);
    CrimsonModConfigEntry snapshot[]={{"HUD","Scale",{}},{"HUD","Profile",{}},{"HUD","Opacity",{}}};
    for(auto& e:snapshot)e.value.type=CRIMSON_VALUE_INT;
    snapshot[0].value.int_val=110;snapshot[1].value.int_val=2;snapshot[2].value.int_val=60;
    registration.on_save_config(snapshot,3,registration.user_data);
    change("Opacity",55);require(view().options.opacity==55 && view().options.cinematic,"draft over pending");
    cancel();require(!view().preview && menu.sync(cfg,seen),"cancel preserves prior save");
    require(cfg.displayOptions.scale==133 && cfg.displayOptions.opacity==60 && cfg.displayOptions.profile==2,
            "preset preserves hidden custom scale");
    change("Profile",0);
    require(view().options.scale==133 && !view().options.cinematic && !rows()[1].read_only,"return to custom");
    save();require(menu.sync(cfg,seen) && cfg.displayOptions.profile==0,"commit custom");
    auto expected=saved;expected.displayOptions=cfg.displayOptions;
    require(settings_io::matches(expected,cfg),"wind pace, gusts and bindings unchanged");
    change("PositionX",61);menu.mark_reload();change("PositionY",34);menu.finish_reload();
    cfg.displayOptions.x=70;menu.sync(cfg,seen);
    current=view();
    require(current.preview && current.options.x==70 && current.options.y==34,"edit during reload survives");
    cancel();
    change("Profile",3);
    CrimsonModConfigEntry conflict[]={{"HUD","Profile",{}},{"HUD","Profile",{}}};
    for(auto& e:conflict)e.value.type=CRIMSON_VALUE_INT;
    conflict[0].value.int_val=1;conflict[1].value.int_val=3;
    registration.on_save_config(conflict,2,registration.user_data);
    require(!menu.sync(cfg,seen) && !cfg.displayOptions.profile && !view().preview,"conflicting HUD snapshot");
    change("Profile",3);cfg.valid=false;menu.sync(cfg,seen);
    require(!view().preview,"invalid profile closes preview");
    hostOpen=false;
    std::cout<<"PASS CMM preview, 12 exits, hidden startup, protected Custom, save versus cancel, reload and mixed drafts\n";
}
void controller_lifetime() {
    WindMenu menu;
    auto cfg=recommended();bool seen=false;
    cfg.pads[Panel]="Back,X";menu.sync(cfg,seen);
    auto api=host();
    api.set_enabled_listener=[](const char*,CrimsonModEnabledChangedFn callback,void* user,uint32_t flags){
        require(flags==CRIMSON_MOD_ENABLE_DEFAULT,"runtime listener");
        enabledCallback=callback;enabledUser=user;return 1;
    };
    api.is_mod_enabled=[](const char*){
        if(hostEnabled==42){enabledCallback(enabledUser,0);return 1;} // Older reply, newer callback.
        return hostEnabled;
    };
    require(menu.attach(api) && enabledCallback && menu.enabled(1),"enabled listener");
    auto send=[]{
        auto& listener=listeners.at("PadPanel");
        CrimsonHotkeyEvent e{sizeof(e),registration.mod_id,"PadPanel","Gamepad:Back,X",shortcutTab,"PadPanel",0};
        listener.on_triggered(&e,listener.user_data);
    };
    send();require(menu.take_pad_events()==1u<<Panel,"mapped pad event");
    send();enabledCallback(enabledUser,0);send();
    require(!menu.enabled(2) && !menu.take_pad_events(),"instant disable retires queued and late pad events");
    enabledCallback(enabledUser,1);
    require(menu.enabled(3),"instant re-enable");
    hostEnabled=42;
    require(!menu.enabled(201),"in-flight poll cannot override a newer disable");
    hostEnabled=-1;require(!menu.enabled(401),"invalid SDK reply stays disabled");
    hostEnabled=1;require(menu.enabled(601),"poll recovers from invalid SDK result");
    send();menu.discard_drafts();send();
    require(!menu.take_pad_events(),"controller handoff waits for active mappings");
    menu.sync(cfg,seen);menu.mark_reload();send();menu.finish_reload();send();
    require(!menu.take_pad_events(),"async reload retires queued and stale mappings");
    menu.sync(cfg,seen);send();
    cfg.pads[Panel]="Back,Y";menu.sync(cfg,seen);send();
    require(!menu.take_pad_events(),"external rebind retires queued and delayed previous mapping");
    cfg.pads[Panel]="Back,X";cfg.keysOn=false;menu.sync(cfg,seen);send();
    cfg.keysOn=true;menu.sync(cfg,seen);
    require(!menu.take_pad_events(),"disabled shortcuts cannot leak actions into next profile");
    send();require(menu.take_pad_events()==1u<<Panel,"controller resumes after re-enable");
    enabledCallback=nullptr;enabledUser=nullptr;
}
}
int main() {
    try {
        Settings cfg=recommended(); cfg.automatic=false; cfg.wind.mode=Mode::Adaptive; cfg.wind.calm=.10f;
        bool seen=false;
        {
            WindMenu menu;
            require(!menu.connect(1) && menu.enabled(1),"standalone");
            menu.sync(cfg,seen);
            auto api=host();
            auto incomplete=api; incomplete.set_discard_callback=nullptr;
            require(!menu.attach(incomplete) && menu.attach(api),"optional ABI");
            CrimsonModInfo display{};
            require(registration.get_mod_info("en",&display,registration.user_data) &&
                    !std::strcmp(display.mod_name,"Dynamic Wind") &&
                    !std::strcmp(registration.fallback_name,"Dynamic Wind") &&
                    !std::strcmp(registration.mod_id,"kilroy_dynamic_wind"),"HUD name and stable mod ID");
            auto items=page().sections[0].items;
            require(items[0].current_value.int_val==0 && items[1].current_value.int_val==15 &&
                    items[2].current_value.int_val==10,"player INI and control order");
            edit("CalmWind",31);
            require(!menu.sync(cfg,seen) && page().sections[0].items[2].current_value.int_val==31,"staged edit");
            rollback(nullptr,0,registration.user_data);
            require(page().sections[0].items[2].current_value.int_val==10,"discard");
            edit("Mode",1); edit("ManualWind",37);
            cfg.wind.calm=.21f; // Concurrent standalone hotkey.
            CrimsonModConfigEntry snapshot[]={{"Wind","ManualWind",{}},{"Wind","CalmWind",{}}};
            snapshot[0].value.type=CRIMSON_VALUE_INT; snapshot[0].value.int_val=38;
            snapshot[1].value.type=CRIMSON_VALUE_INT; snapshot[1].value.int_val=10;
            registration.on_save_config(snapshot,2,registration.user_data);
            require(menu.sync(cfg,seen) && cfg.wind.mode==Mode::Manual && cfg.wind.manual==.38f &&
                    cfg.wind.calm==.21f,"save and concurrent hotkey");
            require(page().sections[0].items[2].current_value.int_val==21,"hotkey reflected");
            edit("Mode",70); edit("ManualWind",-20);
            registration.on_save_config(nullptr,0,registration.user_data);
            require(!menu.sync(cfg,seen),"range validation");
            registration.reset_defaults(nullptr,registration.user_data);
            registration.on_save_config(nullptr,0,registration.user_data);
            require(menu.sync(cfg,seen) && cfg.automatic && cfg.wind.calm==.15f,"reset and auto");
            edit("Mode",3);
            registration.on_save_config(nullptr,0,registration.user_data);
            require(menu.sync(cfg,seen) && !cfg.automatic && cfg.wind.mode==Mode::Vanilla &&
                    cfg.wind.resumeAuto,"CMM Vanilla remembers Auto");
            compare_native(cfg,seen);
            require(!menu.sync(cfg,seen) && cfg.automatic && !seen &&
                    page().sections[0].items[0].current_value.int_val==4,"comparison restores Auto in CMM");
            auto hudRows=[]{
                CrimsonModTabContent p{};
                require(registration.get_tab_content("HUD","en",&p,registration.user_data) &&
                        p.section_count==1 && p.sections[0].item_count==10,"HUD controls");
                return p.sections[0].items;
            };
            auto hudEdit=[](const char* key,int n){
                CrimsonSettingValue value{};value.type=CRIMSON_VALUE_INT;value.int_val=n;
                registration.on_setting_changed("HUD",key,&value,registration.user_data);
            };
            const auto* rows=hudRows();
            require(rows[1].constraints.min_value==50 && rows[1].constraints.max_value==150 &&
                    rows[5].constraints.option_count==3,"scale range and animation quality");
            const HudOptions custom{125,0,100,37,1,12,0,74};
            int index=0;
            for(const auto& key:hudKeys){
                const auto& row=rows[(++index)%std::size(hudKeys)];
                require(row.default_value.int_val==HudOptions{}.*key.member,"HUD default");
                hudEdit(row.key,custom.*key.member);
            }
            require(hudRows()[1].current_value.int_val==125 && cfg.displayOptions==HudOptions{},"HUD draft isolation");
            registration.on_save_config(nullptr,0,registration.user_data);
            require(menu.sync(cfg,seen) && cfg.displayOptions==custom && cfg.automatic,"HUD scoped save");
            hudEdit("Scale",115);hudEdit("Scale",49);hudEdit("Quality",3);
            registration.on_save_config(nullptr,0,registration.user_data);
            require(!menu.sync(cfg,seen) && cfg.displayOptions==custom,"reject stale HUD draft");
            registration.reset_defaults("HUD",registration.user_data);
            const char* hudName="HUD";rollback(&hudName,1,registration.user_data);
            require(hudRows()[4].current_value.int_val==37,"rollback HUD reset");
            registration.reset_defaults("HUD",registration.user_data);
            registration.on_save_config(nullptr,0,registration.user_data);
            require(menu.sync(cfg,seen) && cfg.displayOptions==HudOptions{},"reset HUD");
            auto response=[] {
                CrimsonModTabContent p{};
                require(registration.get_tab_content("Response","en",&p,registration.user_data) &&
                        p.section_count==1 && p.sections[0].item_count==12,"response controls");
                return p.sections[0].items;
            };
            cfg.wind.calm=.146f;
            require(!menu.sync(cfg,seen) && !std::strcmp(response()[3].title,"Rain lift (57% wind)"),"respect fractional INI");
            registration.reset_defaults("Wind",registration.user_data);
            require(!std::strcmp(response()[3].title,"Rain lift (58% wind)"),"reset previews exact percent");
            registration.on_save_config(nullptr,0,registration.user_data);
            require(menu.sync(cfg,seen) && cfg.wind.calm==.15f,"reset commits precise change inside same slider step");
            cfg.wind.calm=.10f;
            require(!menu.sync(cfg,seen) && !std::strcmp(response()[3].title,"Rain lift (55% wind)"),"10% calm and 50% lift");
            cfg.wind.calm=.15f;
            require(!menu.sync(cfg,seen),"restore calm");
            auto previews=response();
            require(!std::strcmp(previews[1].title,"Cloud lift (25% wind)") &&
                    !std::strcmp(previews[2].title,"Fog lift (29% wind)") &&
                    !std::strcmp(previews[3].title,"Rain lift (58% wind)") &&
                    !std::strcmp(previews[4].title,"Snow lift (100% wind)") &&
                    previews[3].current_value.int_val==50,"rounded wind targets preserve lift values");
            auto setCurve=[&](const char* key,int v){CrimsonSettingValue value{};value.type=CRIMSON_VALUE_INT;value.int_val=v;
                registration.on_setting_changed("Response",key,&value,registration.user_data);};
            setCurve("Cloud",40);setCurve("Rain",77);setCurve("Pace",2);setCurve("Yield",1);setCurve("Snow",102);
            edit("CalmWind",70);
            previews=response();
            require(page().sections[0].items[2].current_value.int_val==70 &&
                    !std::strcmp(previews[1].title,"Cloud lift (82% wind)") &&
                    !std::strcmp(previews[3].title,"Rain lift (93% wind)") &&
                    cfg.wind.calm==.15f && cfg.wind.curve.rain==50,"both tabs preview unsaved drafts");
            const char* windTab="Wind";rollback(&windTab,1,registration.user_data);
            require(!std::strcmp(response()[1].title,"Cloud lift (49% wind)"),"discard calm keeps lift draft");
            setCurve("Breeze",101);
            require(response()[9].current_value.int_val==0,"reject breeze overflow");
            setCurve("Breeze",70);
            setCurve("WindOnly",-1);setCurve("GustGuard",101);
            require(response()[10].current_value.int_val==100 && !response()[11].current_value.int_val,"guard limits");
            setCurve("WindOnly",25);setCurve("GustGuard",65);
            require(response()[10].current_value.int_val==25 && response()[11].current_value.int_val==65 &&
                    cfg.wind.curve.windOnly==100 && !cfg.wind.curve.gustGuard,"separate drafts");
            require(response()[9].current_value.int_val==70 && !cfg.wind.curve.breeze,"breeze draft");
            setCurve("FollowClouds",2);
            require(response()[6].current_value.int_val==0,"invalid cloud option ignored");
            setCurve("RainGust",45);setCurve("RainGust",-1);
            require(response()[8].current_value.int_val==0,"invalid rain gust clears draft");
            setCurve("RainGust",35);
            require(response()[8].current_value.int_val==35 && !cfg.wind.curve.rainGust,"rain draft isolated");
            setCurve("CloudGust",83);
            setCurve("CloudGust",101);
            require(response()[7].current_value.int_val==0,"invalid final gust clears draft");
            setCurve("CloudGust",55);
            require(response()[7].current_value.int_val==55 && !cfg.wind.curve.cloudGust,"gust draft isolated");
            setCurve("FollowClouds",1);
            require(!std::strcmp(response()[1].title,"Cloud lift (max 49% wind)") && !cfg.wind.curve.followClouds,"cloud cap preview");
            registration.on_save_config(nullptr,0,registration.user_data);
            require(!std::strcmp(response()[3].title,"Rain lift (80% wind)"),"preview pending save");
            require(menu.sync(cfg,seen) && cfg.wind.curve.cloud==40 && cfg.wind.curve.rain==77 && cfg.wind.curve.snow==100 &&
                cfg.wind.curve.pace==2 && cfg.wind.curve.followClouds==1 && cfg.wind.curve.cloudGust==55 && cfg.wind.curve.rainGust==35 && cfg.wind.curve.breeze==70 && cfg.wind.curve.windOnly==25 && cfg.wind.curve.gustGuard==65 && cfg.wind.curve.cooperate==1 && cfg.wind.calm==.15f,"scoped weather save");
            registration.reset_defaults("Response",registration.user_data);
            require(!std::strcmp(response()[3].title,"Rain lift (58% wind)"),"preview reset");
            const char* responseTab="Response"; rollback(&responseTab,1,registration.user_data);
            require(!std::strcmp(response()[3].title,"Rain lift (80% wind)") && response()[8].current_value.int_val==35,"cancel reset");
            registration.reset_defaults("Response",registration.user_data);registration.on_save_config(nullptr,0,registration.user_data);
            require(menu.sync(cfg,seen) && cfg.wind.curve.rain==50 && cfg.wind.curve.cooperate==2 && !cfg.wind.curve.followClouds && !cfg.wind.curve.cloudGust && !cfg.wind.curve.rainGust && !cfg.wind.curve.breeze && cfg.wind.curve.windOnly==100 && !cfg.wind.curve.gustGuard,"reset response");
            menu_controls(menu,cfg,seen);
            status_row(menu,cfg,seen);
            cfg.valid=false; menu.sync(cfg,seen);
            edit("CalmWind",50); registration.on_save_config(nullptr,0,registration.user_data);
            require(!menu.sync(cfg,seen) && page().sections[0].items[2].read_only,"invalid config");
            hostEnabled=0; require(!menu.enabled(300),"disable");
            hostEnabled=1; require(menu.enabled(600),"enable");
        }
        require(unregisterCount==1,"unregister");
        {
            WindMenu oldHost;
            auto api=host(); api.set_hotkey_listener=nullptr; api.set_item_icon=nullptr;
            require(oldHost.attach(api) && !oldHost.icons_ready(),"older host text fallback");
            auto hidden=recommended(); hidden.pads[Panel]="Back,X";
            oldHost.sync(hidden,seen);
            registration.reset_defaults(shortcutTab,registration.user_data);
            edit_key("PadPanel","Y");
            registration.on_save_config(nullptr,0,registration.user_data);
            require(!oldHost.sync(hidden,seen) && hidden.pads[Panel]=="Back,X","keyboard-only host preserves hidden pad mapping");
            CrimsonModTabContent p{};
            require(registration.get_tab_content(shortcutTab,"en",&p,registration.user_data) && p.section_count==1,"older host keyboard rows");
        }
        save_faults();
        drafts_during_reload();
        controller_lifetime();
        hud_previews();
        std::cout<<"PASS: CMM tabs, captures, save conflicts, reload merge, controller lifetimes, enable notifications and polling fallback\n";
        return 0;
    } catch(const std::exception& err){std::cerr<<err.what()<<'\n';return 1;}
}
