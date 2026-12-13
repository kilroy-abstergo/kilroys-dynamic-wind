#pragma once
#include "settings.hpp"
#include "cmm_sdk/crimson_mod_menu_api.h"
#include <optional>
#include <cstring>

namespace kilroy {
inline constexpr char shortcutTab[]="Hotkeys";
inline constexpr const char* shortcutIds[]={"Decrease","Increase","Reload","Toggle","Panel","Cycle","Defaults"};
inline constexpr const char* padIds[]={"PadDecrease","PadIncrease","PadReload","PadToggle","PadPanel","PadCycle","PadDefaults"};
inline constexpr const char* shortcutTitles[]={"Decrease wind","Increase wind","Reload settings","Compare with Vanilla",
                                              "Open wind panel","Cycle wind mode","Restore wind defaults"};

struct ShortcutProfile {
    Bindings keys=default_bindings();
    PadBindings pads{};
    bool operator==(const ShortcutProfile& other) const {return keys==other.keys && pads==other.pads;}
};

struct MenuChords {
    std::wstring toggle=L"F5", wheel=L"F6";
    std::string padToggle="Back,LeftShoulder", padWheel="Back,RightShoulder";

    static MenuChords read(const fs::path& gameDirectory) {
        MenuChords bindings;
        if (gameDirectory.empty()) return bindings;
        const auto folder=gameDirectory/L"CrimsonModMenu";
        const auto nested=folder/L"CrimsonModMenu"/L"CrimsonModMenu.ini";
        std::error_code ec;
        const auto path=fs::exists(nested,ec) ? nested : folder/L"CrimsonModMenu.ini";
        bindings.toggle=field(path,L"Input",L"ToggleKey",L"F5");
        bindings.wheel=field(path,L"Radial",L"Key",L"F6");
        auto pad=[&](const wchar_t* section,const wchar_t* name,const wchar_t* fallback) {
            const auto value=field(path,section,name,fallback);
            std::string normalized;
            normalize_pad(binding_text(value),normalized);
            return normalized;
        };
        bindings.padToggle=pad(L"Input",L"GamepadToggle",L"Back,LeftShoulder");
        bindings.padWheel=pad(L"Radial",L"GamepadKey",L"Back,RightShoulder");
        const auto enabled=field(path,L"Radial",L"Enabled",L"true");
        if (enabled==L"0" || !_wcsicmp(enabled.c_str(),L"false")) {
            bindings.wheel.clear(); bindings.padWheel.clear();
        }
        return bindings;
    }
    bool owns(const Hotkey& key) const {
        Hotkey parsed;
        return key.key && ((parse_hotkey(toggle,parsed) && parsed==key) ||
                           (parse_hotkey(wheel,parsed) && parsed==key));
    }
};

// All access is serialized by WindMenu. The host borrows the returned descriptors on its callback thread.
class MenuShortcuts {
    using Draft=std::array<std::optional<std::string>,2*ActionCount>;
    ShortcutProfile current_;
    Draft draft_{};
    std::optional<ShortcutProfile> pending_;
    bool repair_=false;
public:
    bool refresh=false;
    std::string notice;
    static int index(const char* id) {
        if (!id) return -1;
        for(int i=0;i<int(ActionCount);++i) {
            if (!std::strcmp(id,shortcutIds[i])) return i;
            if (!std::strcmp(id,padIds[i])) return int(ActionCount)+i;
        }
        return -1;
    }
    void content(CrimsonModTabContent& out,bool valid,bool allowPads) const {
        thread_local std::array<CrimsonModSettingItem,ActionCount*2> rows{};
        thread_local std::array<std::string,ActionCount*2> labels;
        thread_local std::array<CrimsonModSection,2> sections{};
        static const auto defaultLabels=[]{
            std::array<std::string,ActionCount> result{};
            const auto keys=default_bindings();
            for(size_t i=0;i<ActionCount;++i) result[i]=binding_text(keys[i].label);
            return result;
        }();
        const auto& base=pending_ ? *pending_ : current_;
        for(size_t j=0;j<rows.size();++j) {
            const size_t i=j%ActionCount;
            const bool pad=j>=ActionCount;
            auto& item=rows[j]; item={};
            item.key=pad ? padIds[i] : shortcutIds[i]; item.title=shortcutTitles[i];
            item.description=pad ? "Capture a controller combination, then hold Save. Each press runs the action once."
                                 : "Capture a key or chord. Delete clears the shortcut. Hold Save to apply.";
            item.control_type=pad ? CRIMSON_CONTROL_GAMEPAD_BIND : CRIMSON_CONTROL_KEYBIND;
            item.read_only=!valid;
            if (draft_[j]) labels[j]=*draft_[j];
            else if (pad) labels[j]=base.pads[i];
            else if (!base.keys[i].key) labels[j].clear();
            else labels[j]=binding_text(base.keys[i].label);
            item.current_value.type=CRIMSON_VALUE_STRING; item.current_value.str_val=labels[j].c_str();
            item.default_value.type=CRIMSON_VALUE_STRING;
            item.default_value.str_val=pad ? "" : defaultLabels[i].c_str();
        }
        sections[0]={"Keyboard","Keyboard",rows.data(),ActionCount};
        sections[1]={"Controller","Controller",rows.data()+ActionCount,ActionCount};
        out={sections.data(),allowPads?2u:1u};
    }
    bool edited(const char* key,const CrimsonSettingValue* value) {
        const int i=index(key);
        if(i<0 || !value || value->type!=CRIMSON_VALUE_STRING || !value->str_val) return false;
        draft_[i]=value->str_val;
        return true;
    }
    void reset() {
        const auto defaults=default_bindings();
        for (size_t i=0;i<ActionCount;++i) {
            draft_[i]=binding_text(defaults[i].label);
            draft_[ActionCount+i]=std::string{};
        }
    }
    void discard(){draft_={};}
    bool dirty() const {for (const auto& field:draft_) if(field) return true; return false;}
    void snapshot(const CrimsonModConfigEntry& entry) {
        const int i=index(entry.item_key);
        if (i>=0 && draft_[i]) edited(entry.item_key,&entry.value);
    }
    bool save(const MenuChords& reserved) {
        if (!dirty()) return true;
        auto next=pending_.value_or(current_);
        auto reject=[&](std::string message) {
            notice=std::move(message); draft_={}; refresh=true; return false;
        };
        for (size_t i=0;i<ActionCount;++i) {
            if (const auto& value=draft_[i]) {
                const std::wstring wide(value->begin(),value->end());
                if (!parse_hotkey(wide.empty()?L"NONE":wide,next.keys[i]))
                    return reject(std::string(shortcutTitles[i])+": unsupported keyboard shortcut.");
                if (!(next.keys[i]==current_.keys[i]) && reserved.owns(next.keys[i]))
                    return reject(std::string(shortcutTitles[i])+": that key opens Crimson Mod Menu or its wheel.");
            }
            if (const auto& value=draft_[i+ActionCount]) {
                auto& pad=next.pads[i];
                if (!normalize_pad(*value,pad)) return reject(std::string(shortcutTitles[i])+": unsupported controller shortcut.");
                if (!pad.empty() && pad!=current_.pads[i] && (pad==reserved.padToggle || pad==reserved.padWheel))
                    return reject(std::string(shortcutTitles[i])+": that combination opens Crimson Mod Menu or its wheel.");
            }
        }
        for(size_t i=0;i<ActionCount;++i) for(size_t j=0;j<i;++j) {
            if (chord_equal(next.keys[i],next.keys[j]) || (!next.pads[i].empty() && next.pads[i]==next.pads[j]))
                return reject(std::string(shortcutTitles[j])+" and "+shortcutTitles[i]+" share a shortcut.");
        }
        pending_=std::move(next); draft_={}; notice.clear(); refresh=true;
        return true;
    }
    bool sync(Settings& cfg) {
        bool changed=false;
        if (pending_ && cfg.valid) {
            changed=!(pending_->keys==cfg.keys) || pending_->pads!=cfg.pads || !cfg.bindingsOK;
            cfg.keys=std::move(pending_->keys); cfg.pads=std::move(pending_->pads); cfg.bindingsOK=true;
        }
        pending_.reset();
        if(!cfg.valid) discard();
        if (!(current_.keys==cfg.keys) || current_.pads!=cfg.pads || repair_!=!cfg.bindingsOK) {
            current_.keys=cfg.keys; current_.pads=cfg.pads; repair_=!cfg.bindingsOK; refresh=true;
        }
        return changed;
    }
    bool matches_pad(size_t action,const char* binding) const {
        constexpr std::string_view prefix="Gamepad:";
        if (!binding || std::strncmp(binding,prefix.data(),prefix.size())) return false;
        std::string normalized;
        return normalize_pad(binding+prefix.size(),normalized) && !normalized.empty() && normalized==current_.pads[action];
    }
};
}
