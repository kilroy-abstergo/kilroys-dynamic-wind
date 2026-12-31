#pragma once
#include "settings.hpp"
#include "wind_display.hpp"
#include "version.h"
#include "cmm_sdk/crimson_mod_menu_api.h"
#include "cmm_shortcuts.hpp"
#include "cmm_slider_icons.hpp"
#include <array>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <optional>

namespace kilroy {
// CMM runs its callbacks on another thread. Only the wind worker owns Settings and the INI.
class WindMenu {
    enum Field { ModeField, Manual, Calm, Pace, Cloud, Fog, Rain, Snow, Yield, FollowClouds, CloudGust, RainGust, Breeze, WindOnly, GustGuard, HudScale, HudX, HudY, HudOpacity, HudQuality, HudPrecip, HudLightning, HudAura, HudCinematic, HudProfile, Count };
    static constexpr char id[] = "kilroy_dynamic_wind";
    static constexpr char tab[] = "Wind";
    static constexpr int automaticMode = 4;
    static constexpr char responseTab[]="Response";
    static constexpr char hudTab[]="HUD";
    static constexpr const char* profileOptions[]={"Custom","Compact","Cinematic","Still landscape"};
    static constexpr const char* layoutOptions[]={"Detailed","Wide landscape"};
    static constexpr bool presetField(int i){return i==HudScale || i==HudQuality || i==HudCinematic;}
    static constexpr const char* qualityOptions[]={"Still","Balanced","Full"};
    static constexpr const char* pageOf(int i){return i<Pace?tab:i<HudScale?responseTab:hudTab;}
    static_assert(Count-HudScale==std::size(hudKeys));
    static constexpr const char* tempos[]={"Classic","Steady","Cinematic"};
    static constexpr const char* policies[]={"Keep scaling","Use native wind","Smart (Adaptive only)"};
    static constexpr const char* skyOptions[]={"Weather flags","Follow cloud cover"};
    static constexpr int minValue(int i){return i>=HudScale?hudKeys[i-HudScale].low:0;}
    static constexpr int maxValue(int i){return i>=HudScale?hudKeys[i-HudScale].high:i==ModeField?automaticMode:(i==Pace || i==Yield)?2:i==FollowClouds?1:100;}
    using Values = std::array<int, Count>;
    using Changes = std::array<std::optional<int>, Count>;
    static constexpr Values defaults{automaticMode, 15, 15, 0, 12, 16, 50, 100, 2, 0, 0, 0, 0, 100, 0, 100, 50, 90, 100, 2, 100, 65, 85, 0, 0};
    static constexpr const char* keys[] = {"Mode", "ManualWind", "CalmWind","Pace","Cloud","Fog","Rain","Snow","Yield","FollowClouds","CloudGust","RainGust","Breeze","WindOnly","GustGuard",
        "Scale","PositionX","PositionY","Opacity","Quality","Precipitation","Lightning","Aura","Cinematic","Profile"};
    static constexpr const char* titles[] = {"Wind mode", "Manual wind", "Adaptive calm wind","Transitions","Cloud lift","Fog lift","Rain lift","Snow lift","Weather overrides","Cloud response","Front gust","Rain gust","Sunny breeze","Wind-only lift","Gust Guard",
        "HUD scale","Horizontal position","Vertical position","Opacity","Animation quality","Rain and snow","Lightning","Beacon glow","Panel layout","Display profile"};
    static constexpr const char* descriptions[] = {
        "Save to apply. Auto uses Manual until the weather reader reports a valid field.",
        "Wind strength in Manual mode.",
        "Wind strength during calm weather in Adaptive mode. Storms retain full strength.",
        "Classic waits 0.25 s, Steady 0.5 s and Cinematic 1.25 s. Storms get immediate priority.",
        "Overcast wind. Lift is a share of the gap between calm and full strength.",
        "Fog and mist. Zero keeps the calm strength. 100% uses native wind.",
        "Rain lift sets the maximum before gusts. Light rain can soften it. 100% keeps native wind.",
        "Snow includes blizzards. 100% preserves native wind. Lower settings can soften light snow.",
        "Smart resumes Adaptive after one override and matching dry field readings stay steady for 1-3 seconds. Use native wind pauses all modes. Keep scaling uses field flags during overrides.",
        "Adaptive only. Follow cloud cover blends dry wind from Calm to Cloud lift. Needs Reader 034 or later. Falls back to weather flags during overrides or missing readings.",
        "Requires Follow cloud cover. Rising cover briefly lifts dry wind by up to this share of the gap to Cloud lift. Zero disables it.",
        "Requires Follow cloud cover and 10 s of dry readings. Confirmed rain adds one 8 s gust up to this share of the gap to full wind. Zero disables it.",
        "Adaptive only. Add slow lulls under clear skies. At 100%, Calm varies by up to a fifth below your setting. Requires cloud readings. Zero turns it off.",
        "From Calm to native for the wind-only flag. This can include dust storms. Storm flags always keep full strength.",
        "Soften sustained dry gusts above the recent native wind level. 0 is off. 100 cuts up to 40% of the target for a short time.",
        "Relative to automatic size. The panel stays inside the game window, up to twice its design size.",
        "0 places the HUD on the left. 50 centres it. 100 moves it to the right.",
        "0 places the HUD at the top. 90 retains the original height. 100 moves it to the bottom.",
        "Zero hides both the panel and notices. Restore visibility here.",
        "Still keeps the current weather illustration. Balanced limits animation updates to about 30 per second. Full uses the standard cadence.",
        "Illustrated rain, ripples and snowfall. Zero hides these effects.",
        "Local storm light in the HUD only. Zero disables it.",
        "Gold tower beacon and lake reflection. Zero disables both.",
        "Wide landscape keeps the live timeline and hides the mode list. Wind response stays unchanged.",
        "Edits preview while this menu is open. Save to keep them or discard to revert. Custom restores your scale, quality and layout."
    };
    static constexpr const char* modes[] = {"Adaptive", "Manual", "Serenity", "Vanilla", "Auto"};

    std::mutex mutex_,saveMutex_;
    Values current_ = defaults;
    float calmFactor_=.15f;
    Changes draft_{}, pending_{};
    std::array<uint64_t,Count> draftRevision_{}, reloadRevision_{};
    bool previewArmed_=false;
    bool valid_ = false, saved_ = false;
    CrimsonModMenuApiV1 api_{};
    HMODULE host_ = nullptr;
    bool attached_ = false, refreshWind_ = false, refreshResponse_ = false, refreshHud_ = false;
    using StatusText = std::array<char,256>;
    StatusText status_{"Checking weather availability."};
    uint64_t retryAt_ = 0, refreshAt_ = 0, enabledAt_ = 0;
    bool enabled_ = true, inputEnabled_ = false;
    uint64_t enableRevision_ = 0;
    MenuShortcuts shortcuts_;
    fs::path gameDirectory_;
    unsigned padEvents_=0;
    bool padAvailable_=false, shortcutsChanged_=false, iconsReady_=false;

    void set_enabled_locked(bool value) {
        if(enabled_!=value){padEvents_=0;previewArmed_=false;}
        enabled_=value;
    }
    void retire_controls_locked() {
        padEvents_=0;
        inputEnabled_=false; // Wait for sync to install the new controller mappings.
        refreshWind_=refreshHud_=refreshResponse_=shortcuts_.refresh=true;
    }
    static void enabled_changed(void* user,int enabled) noexcept {
        auto& self=*static_cast<WindMenu*>(user);
        std::lock_guard lock(self.mutex_);
        ++self.enableRevision_;
        self.set_enabled_locked(enabled==1);
    }

    static bool matches(const char* a, const char* b) { return a && std::strcmp(a,b)==0; }
    static Values from(const Settings& cfg) {
        Values values{cfg.automatic ? automaticMode : int(cfg.wind.mode),
                int(std::lround(cfg.wind.manual * 100)), int(std::lround(cfg.wind.calm * 100)), cfg.wind.curve.pace, cfg.wind.curve.cloud, cfg.wind.curve.fog, cfg.wind.curve.rain, cfg.wind.curve.snow, cfg.wind.curve.cooperate, cfg.wind.curve.followClouds, cfg.wind.curve.cloudGust, cfg.wind.curve.rainGust, cfg.wind.curve.breeze, cfg.wind.curve.windOnly, cfg.wind.curve.gustGuard};
        for(int i=HudScale;i<Count;i++)values[i]=cfg.displayOptions.*hudKeys[i-HudScale].member;
        return values;
    }
    int staged(int i)const {
        return draft_[i].value_or(pending_[i].value_or(current_[i]));
    }
    HudOptions staged_hud()const {
        HudOptions o;
        for(int i=HudScale;i<Count;++i)o.*hudKeys[i-HudScale].member=staged(i);
        return o;
    }
    static CrimsonSettingValue integer(int value) {
        CrimsonSettingValue v{}; v.type = CRIMSON_VALUE_INT; v.int_val = value; return v;
    }
    static int info(const char*, CrimsonModInfo* out, void*) noexcept {
        if (!out) return 0;
        *out = {"Dynamic Wind", "Adjust wind strength and field-weather response."}; return 1;
    }
    static int tabs(const char*, CrimsonModTabList* out, void*) noexcept {
        static constexpr CrimsonModTabDescriptor pages[]={{tab,"Wind"},{responseTab,"Response"},{shortcutTab,"Hotkeys"},{hudTab,"Living HUD"}};
        if (!out) return 0;
        *out = {pages, 4}; return 1;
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
        const bool hudPage=matches(name,hudTab);
        if (!matches(name,tab) && !responsePage && !hudPage) return 0;
        // CMM copies borrowed rows on the calling thread. Keep both tabs' text
        // independent of each other and of subsequent worker updates.
        thread_local std::array<CrimsonModSettingItem,Pace+1> windItems{};
        thread_local std::array<CrimsonModSettingItem,HudScale-Pace> responseItems{};
        thread_local std::array<CrimsonModSettingItem,Count-HudScale> hudItems{};
        thread_local CrimsonModSection windSection{}, responseSection{},hudSection{};
        thread_local StatusText status{};
        thread_local char labels[Snow-Cloud+1][48]{};
        thread_local char windOnlyLabel[64]{};
        std::lock_guard lock(self.mutex_);
        Values values{};
        for (int i=0; i<Count; ++i)
            values[i]=self.staged(i);
        if(hudPage){
            const auto o=resolved_hud(self.staged_hud());
            for(int i=HudScale;i<Count;++i)values[i]=o.*hudKeys[i-HudScale].member;
        }
        const int first=hudPage?HudScale:responsePage?Pace:0, end=hudPage?Count:responsePage?HudScale:Pace;
        auto* items=hudPage?hudItems.data():responsePage?responseItems.data():windItems.data();
        for (int i=first; i<end; ++i) {
            const int row=hudPage?(i==HudProfile?0:i-first+1):i-first;
            auto& item=items[row]; item={}; item.key=keys[i]; item.title=titles[i]; item.description=descriptions[i];
            item.default_value=integer(defaults[i]); item.read_only=!self.valid_ || (presetField(i) && values[HudProfile]!=0);
            item.current_value=integer(values[i]);
            if (i==HudProfile || i==HudCinematic || i==HudQuality || i==ModeField || i==Pace || i==Yield || i==FollowClouds) {
                item.control_type=CRIMSON_CONTROL_DROPDOWN;
                item.constraints.options=i==HudProfile?profileOptions:i==HudCinematic?layoutOptions:i==HudQuality?qualityOptions:i==Pace?tempos:i==Yield?policies:i==FollowClouds?skyOptions:modes; item.constraints.option_count=maxValue(i)+1;
            } else {
                item.control_type=CRIMSON_CONTROL_SLIDER; item.constraints.min_value=float(minValue(i)); item.constraints.max_value=float(maxValue(i));
                item.constraints.step=1; item.constraints.is_integer=1; item.constraints.value_format="%d%%";
            }
        }
        if(hudPage){
            hudSection={"LivingHUD","Panel and notices",items,Count-HudScale};
            *out={&hudSection,1};
        }else if(responsePage) {
            constexpr Weather weather[]={Weather::Cloudy,Weather::Fog,Weather::Rain,Weather::Snow};
            Curve curve{values[Cloud],values[Fog],values[Rain],values[Snow]};
            curve.windOnly=values[WindOnly];
            // Retain INI precision until an explicit edit or reset.
            const float calm=(self.draft_[Calm] || self.pending_[Calm]) ? values[Calm]/100.f : self.calmFactor_;
            for(int i=Cloud;i<=Snow;++i) {
                auto& label=labels[i-Cloud];
                const int target=whole_percent(adaptive_target(weather[i-Cloud],calm,curve));
                std::snprintf(label,sizeof(label),i==Cloud && values[FollowClouds]?"%s (max %d%% wind)":"%s (%d%% wind)",titles[i],target);
                items[i-Pace].title=label;
            }
            std::snprintf(windOnlyLabel,sizeof(windOnlyLabel),"%s (%d%% wind)",titles[WindOnly],
                          whole_percent(adaptive_target(Weather::Windy,calm,curve)));
            items[WindOnly-Pace].title=windOnlyLabel;
            responseSection={"WeatherCurve","Adaptive response",items,HudScale-Pace};
            *out={&responseSection,1};
        } else {
            status=self.status_;
            auto& row=windItems[Pace]; row={};
            row.key="Status"; row.title="Status"; row.description=status.data();
            row.control_type=CRIMSON_CONTROL_LONG_TEXT; row.read_only=1;
            windSection={"Atmosphere","Atmosphere",items,Pace+1};
            *out={&windSection,1};
        }
        return 1;
    }
    static int field_index(const char* name,const char* key) {
        for(int i=0;i<Count;++i)
            if(matches(name,pageOf(i)) && matches(key,keys[i])) return i;
        return -1;
    }
    static bool valid_value(int i,const CrimsonSettingValue* value) {
        return i>=0 && value && value->type==CRIMSON_VALUE_INT && value->int_val>=minValue(i) && value->int_val<=maxValue(i);
    }
    static void edited(const char* name,const char* key,const CrimsonSettingValue* value,void* user) noexcept {
        auto& self=*static_cast<WindMenu*>(user); std::lock_guard lock(self.mutex_);
        if (!self.valid_) return;
        if (matches(name,shortcutTab)) {self.shortcuts_.edited(key,value,self.padAvailable_); return;}
        const int i=field_index(name,key);
        if (i>=0) {
            if(presetField(i) && self.staged(HudProfile)!=0)return;
            if(i>=HudScale){
                self.previewArmed_=valid_value(i,value) && self.enabled_;
                if(i==HudProfile)self.refreshHud_=true;
            }
            ++self.draftRevision_[i];
            // An invalid final callback cannot leave an older slider value armed.
            if(valid_value(i,value))self.draft_[i]=value->int_val;
            else self.draft_[i].reset();
            if(i==Calm || i==WindOnly || i==FollowClouds || (i>=Cloud && i<=Snow)) self.refreshResponse_=true;
        }
    }
    static void reset(const char* name, void* user) noexcept {
        auto& self=*static_cast<WindMenu*>(user); std::lock_guard lock(self.mutex_);
        if (!self.valid_) return;
        if (!name || matches(name,hudTab)){self.refreshHud_=true;self.previewArmed_=self.enabled_;}
        if (!name || matches(name,shortcutTab)) self.shortcuts_.reset(self.padAvailable_);
        if (!name || matches(name,tab) || matches(name,responseTab)) self.refreshResponse_=true;
        for (int i=0;i<Count;++i) if(!name||matches(name,pageOf(i))) {
            ++self.draftRevision_[i];
            self.draft_[i]=defaults[i];
        }
    }
    static int discard(const char* const* names,uint32_t count,void* user) noexcept {
        if(count && !names)return 0;
        auto& self=*static_cast<WindMenu*>(user); std::lock_guard lock(self.mutex_);
        if (!count) {self.previewArmed_=false;self.refreshHud_=true;self.draft_={}; self.shortcuts_.discard(); self.refreshResponse_=true;}
        for(uint32_t i=0;names && i<count;++i) {
            if(matches(names[i],hudTab)){self.refreshHud_=true;self.previewArmed_=false;}
            if(matches(names[i],tab) || matches(names[i],responseTab)) self.refreshResponse_=true;
            for(int j=0;j<Count;++j) if(matches(names[i],pageOf(j))) self.draft_[j].reset();
            if(matches(names[i],shortcutTab)) self.shortcuts_.discard();
        }
        return 1;
    }
    static void save(const CrimsonModConfigEntry* entries,uint32_t count,void* user) noexcept {
        auto& self=*static_cast<WindMenu*>(user);
        // Serialize Save callbacks separately. The wind worker never takes this lock.
        std::lock_guard saving(self.saveMutex_);
        std::unique_lock lock(self.mutex_);
        if (!self.valid_) return;
        self.previewArmed_=false;
        auto reject=[&]{
            self.draft_={}; self.shortcuts_.discard();
            self.refreshWind_=self.refreshHud_=self.refreshResponse_=self.shortcuts_.refresh=true;
            self.shortcuts_.notice="Invalid menu value. Check your settings and try again.";
        };
        if((count && !entries) || self.shortcuts_.invalid()){reject();return;}
        Changes seen{};
        std::array<bool,2*ActionCount> shortcutsSeen{};
        // Only enqueue edited fields. CMM may also include an unchanged, cached
        // slider in a save; that must not revert a more recent F7/F8 adjustment.
        for (uint32_t n=0; n<count; ++n) {
            const auto& entry=entries[n];
            if (matches(entry.tab_key,shortcutTab)) {
                if(!self.shortcuts_.snapshot(entry,self.padAvailable_,shortcutsSeen)){reject();return;}
                continue;
            }
            const int i=field_index(entry.tab_key,entry.item_key);
            // Preset rows report resolved values, never store those over Custom.
            if(presetField(i) && self.staged(HudProfile)!=0)continue;
            if (i>=0 && self.draft_[i]) {
                if(!valid_value(i,&entry.value) || (seen[i] && *seen[i]!=entry.value.int_val)){
                    reject();return;
                }
                seen[i]=entry.value.int_val;
                // A cached HUD snapshot can predate the latest profile change.
                // Keep the validated per-control callbacks for HUD fields.
                if(i<HudScale)self.draft_[i]=entry.value.int_val;
            }
        }
        const auto batch=std::exchange(self.draft_,Changes{});
        if (self.shortcuts_.dirty()) {
            // Own the transaction before releasing the menu. Reload, controller
            // notifications and fresh edits can proceed during the CMM INI read.
            const auto bindings=self.shortcuts_.take_draft();
            const auto folder=self.gameDirectory_;
            lock.unlock();
            std::optional<MenuChords> reserved;
            try {reserved=MenuChords::read(folder);} catch(...) {}
            lock.lock();
            if(!self.valid_)return;
            if(!reserved || !self.shortcuts_.save(*reserved,bindings)) {
                if(!reserved)self.shortcuts_.notice="Could not check menu shortcuts. Please try again.";
                self.refreshWind_=self.refreshHud_=self.refreshResponse_=self.shortcuts_.refresh=true; return;
            }
            self.padEvents_=0;
        }
        for (int i=0;i<Count;++i) if (batch[i]) self.pending_[i]=batch[i];
        self.saved_=true;
    }
    static void pad_trigger(const CrimsonHotkeyEvent* event,void* user) noexcept {
        if (!event || event->struct_size<sizeof(CrimsonHotkeyEvent) || event->gamepad_index>=4 ||
            !matches(event->mod_id,id) || !matches(event->tab_key,shortcutTab)) return;
        const int row=MenuShortcuts::index(event->item_key);
        if (row<int(ActionCount)) return;
        auto& self=*static_cast<WindMenu*>(user);
        const auto action=static_cast<unsigned>(row-ActionCount);
        std::lock_guard lock(self.mutex_);
        if (self.enabled_ && self.inputEnabled_ && self.padAvailable_ && matches(event->listener_id,padIds[action]) &&
            self.shortcuts_.matches_pad(action,event->binding)) self.padEvents_|=1u<<action;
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
        r.mod_id=id; r.fallback_name="Dynamic Wind"; r.mod_version=KILROY_VERSION; r.mod_author="Kilroy";
        r.user_data=this; r.get_mod_info=info; r.get_tabs=tabs; r.get_tab_content=content;
        r.on_setting_changed=edited; r.reset_defaults=reset; r.on_save_config=save;
        if (!api.register_mod(&r)) return false;
        if (!api.set_discard_callback(id,discard,this)) { api.unregister_mod(id); return false; }
        api_=api; attached_=true;
        if(CRIMSON_API_HAS(api,set_enabled_listener))
            api.set_enabled_listener(id,enabled_changed,this,CRIMSON_MOD_ENABLE_DEFAULT);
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
    void game_directory(fs::path path) {std::lock_guard lock(mutex_);gameDirectory_=std::move(path);}
    void set_status(const char* text) {
        StatusText next{};
        std::snprintf(next.data(),next.size(),"%s",text && *text ? text : "Checking weather availability.");
        std::lock_guard lock(mutex_);
        if(next!=status_) { status_=next; refreshWind_=true; }
    }
    bool icons_ready() const {return iconsReady_;}
    bool menu_open(bool* confirmed=nullptr) const {
        const int state=attached_ && CRIMSON_API_HAS(api_,is_menu_open)?api_.is_menu_open():0;
        if(confirmed)*confirmed=state==1;
        return state!=0; // Suppress gameplay shortcuts even for an ambiguous host reply.
    }
    // Worker passes a previously sampled CMM flag. No host call under the lock.
    std::optional<HudOptions> hud_preview(bool open,bool eligible) {
        std::lock_guard lock(mutex_);
        if(!open || !eligible || !attached_ || !enabled_ || !valid_){
            previewArmed_=false;return std::nullopt;
        }
        if(previewArmed_)for(int i=HudScale;i<Count;++i)if(draft_[i]){
            auto o=staged_hud();
            if(valid_hud(o))return o;
        }
        return std::nullopt;
    }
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
        if(!attached_)return true;
        // Poll as a fallback for older hosts and missed notifications. Never
        // hold the menu lock while calling CMM, which may call back inline.
        std::unique_lock lock(mutex_);
        if(now>=enabledAt_) {
            enabledAt_=now+200;
            const auto before=enableRevision_;
            lock.unlock();
            const bool value=api_.is_mod_enabled(id)==1;
            lock.lock();
            if(before==enableRevision_)set_enabled_locked(value);
        }
        return enabled_;
    }
    // A reload retires only the drafts that existed when the request was made.
    // Even editing back to the same number during a slow read counts as new.
    void mark_reload() {
        std::lock_guard lock(mutex_);
        reloadRevision_=draftRevision_; shortcuts_.mark_reload();
    }
    void finish_reload() {
        std::lock_guard lock(mutex_);
        for(int i=0;i<Count;++i)if(draftRevision_[i]==reloadRevision_[i])draft_[i].reset();
        shortcuts_.finish_reload();
        retire_controls_locked();
    }
    // A completed Save remains pending independently of unsaved controls.
    void discard_drafts() {
        std::lock_guard lock(mutex_);
        draft_={}; shortcuts_.discard(); retire_controls_locked();
    }
    bool sync(Settings& cfg, bool& providerSeen,bool reloaded=false) {
        std::lock_guard lock(mutex_);
        // The worker ticks even when no menu is open. A validated Save is
        // the only producer of pending values. With no commit and matching
        // controls, refresh just the values that could have changed outside
        // the menu (hotkeys, Auto, INI). Keep in-progress drafts intact.
        const bool saved=std::exchange(saved_,false);
        if(!saved && !reloaded && cfg.valid && valid_ && shortcuts_.same_controls(cfg)){
            shortcutsChanged_=false;
            inputEnabled_=cfg.keysOn && cfg.bindingsOK;
            if(!inputEnabled_)padEvents_=0;
            const auto values=from(cfg);
            if(values!=current_){
                current_=values;
                refreshWind_=refreshHud_=refreshResponse_=true;
            }
            if(calmFactor_!=cfg.wind.calm){
                calmFactor_=cfg.wind.calm;
                refreshResponse_=true;
            }
            return false;
        }
        // Explicit reload supersedes queued saves and edits from the old profile.
        if(reloaded || (valid_ && !cfg.valid)) {
            previewArmed_=false;draft_={}; pending_={}; padEvents_=0;
            shortcuts_.forget_edits(); refreshWind_=refreshHud_=refreshResponse_=true;
        }
        if(!shortcuts_.merge_profile(cfg)){
            // A binding introduced externally conflicts with the saved edit.
            // Keep the newly loaded profile, including its wind percentages.
            pending_={}; refreshWind_=refreshHud_=refreshResponse_=true;
        }
        const Values before=from(cfg);
        const auto manual=cfg.wind.manual, calm=cfg.wind.calm;
        if (cfg.valid) {
            if (pending_[ModeField] && *pending_[ModeField]!=before[ModeField]) {
                const bool automatic=*pending_[ModeField]==automaticMode;
                select_mode(cfg,automatic ? Mode::Manual : static_cast<Mode>(*pending_[ModeField]));
                cfg.automatic=automatic;
                providerSeen=false;
            }
            if (pending_[Manual]) cfg.wind.manual=*pending_[Manual]/100.0f;
            if (pending_[Calm]) cfg.wind.calm=*pending_[Calm]/100.0f;
            auto& curve=cfg.wind.curve;
            auto commit=[&](int i,int& v){if(pending_[i]) v=*pending_[i];};
            commit(Pace,curve.pace);commit(Cloud,curve.cloud);commit(Fog,curve.fog);
            commit(Rain,curve.rain);commit(Snow,curve.snow);commit(Yield,curve.cooperate);
            commit(FollowClouds,curve.followClouds);commit(CloudGust,curve.cloudGust);
            commit(RainGust,curve.rainGust);commit(Breeze,curve.breeze);
            commit(WindOnly,curve.windOnly);commit(GustGuard,curve.gustGuard);
            for(int i=HudScale;i<Count;i++)commit(i,cfg.displayOptions.*hudKeys[i-HudScale].member);
        } else draft_={};
        pending_={};
        const auto after=from(cfg);
        const bool controlsReplaced=!shortcuts_.same_controls(cfg);
        shortcutsChanged_=shortcuts_.sync(cfg);
        inputEnabled_=cfg.valid && cfg.keysOn && cfg.bindingsOK;
        if(!inputEnabled_ || shortcutsChanged_ || controlsReplaced)padEvents_=0;
        if(valid_!=cfg.valid) shortcuts_.refresh=true;
        if(current_!=after || valid_!=cfg.valid) refreshWind_=refreshHud_=refreshResponse_=true;
        if(calmFactor_!=cfg.wind.calm)refreshResponse_=true;
        calmFactor_=cfg.wind.calm;
        current_=after; valid_=cfg.valid;
        return after!=before || shortcutsChanged_ || manual!=cfg.wind.manual || calm!=cfg.wind.calm;
    }
    void refresh(uint64_t now) {
        if (!attached_ || now<refreshAt_) return;
        bool wind,response,shortcuts,hud; std::string notice;
        {
            std::lock_guard lock(mutex_);
            wind=std::exchange(refreshWind_,false); response=std::exchange(refreshResponse_,false);
            hud=std::exchange(refreshHud_,false);
            shortcuts=std::exchange(shortcuts_.refresh,false);
            notice.swap(shortcuts_.notice);
        }
        if(!wind && !response && !hud && !shortcuts && notice.empty()) return;
        refreshAt_=now+180;
        if(CRIMSON_API_HAS(api_,refresh)) {
            if(wind) api_.refresh(id,tab,CRIMSON_REFRESH_TAB);
            if(response) api_.refresh(id,responseTab,CRIMSON_REFRESH_TAB);
            if(hud) api_.refresh(id,hudTab,CRIMSON_REFRESH_TAB);
            if(shortcuts) api_.refresh(id,shortcutTab,CRIMSON_REFRESH_TAB);
        }
        if(!notice.empty() && CRIMSON_API_HAS(api_,show_toast)) {
            auto toast=CrimsonToastDefaults(); toast.style=CRIMSON_TOAST_PANEL;
            toast.title="Settings unchanged"; toast.message=notice.c_str();
            api_.show_toast(id,&toast);
        }
    }
};
}
