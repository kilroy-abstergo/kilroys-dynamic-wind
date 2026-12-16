#pragma once
#include "settings.hpp"
#include "cmm_sdk/crimson_mod_menu_api.h"
#include <optional>
#include <cstring>
#include <utility>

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
    std::array<uint64_t,2*ActionCount> draftRevision_{}, reloadRevision_{};
    std::optional<ShortcutProfile> pending_;
    std::array<bool,2*ActionCount> invalid_{}, savedFields_{};
    bool repair_=false;
    static std::string conflict(const ShortcutProfile& next){
        for(size_t i=0;i<ActionCount;++i) for(size_t j=0;j<i;++j) {
            if(chord_equal(next.keys[i],next.keys[j]) || (!next.pads[i].empty() && next.pads[i]==next.pads[j]))
                return std::string(shortcutTitles[j])+" and "+shortcutTitles[i]+" share a shortcut.";
        }
        return {};
    }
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
            for(size_t i=0;i<ActionCount;++i) if(keys[i].key)result[i]=binding_text(keys[i].label);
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
    bool edited(const char* key,const CrimsonSettingValue* value,bool allowPads) {
        const int i=index(key);
        if(i<0 || (!allowPads && i>=int(ActionCount)))return false;
        ++draftRevision_[i];
        invalid_[i]=!value || value->type!=CRIMSON_VALUE_STRING || !value->str_val ||
                    strnlen(value->str_val,256)>=256;
        if(invalid_[i]){draft_[i].reset();return false;}
        draft_[i]=value->str_val;
        return true;
    }
    void reset(bool allowPads) {
        invalid_={};
        const auto defaults=default_bindings();
        for (size_t i=0;i<ActionCount;++i) {
            ++draftRevision_[i];
            draft_[i]=defaults[i].key?binding_text(defaults[i].label):std::string{};
            if(allowPads) {
                ++draftRevision_[ActionCount+i];
                draft_[ActionCount+i]=std::string{};
            }
        }
    }
    void mark_reload(){reloadRevision_=draftRevision_;}
    void finish_reload(){
        for(size_t i=0;i<draft_.size();++i)if(draftRevision_[i]==reloadRevision_[i]){
            draft_[i].reset();invalid_[i]=false;
        }
    }
    void discard(){draft_={};invalid_={};}
    bool invalid() const {return std::any_of(invalid_.begin(),invalid_.end(),[](bool v){return v;});}
    bool dirty() const {for (const auto& field:draft_) if(field) return true; return false;}
    bool snapshot(const CrimsonModConfigEntry& entry,bool allowPads,std::array<bool,2*ActionCount>& seen) {
        const int i=index(entry.item_key);
        if(i<0 || !draft_[i])return true;
        if(seen[i])return entry.value.type==CRIMSON_VALUE_STRING && entry.value.str_val &&
            !std::strncmp(entry.value.str_val,draft_[i]->c_str(),draft_[i]->size()+1);
        seen[i]=true;
        return edited(entry.item_key,&entry.value,allowPads);
    }
    void forget_edits() {
        discard(); pending_.reset(); savedFields_={}; notice.clear(); refresh=true;
    }
    Draft take_draft(){return std::exchange(draft_,Draft{});}
    bool save(const MenuChords& reserved,const Draft& batch) {
        auto next=pending_.value_or(current_);
        auto reject=[&](std::string message) {
            notice=std::move(message); refresh=true; return false;
        };
        for (size_t i=0;i<ActionCount;++i) {
            if (const auto& value=batch[i]) {
                const std::wstring wide(value->begin(),value->end());
                if (!parse_hotkey(wide.empty()?L"NONE":wide,next.keys[i]))
                    return reject(std::string(shortcutTitles[i])+": unsupported keyboard shortcut.");
                if (i==Reload && retired_reload(next.keys[i]))
                    return reject("Reload is optional. Clear the binding or choose a different key.");
                if (!(next.keys[i]==current_.keys[i]) && reserved.owns(next.keys[i]))
                    return reject(std::string(shortcutTitles[i])+": that key opens Crimson Mod Menu or its wheel.");
            }
            if (const auto& value=batch[i+ActionCount]) {
                auto& pad=next.pads[i];
                if (!normalize_pad(*value,pad)) return reject(std::string(shortcutTitles[i])+": unsupported controller shortcut.");
                if (!pad.empty() && pad!=current_.pads[i] && (pad==reserved.padToggle || pad==reserved.padWheel))
                    return reject(std::string(shortcutTitles[i])+": that combination opens Crimson Mod Menu or its wheel.");
            }
        }
        if(auto issue=conflict(next);!issue.empty())return reject(std::move(issue));
        for(size_t i=0;i<batch.size();++i)if(batch[i])savedFields_[i]=true;
        pending_=std::move(next); notice.clear(); refresh=true;
        return true;
    }
    // A disk reload may have completed after Save but before the worker's
    // next sync. Preserve every unedited key from that new profile.
    bool same_controls(const Settings& cfg) const {
        return current_.keys==cfg.keys && current_.pads==cfg.pads && repair_==!cfg.bindingsOK;
    }
    bool merge_profile(const Settings& cfg) {
        if(!pending_ || !cfg.valid || same_controls(cfg))return true;
        for(size_t i=0;i<ActionCount;++i){
            if(!savedFields_[i])pending_->keys[i]=cfg.keys[i];
            if(!savedFields_[i+ActionCount])pending_->pads[i]=cfg.pads[i];
        }
        auto issue=cfg.bindingsOK ? conflict(*pending_) : "Check the updated INI shortcuts before saving.";
        if(issue.empty())return true;
        pending_.reset();savedFields_={};refresh=true;
        notice=std::move(issue);
        return false;
    }
    bool sync(Settings& cfg) {
        bool changed=false;
        if (pending_ && cfg.valid) {
            changed=!(pending_->keys==cfg.keys) || pending_->pads!=cfg.pads || !cfg.bindingsOK;
            cfg.keys=std::move(pending_->keys); cfg.pads=std::move(pending_->pads); cfg.bindingsOK=true;
        }
        pending_.reset();savedFields_={};
        if(!cfg.valid) discard();
        if (!same_controls(cfg)) {
            current_.keys=cfg.keys; current_.pads=cfg.pads; repair_=!cfg.bindingsOK; refresh=true;
        }
        return changed;
    }
    bool matches_pad(size_t action,const char* binding) const {
        constexpr std::string_view prefix="Gamepad:";
        if (action>=ActionCount || !binding || std::strncmp(binding,prefix.data(),prefix.size())) return false;
        if (pending_ && pending_->pads[action]!=current_.pads[action]) return false;
        std::string normalized;
        return normalize_pad(binding+prefix.size(),normalized) && !normalized.empty() && normalized==current_.pads[action];
    }
};
}
