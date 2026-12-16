#pragma once
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <string>
#include <memory>
#include "hotkeys.hpp"
#include "hud_motion.hpp"
#include "wind_display.hpp"
#include "wind_monitor.hpp"
#include "panel_motion.hpp"

namespace kilroy {
struct HudState {
    WindDisplay wind;
    bool startup = false;
    Bindings keys = default_bindings();
    bool keys_enabled = true;
    bool panel = false;
    PanelFrame motion{};
    const WindTimeline* timeline=nullptr;
    HudAlert alert{};
    OverrideState control=OverrideState::Unknown;
    unsigned overrides=0;
    HealthView health{};
};
// Empty unless the damaged startup profile has a verified recovery option.
std::wstring backup_action(const HudState& state);
void paint_hud(Gdiplus::Graphics& g, const HudState& state);
bool save_hud_preview(const wchar_t* path, const HudState& state);

// A retained, offscreen GDI surface. A resize does not discard the current
// bitmap until Windows has selected its replacement successfully.
class HudSurface {
    HDC dc_=nullptr;
    HBITMAP bitmap_=nullptr;
    HGDIOBJ previous_=nullptr;
    BYTE* pixels_=nullptr;
    int width_=0,height_=0;
    bool panelReady_=false,wideReady_=false;
    // Single, size-bounded backing plate. No cached GDI handles survive shutdown.
    std::unique_ptr<BYTE[]> base_;
    bool panelBase_=false;
public:
    HudSurface()=default;
    HudSurface(const HudSurface&)=delete;
    HudSurface& operator=(const HudSurface&)=delete;
    ~HudSurface();
    bool fits(int w,int h) const {return pixels_ && width_==w && height_==h;}
    bool resize(int w,int h);
    bool paint(const HudState& state);
    // Below one third scale the antialiased glyphs and nearby labels can
    // share physical pixels. Use a fresh complete frame at these tiny sizes.
    bool can_animate() const noexcept {
        return panelReady_ && 3*width_>=panelWidth && 3*height_>=panelHeight;
    }
    bool animate(const WindDisplay& wind,const PanelFrame& motion);
    // At smaller scales a glyph can straddle the gap between the key
    // hints and the graph. Fall back to the complete frame for those.
    bool can_refresh() const noexcept {
        return panelReady_ && panelBase_ && base_ && 4*width_>=3*panelWidth && 4*height_>=3*panelHeight;
    }
    bool refresh(const HudState& state,bool chart,bool health);
    HDC dc() const {return dc_;}
    const BYTE* pixels() const {return pixels_;}
};

// Keep the full reading for diagnostics and the API. Only a change that
// can affect the HUD needs another GDI+ paint. Manual, Serenity and Vanilla
// show the pause state, not the field mask or weather art. Adaptive shows
// the classified weather and distinguishes unknown flags from a zero mask.
inline bool same_hud_content(const WindDisplay& a,const WindDisplay& b){
    if(a.field==b.field)return a==b;
    if(a.mode!=b.mode)return false;
    if(a.mode==Mode::Adaptive){
        if(a.field.kind!=b.field.kind || a.field.status!=b.field.status ||
           bool(a.field.mask)!=bool(b.field.mask))return false;
    }else if((a.field.status==FieldStatus::Paused)!=(b.field.status==FieldStatus::Paused))return false;
    auto shown=a;
    shown.field=b.field;
    return shown==b;
}

// The instrument panel follows live weather. Its filter row is one
// timestamped observation by context (opening F10), including a quiet input.
struct FilterSnapshot {
    HealthView value{};
    bool held=false;
    void observe(const HealthView& sample) noexcept {
        if(!held){value=sample;held=true;}
    }
    void close() noexcept {held=false;}
};
class Hud {
public:
    ~Hud();
    using Logger = void (*)(const char*);
    bool init(HINSTANCE module, Logger logger = nullptr);
    void show(ULONGLONG now);
    void welcome(ULONGLONG now);
    void tick(HWND game, ULONGLONG now);
    void hide();
    bool visible() const noexcept {return shown_;}
    bool slider_active() const noexcept {return active_ && !panel_ && !startup_ && !alert_;}
    void presentation(const WindDisplay& wind, bool panel,const HudOptions& options={}){
        if(options!=options_){
            if(options.quality!=options_.quality){cadence_.reset();clock_.pause();sky_.reset();}
            if(options.cinematic!=options_.cinematic || options.quality!=options_.quality || options.precipitation!=options_.precipitation ||
               options.lightning!=options_.lightning || options.aura!=options_.aura)redraw_=true;
            options_=options;
        }
        if (!redraw_ && (panel != panel_ || !same_hud_content(wind,wind_))) redraw_ = true;
        wind_ = wind; panel_ = panel;
    }
    // The HUD and monitor run synchronously on the same worker.
    void monitor(const Monitor& m,HudAlert alert){
        if(alert_ && !alert && !panel_)dismiss();
        if(panel_){
            chartDirty_|=!(alert_==alert) || (!alert && (timelineVersion_!=m.timeline.version ||
                         control_!=m.controller.state || overrides_!=m.controller.count));
            if(!snapshot_.held)redraw_=true;
            snapshot_.observe(m.health);
        }else if(!(alert_==alert))redraw_=true;
        timeline_=&m.timeline;timelineVersion_=m.timeline.version;alert_=alert;
        control_=m.controller.state;overrides_=m.controller.count;
    }
    void dismiss(){snapshot_.close();active_=false;hide();}
    void bindings(const Bindings& keys,bool enabled){keys_=keys;keys_enabled_=enabled;redraw_=true;}
private:
    HWND window_ = nullptr;
    HWND owner_ = nullptr;
    Logger logger_ = nullptr;
    bool reported_ = false;
    DWORD last_error_ = 0;
    HINSTANCE module_ = nullptr;
    DPI_AWARENESS_CONTEXT previousDpi_ = nullptr;
    ULONG_PTR gdiplus_ = 0;
    HudSurface surface_;
    PanelClock clock_;
    SkyClock sky_;
    HudRetry retry_;
    WindDisplay wind_;
    const WindTimeline* timeline_=nullptr;
    uint64_t timelineVersion_=0;
    HudAlert alert_{};
    OverrideState control_=OverrideState::Unknown;
    unsigned overrides_=0;
    FilterSnapshot snapshot_{};
    bool active_ = false;
    bool startup_ = false;
    bool panel_=false,shown_=false;
    bool redraw_=true,chartDirty_=false;
    HudLayout previousLayout_{};
    HudOptions options_{};
    HudCadence cadence_{};
    float initialAlpha_=0,presentedAlpha_=0;
    Bindings keys_ = default_bindings();
    bool keys_enabled_ = true;
    ULONGLONG last_ = 0, began_ = 0;
    static LRESULT CALLBACK window_proc(HWND,UINT,WPARAM,LPARAM);
    bool create_window();
    void shutdown();
    void failed(ULONGLONG now,const char* operation,DWORD code);
};
}
