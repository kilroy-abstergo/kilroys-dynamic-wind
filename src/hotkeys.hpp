#pragma once
#include <windows.h>
#include <array>
#include <string>
#include <string_view>
#include <utility>

namespace kilroy {
enum Modifier : unsigned {Control=1,Alt=2,Shift=4};
enum Action : size_t {Less,More,Reload,Toggle,ActionCount};
struct Hotkey {int key=0;unsigned modifiers=0;std::wstring label=L"NONE";};
using Bindings=std::array<Hotkey,ActionCount>;
inline Bindings default_bindings(){return {{{VK_F7,0,L"F7"},{VK_F8,0,L"F8"},{VK_F9,0,L"F9"},{VK_F10,0,L"F10"}}};}
inline bool parse_hotkey(std::wstring_view input,Hotkey& output){
    std::wstring value;for(wchar_t c:input)if(c!=L' '&&c!=L'\t'&&c!=L'\r'&&c!=L'\n')value+=c>=L'a'&&c<=L'z'?static_cast<wchar_t>(c-L'a'+L'A'):c;
    if(value==L"NONE"||value==L"OFF"){output={};return true;}
    if(value.empty())return false;
    Hotkey parsed;size_t from=0;
    for(;;){
        const auto plus=value.find(L'+',from);const auto part=value.substr(from,plus==std::wstring::npos?plus:plus-from);
        if(part.empty())return false;
        unsigned modifier=part==L"CTRL"||part==L"CONTROL"?Control:part==L"ALT"?Alt:part==L"SHIFT"?Shift:0;
        if(modifier){if(parsed.key||(parsed.modifiers&modifier))return false;parsed.modifiers|=modifier;}
        else {
            if(parsed.key||plus!=std::wstring::npos)return false;
            if(part.size()==1&&((part[0]>=L'A'&&part[0]<=L'Z')||(part[0]>=L'0'&&part[0]<=L'9')))parsed.key=part[0];
            else if(part[0]==L'F'&&part.size()>=2&&part.size()<=3){
                int n=0;for(size_t i=1;i<part.size();++i){if(part[i]<L'0'||part[i]>L'9')return false;n=n*10+part[i]-L'0';}
                if(n<1||n>24)return false;parsed.key=VK_F1+n-1;
            }else {
                const std::pair<const wchar_t*,int> names[]={{L"HOME",VK_HOME},{L"END",VK_END},{L"INSERT",VK_INSERT},{L"DELETE",VK_DELETE},{L"PAGEUP",VK_PRIOR},{L"PAGEDOWN",VK_NEXT},{L"UP",VK_UP},{L"DOWN",VK_DOWN},{L"LEFT",VK_LEFT},{L"RIGHT",VK_RIGHT}};
                for(const auto& name:names)if(part==name.first){parsed.key=name.second;break;}
                if(!parsed.key)return false;
            }
            parsed.label.clear();
            if(parsed.modifiers&Control)parsed.label+=L"Ctrl+";
            if(parsed.modifiers&Alt)parsed.label+=L"Alt+";
            if(parsed.modifiers&Shift)parsed.label+=L"Shift+";
            parsed.label+=part;
        }
        if(plus==std::wstring::npos)break;from=plus+1;
    }
    if(!parsed.key)return false;
    if((parsed.key==VK_F4&&(parsed.modifiers&Alt))||(parsed.key==VK_DELETE&&(parsed.modifiers&(Control|Alt))==(Control|Alt)))return false;
    output=std::move(parsed);return true;
}
inline bool unique_bindings(const Bindings& bindings){
    for(size_t i=0;i<bindings.size();++i)for(size_t j=i+1;j<bindings.size();++j)
        if(bindings[i].key&&bindings[i].key==bindings[j].key&&bindings[i].modifiers==bindings[j].modifiers)return false;
    return true;
}
inline bool chord_active(const Hotkey& key,bool primary_down,unsigned held_modifiers,bool focused,bool enabled) noexcept {
    return enabled&&focused&&key.key!=0&&primary_down&&key.modifiers==held_modifiers;
}
struct KeyRepeat {
    bool was=false;ULONGLONG repeat=0;
    bool press(bool down,ULONGLONG now,bool repeating=false) noexcept {
        bool fire=down&&!was;
        if(fire)repeat=now+350;
        else if(down&&repeating&&now>=repeat){fire=true;repeat=now+100;}
        was=down;return fire;
    }
};
}
