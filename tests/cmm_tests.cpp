#include "cmm_menu.hpp"
#include <iostream>
#include <stdexcept>
#include <map>

using namespace kilroy;
namespace {
CrimsonModRegistration registration{};
CrimsonModDiscardChangesFn rollback=nullptr;
int hostEnabled=1, unregisterCount=0;
std::map<std::string,CrimsonHotkeyListener> listeners;
std::string toastText;
int iconCount=0;
bool hostOpen=false;
void require(bool result,const char* name){if(!result) throw std::runtime_error(name);}
CrimsonModMenuApiV1 host() {
    CrimsonModMenuApiV1 api{};
    api.struct_size=sizeof(api);
    api.register_mod=[](const CrimsonModRegistration* r){registration=*r; return 1;};
    api.unregister_mod=[](const char*){++unregisterCount; return 1;};
    api.set_discard_callback=[](const char*,CrimsonModDiscardChangesFn fn,void*){rollback=fn; return 1;};
    api.is_mod_enabled=[](const char*){return hostEnabled;};
    api.is_menu_open=[]()->int{return hostOpen;};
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
    api.show_toast=[](const char*,const CrimsonToast* toast)->CrimsonToastHandle{toastText=toast->message; return 1;};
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
void edit_key(const char* id,const char* chord) {
    CrimsonSettingValue v{}; v.type=CRIMSON_VALUE_STRING; v.str_val=chord;
    registration.on_setting_changed(shortcutTab,id,&v,registration.user_data);
}
void menu_controls(WindMenu& menu,Settings& cfg,bool& seen) {
    CrimsonModTabList tabs{};
    require(registration.get_tabs("en",&tabs,registration.user_data) && tabs.tab_count==3,"three menu tabs");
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
    edit_key("Panel","Alt+F10"); edit_key("PadPanel","Y,RightShoulder");
    require(!menu.sync(cfg,seen) && cfg.keys[Panel].label==L"F10","draft stays inactive");
    require(save() && menu.shortcuts_changed() && cfg.keys[Panel].label==L"Alt+F10" &&
            cfg.pads[Panel]=="RightShoulder,Y","save both devices");
    require(hud_bindings(cfg.keys,cfg.pads,true)[Panel].label==L"RB+Y" &&
            hud_bindings(cfg.keys,cfg.pads,false)[Panel].label==L"Alt+F10","device-specific HUD hints");
    require(listeners.size()==ActionCount && menu.icons_ready() && iconCount==2,"registered listeners and icons");
    auto& listener=listeners.at("PadPanel");
    require(listener.flags==CRIMSON_HOTKEY_EXACT_GAMEPAD,"exact gamepad chord");
    CrimsonHotkeyEvent event{}; event.gamepad_index=0; event.item_key="PadPanel"; event.binding="Gamepad:RightShoulder,Y";
    listener.on_triggered(&event,listener.user_data);
    require(menu.take_pad_events()==(1u<<Panel) && !menu.take_pad_events(),"one controller press");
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
    edit_key("Panel",""); edit_key("PadPanel",""); require(save() && !cfg.keys[Panel].key && cfg.pads[Panel].empty(),"clear");
    const auto file=fs::temp_directory_path()/(L"Kilroy-CMM-test-"+std::to_wstring(GetCurrentProcessId())+L".ini");
    edit_key("PadPanel","Back,X"); require(save() && persist_settings(file,cfg),"save INI");
    const auto reloaded=read_settings(file); fs::remove(file);
    require(reloaded.bindingsOK && reloaded.keys==cfg.keys && reloaded.pads==cfg.pads,"both devices survive restart");
    registration.reset_defaults(shortcutTab,registration.user_data);
    require(save() && cfg.keys==default_bindings() && cfg.pads==PadBindings{} && cfg.wind.calm==.19f,"hotkey-only defaults");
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
            CrimsonModTabContent responsePage{};
            require(registration.get_tab_content("Response","en",&responsePage,registration.user_data) &&
                    responsePage.section_count==1 && responsePage.sections[0].item_count==6,"response controls");
            auto setCurve=[&](const char* key,int v){CrimsonSettingValue value{};value.type=CRIMSON_VALUE_INT;value.int_val=v;
                registration.on_setting_changed("Response",key,&value,registration.user_data);};
            setCurve("Cloud",40);setCurve("Rain",77);setCurve("Pace",2);setCurve("Yield",1);setCurve("Snow",102);
            edit("CalmWind",70); const char* windTab="Wind";rollback(&windTab,1,registration.user_data);
            registration.on_save_config(nullptr,0,registration.user_data);
            require(menu.sync(cfg,seen) && cfg.wind.curve.cloud==40 && cfg.wind.curve.rain==77 && cfg.wind.curve.snow==100 &&
                cfg.wind.curve.pace==2 && cfg.wind.curve.cooperate==1 && cfg.wind.calm==.15f,"scoped weather save");
            registration.reset_defaults("Response",registration.user_data);registration.on_save_config(nullptr,0,registration.user_data);
            require(menu.sync(cfg,seen) && cfg.wind.curve.rain==50 && !cfg.wind.curve.cooperate,"reset response");
            menu_controls(menu,cfg,seen);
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
            CrimsonModTabContent p{};
            require(registration.get_tab_content(shortcutTab,"en",&p,registration.user_data) && p.section_count==1,"older host keyboard rows");
        }
        std::cout<<"PASS: CMM tabs, slider icons, key capture, controller dispatch, conflicts, HUD hints, save, reload and fallback\n";
        return 0;
    } catch(const std::exception& err){std::cerr<<err.what()<<'\n';return 1;}
}
