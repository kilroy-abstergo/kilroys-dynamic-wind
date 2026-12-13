#pragma once
#include "settings.hpp"
#include "version.h"
#include "cmm_sdk/crimson_mod_menu_api.h"
#include "cmm_shortcuts.hpp"
#include "cmm_slider_icons.hpp"
#include <array>
#include <cstring>
#include <mutex>
#include <optional>

namespace kilroy {
// CMM runs its callbacks on another thread. Only the wind worker owns Settings and the INI.
class WindMenu {
    enum Field { ModeField, Manual, Calm, Pace, Cloud, Fog, Rain, Snow, Yield, Count };
    static constexpr char id[] = "kilroy_dynamic_wind";
    static constexpr char tab[] = "Wind";
    static constexpr int automaticMode = 4;
    static constexpr char responseTab[]="Response";
    static constexpr const char* tempos[]={"Classic","Steady","Cinematic"};
    static constexpr const char* policies[]={"Keep scaling","Use native wind"};
    static constexpr int maxValue(int i){return i==ModeField?automaticMode:i==Pace?2:i==Yield?1:100;}
    using Values = std::array<int, Count>;
    using Changes = std::array<std::optional<int>, Count>;
    static constexpr Values defaults{automaticMode, 15, 15, 0, 12, 16, 50, 100, 0};
    static constexpr const char* keys[] = {"Mode", "ManualWind", "CalmWind","Pace","Cloud","Fog","Rain","Snow","Yield"};
    static constexpr const char* titles[] = {"Wind mode", "Manual wind", "Adaptive calm wind","Transitions","Cloud lift","Fog lift","Rain lift","Snow lift","Weather overrides"};
    static constexpr const char* descriptions[] = {
        "Save to apply. Auto uses Manual until the weather reader reports a valid field.",
        "Wind strength in Manual mode.",
        "Wind strength during calm weather in Adaptive mode. Storms retain full strength.",
        "Classic responds directly. Steady and Cinematic filter brief weather changes and ease into new targets.",
        "Overcast wind. Lift is a share of the gap between calm and full strength.",
        "Fog and mist. Zero keeps the calm strength. 100% uses native wind.",
        "Rain without a storm. At 50%, add half the remaining wind.",
        "Snow includes blizzards. Leave at 100% to preserve their natural intensity.",
        "In all modes, optionally stop scaling when the BSX weather controller reports an active override. Requires the new reader."
    };
    static constexpr const char* modes[] = {"Adaptive", "Manual", "Serenity", "Vanilla", "Auto"};

    std::mutex mutex_;
    Values current_ = defaults;
    Changes draft_{}, pending_{};
    bool valid_ = false;
    CrimsonModMenuApiV1 api_{};
    HMODULE host_ = nullptr;
    bool attached_ = false, refresh_ = false;
    uint64_t retryAt_ = 0, refreshAt_ = 0, enabledAt_ = 0;
    bool enabled_ = true;
    MenuShortcuts shortcuts_;
    fs::path gameDirectory_;
    unsigned padEvents_=0;
    bool padAvailable_=false, shortcutsChanged_=false, iconsReady_=false;

    static bool matches(const char* a, const char* b) { return a && std::strcmp(a,b)==0; }
    static Values from(const Settings& cfg) {
        return {cfg.automatic ? automaticMode : int(cfg.wind.mode),
                int(std::lround(cfg.wind.manual * 100)), int(std::lround(cfg.wind.calm * 100)), cfg.wind.curve.pace, cfg.wind.curve.cloud, cfg.wind.curve.fog, cfg.wind.curve.rain, cfg.wind.curve.snow, cfg.wind.curve.cooperate};
    }
    static CrimsonSettingValue integer(int value) {
        CrimsonSettingValue v{}; v.type = CRIMSON_VALUE_INT; v.int_val = value; return v;
    }
    static int info(const char*, CrimsonModInfo* out, void*) noexcept {
        if (!out) return 0;
        *out = {"Kilroy's Dynamic Wind", "Adjust wind strength and field-weather response."}; return 1;
    }
    static int tabs(const char*, CrimsonModTabList* out, void*) noexcept {
        static constexpr CrimsonModTabDescriptor pages[]={{tab,"Wind"},{responseTab,"Response"},{shortcutTab,"Hotkeys"}};
        if (!out) return 0;
        *out = {pages, 3}; return 1;
    }
    static int content(const char* name, const char*, CrimsonModTabContent* out, void* user) noexcept {
        if (!out) return 0;
        auto& self = *static_cast<WindMenu*>(user);
        if (matches(name,shortcutTab)) {
            std::lock_guard lock(self.mutex_);
            self.shortcuts_.content(*out,self.valid_,self.padAvailable_);
            return 1;
        }
        const bool responsePage=matches(name,responseTab);
        if (!matches(name,tab) && !responsePage) return 0;
        // The host copies these borrowed descriptors on the calling thread.
        thread_local std::array<CrimsonModSettingItem, Count> items{};
        thread_local CrimsonModSection section{};
        std::lock_guard lock(self.mutex_);
        for (int i=0; i<Count; ++i) {
            auto& item=items[i]; item={}; item.key=keys[i]; item.title=titles[i]; item.description=descriptions[i];
            item.default_value=integer(defaults[i]); item.read_only=!self.valid_;
            item.current_value=integer(self.draft_[i].value_or(self.pending_[i].value_or(self.current_[i])));
            if (i==ModeField || i==Pace || i==Yield) {
                item.control_type=CRIMSON_CONTROL_DROPDOWN;
                item.constraints.options=i==Pace?tempos:i==Yield?policies:modes; item.constraints.option_count=maxValue(i)+1;
            } else {
                item.control_type=CRIMSON_CONTROL_SLIDER; item.constraints.min_value=0; item.constraints.max_value=100;
                item.constraints.step=1; item.constraints.is_integer=1; item.constraints.value_format="%d%%";
            }
        }
        if(responsePage) section={"WeatherCurve","Adaptive response",items.data()+Pace,Count-Pace};
        else section={"Atmosphere","Atmosphere",items.data(),Pace};
        *out={&section,1}; return 1;
    }
    static int field(const char* name, const char* key, const CrimsonSettingValue* value) {
        if ((!matches(name,tab) && !matches(name,responseTab)) || !value || value->type!=CRIMSON_VALUE_INT || value->int_val<0) return -1;
        for (int i=0;i<Count;++i)
            if (matches(name,i<Pace?tab:responseTab) && matches(key,keys[i]) && value->int_val<=maxValue(i)) return i;
        return -1;
    }
    static void edited(const char* name,const char* key,const CrimsonSettingValue* value,void* user) noexcept {
        auto& self=*static_cast<WindMenu*>(user); std::lock_guard lock(self.mutex_);
        if (!self.valid_) return;
        if (matches(name,shortcutTab)) {self.shortcuts_.edited(key,value); return;}
        const int i=field(name,key,value);
        if (i>=0) self.draft_[i]=value->int_val;
    }
    static void reset(const char* name, void* user) noexcept {
        auto& self=*static_cast<WindMenu*>(user); std::lock_guard lock(self.mutex_);
        if (!self.valid_) return;
        if (!name || matches(name,shortcutTab)) self.shortcuts_.reset();
        for (int i=0;i<Count;++i) if(!name||matches(name,i<Pace?tab:responseTab)) self.draft_[i]=defaults[i];
    }
    static int discard(const char* const* names,uint32_t count,void* user) noexcept {
        auto& self=*static_cast<WindMenu*>(user); std::lock_guard lock(self.mutex_);
        if (!count) {self.draft_={}; self.shortcuts_.discard();}
        for(uint32_t i=0;names && i<count;++i) {
            for(int j=0;j<Count;++j) if(matches(names[i],j<Pace?tab:responseTab)) self.draft_[j].reset();
            if(matches(names[i],shortcutTab)) self.shortcuts_.discard();
        }
        return 1;
    }
    static void save(const CrimsonModConfigEntry* entries,uint32_t count,void* user) noexcept {
        auto& self=*static_cast<WindMenu*>(user); std::lock_guard lock(self.mutex_);
        if (!self.valid_ || (count && !entries)) return;
        // Only enqueue edited fields. CMM may also include an unchanged, cached
        // slider in a save; that must not revert a more recent F7/F8 adjustment.
        for (uint32_t n=0; n<count; ++n) {
            const auto& entry=entries[n];
            if (matches(entry.tab_key,shortcutTab)) {self.shortcuts_.snapshot(entry); continue;}
            const int i=field(entry.tab_key,entry.item_key,&entry.value);
            if (i>=0 && self.draft_[i]) self.draft_[i]=entry.value.int_val;
        }
        if (self.shortcuts_.dirty() && !self.shortcuts_.save(MenuChords::read(self.gameDirectory_))) {
            self.draft_={}; self.refresh_=true; return;
        }
        for (int i=0;i<Count;++i) if (self.draft_[i]) self.pending_[i]=self.draft_[i];
        self.draft_={};
    }
    static void pad_trigger(const CrimsonHotkeyEvent* event,void* user) noexcept {
        if (!event || event->gamepad_index>=4) return;
        const int row=MenuShortcuts::index(event->item_key);
        if (row<int(ActionCount)) return;
        auto& self=*static_cast<WindMenu*>(user);
        const auto action=static_cast<unsigned>(row-ActionCount);
        std::lock_guard lock(self.mutex_);
        if (self.shortcuts_.matches_pad(action,event->binding)) self.padEvents_|=1u<<action;
    }
public:
    WindMenu() = default;
    WindMenu(const WindMenu&) = delete;
    ~WindMenu() {
        if (attached_) api_.unregister_mod(id);
        if (host_) FreeLibrary(host_);
    }
    bool attach(const CrimsonModMenuApiV1& api) {
        if (attached_) return true;
        if (!CRIMSON_API_HAS(api, register_mod) || !CRIMSON_API_HAS(api, unregister_mod) ||
            !CRIMSON_API_HAS(api, set_discard_callback) || !CRIMSON_API_HAS(api, is_mod_enabled)) return false;
        CrimsonModRegistration r{}; r.abi_version=CRIMSON_MOD_SETTINGS_ABI_VERSION; r.struct_size=sizeof(r);
        r.mod_id=id; r.fallback_name="Kilroy's Dynamic Wind"; r.mod_version=KILROY_VERSION; r.mod_author="Kilroy";
        r.user_data=this; r.get_mod_info=info; r.get_tabs=tabs; r.get_tab_content=content;
        r.on_setting_changed=edited; r.reset_defaults=reset; r.on_save_config=save;
        if (!api.register_mod(&r)) return false;
        if (!api.set_discard_callback(id,discard,this)) { api.unregister_mod(id); return false; }
        api_=api; attached_=true;
        iconsReady_=register_slider_icons(api,id);
        if(CRIMSON_API_HAS(api,set_hotkey_listener)) {
            bool ready=true;
            for(const auto key:padIds) {
                CrimsonHotkeyListener listener{};
                listener.struct_size=sizeof(listener); listener.tab_key=shortcutTab; listener.item_key=key;
                listener.on_triggered=pad_trigger; listener.user_data=this;
                listener.flags=CRIMSON_HOTKEY_EXACT_GAMEPAD; listener.enabled=1;
                if (!api.set_hotkey_listener(id,key,&listener)) {ready=false; break;}
            }
            if(!ready) for(const auto key:padIds) api.set_hotkey_listener(id,key,nullptr);
            std::lock_guard lock(mutex_);
            padAvailable_=ready; shortcuts_.refresh=true;
        }
        return true;
    }
    void game_directory(fs::path path) {gameDirectory_=std::move(path);}
    bool icons_ready() const {return iconsReady_;}
    bool menu_open() const {return attached_ && CRIMSON_API_HAS(api_,is_menu_open) && api_.is_menu_open();}
    unsigned take_pad_events() {
        std::lock_guard lock(mutex_); return std::exchange(padEvents_,0u);
    }
    bool shortcuts_changed() const {return shortcutsChanged_;}
    bool connect(uint64_t now) {
        if (attached_ || now<retryAt_) return false;
        retryAt_=now+5000;
        HMODULE module=nullptr;
        if (!GetModuleHandleExW(0,L"CrimsonModMenu.asi",&module)) return false;
        const auto query=reinterpret_cast<CrimsonModMenuGetApiFn>(GetProcAddress(module,"CrimsonModMenu_GetApi"));
        CrimsonModMenuApiV1 api{};
        if (query && query(CRIMSON_MOD_MENU_API_VERSION_1,&api,sizeof(api)) && attach(api)) {
            host_=module; return true;
        }
        FreeLibrary(module); return false;
    }
    bool enabled(uint64_t now) {
        if (attached_ && now>=enabledAt_) { enabledAt_=now+200; enabled_=api_.is_mod_enabled(id)!=0; }
        return enabled_;
    }
    bool sync(Settings& cfg, bool& providerSeen) {
        std::lock_guard lock(mutex_);
        const Values before=from(cfg);
        if (cfg.valid) {
            if (pending_[ModeField] && *pending_[ModeField]!=before[ModeField]) {
                const bool automatic=*pending_[ModeField]==automaticMode;
                select_mode(cfg,automatic ? Mode::Manual : static_cast<Mode>(*pending_[ModeField]));
                cfg.automatic=automatic;
                providerSeen=false;
            }
            if (pending_[Manual] && *pending_[Manual]!=before[Manual]) cfg.wind.manual=*pending_[Manual]/100.0f;
            if (pending_[Calm] && *pending_[Calm]!=before[Calm]) cfg.wind.calm=*pending_[Calm]/100.0f;
            auto& curve=cfg.wind.curve;
            auto commit=[&](int i,int& v){if(pending_[i]) v=*pending_[i];};
            commit(Pace,curve.pace);commit(Cloud,curve.cloud);commit(Fog,curve.fog);
            commit(Rain,curve.rain);commit(Snow,curve.snow);commit(Yield,curve.cooperate);
        } else draft_={};
        pending_={};
        const auto after=from(cfg);
        shortcutsChanged_=shortcuts_.sync(cfg);
        if(valid_!=cfg.valid) shortcuts_.refresh=true;
        refresh_=refresh_ || current_!=after || valid_!=cfg.valid;
        current_=after; valid_=cfg.valid;
        return after!=before || shortcutsChanged_;
    }
    void refresh(uint64_t now) {
        if (!attached_ || now<refreshAt_) return;
        bool wind,shortcuts; std::string notice;
        {
            std::lock_guard lock(mutex_);
            wind=std::exchange(refresh_,false); shortcuts=std::exchange(shortcuts_.refresh,false);
            notice.swap(shortcuts_.notice);
        }
        if(!wind && !shortcuts && notice.empty()) return;
        refreshAt_=now+180;
        if(CRIMSON_API_HAS(api_,refresh)) {
            if(wind){api_.refresh(id,tab,CRIMSON_REFRESH_TAB);api_.refresh(id,responseTab,CRIMSON_REFRESH_TAB);}
            if(shortcuts) api_.refresh(id,shortcutTab,CRIMSON_REFRESH_TAB);
        }
        if(!notice.empty() && CRIMSON_API_HAS(api_,show_toast)) {
            auto toast=CrimsonToastDefaults(); toast.title="Shortcuts kept"; toast.message=notice.c_str();
            api_.show_toast(id,&toast);
        }
    }
};
}
