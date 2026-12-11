#pragma once
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <string>
#include "hotkeys.hpp"

namespace kilroy {
struct HudState {
    float percent = 10.0f;
    bool enabled = true;
    bool available = true;
    bool startup = false;
    Bindings keys = default_bindings();
    bool keys_enabled = true;
};
void paint_hud(Gdiplus::Graphics& g, const HudState& state);
bool save_hud_preview(const wchar_t* path, const HudState& state);

class Hud {
public:
    using Logger = void (*)(const char*);
    bool init(HINSTANCE module, Logger logger = nullptr);
    void show(float factor, bool enabled, bool available, ULONGLONG now);
    void welcome(float factor, bool enabled, bool available, ULONGLONG now);
    void tick(HWND game, ULONGLONG now);
    void hide();
    void bindings(const Bindings& keys,bool enabled){keys_=keys;keys_enabled_=enabled;}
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
    float displayed_ = 10, target_ = 10;
    bool enabled_ = true, available_ = true, active_ = false;
    bool startup_ = false;
    Bindings keys_ = default_bindings();
    bool keys_enabled_ = true;
    ULONGLONG last_ = 0, began_ = 0, tick_ = 0;
    bool surface(int width, int height);
    void error(const char* operation, DWORD code);
};
}
