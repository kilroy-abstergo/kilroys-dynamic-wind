#pragma once
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <string>
#include "hotkeys.hpp"
#include "wind_display.hpp"

namespace kilroy {
struct HudState {
    WindDisplay wind;
    bool startup = false;
    Bindings keys = default_bindings();
    bool keys_enabled = true;
    bool panel = false;
};
void paint_hud(Gdiplus::Graphics& g, const HudState& state);
bool save_hud_preview(const wchar_t* path, const HudState& state);

class Hud {
public:
    using Logger = void (*)(const char*);
    bool init(HINSTANCE module, Logger logger = nullptr);
    void show(ULONGLONG now);
    void welcome(ULONGLONG now);
    void tick(HWND game, ULONGLONG now);
    void hide();
    void presentation(const WindDisplay& wind, bool panel){
        if (!(wind == wind_) || panel != panel_) redraw_ = true;
        wind_ = wind; panel_ = panel;
    }
    void dismiss(){active_=false;hide();}
    void bindings(const Bindings& keys,bool enabled){keys_=keys;keys_enabled_=enabled;redraw_=true;}
private:
    HWND window_ = nullptr;
    HWND owner_ = nullptr;
    Logger logger_ = nullptr;
    bool reported_ = false;
    DWORD last_error_ = 0;
    HDC dc_ = nullptr;
    HBITMAP bitmap_ = nullptr;
    HGDIOBJ previous_ = nullptr;
    void* pixels_ = nullptr;
    ULONG_PTR gdiplus_ = 0;
    int width_ = 0, height_ = 0;
    WindDisplay wind_;
    bool active_ = false;
    bool startup_ = false;
    bool panel_=false,shown_=false;
    bool redraw_=true;
    RECT previousClient_{};POINT previousOrigin_{};
    Bindings keys_ = default_bindings();
    bool keys_enabled_ = true;
    ULONGLONG last_ = 0, began_ = 0;
    bool surface(int width, int height);
    void error(const char* operation, DWORD code);
};
}
