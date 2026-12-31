## 1.8.68 | Build 074 | 31 December 2026

- Smart Adaptive can recover sooner after a brief gap in matching dry weather readings.
- Classic transitions settle faster after verified fast travel and dry weather recovery. Steady and Cinematic keep their selected pace.
- Light rain and snow can soften wind when the reader confirms precipitation. Full lift and native storm wind are preserved.
- Fixed an F10 chart redraw issue at some display scales.
- The support report separates startup waiting from lost weather data and records precipitation tracking.
- No new settings. Keep your INI and update the core and reader together.

## 1.8.67 | Build 073 | 22 December 2026

- Smart Adaptive can resume after five matching dry readings over at least one second when loading interrupts stable wind control. The usual check takes at least three seconds.
- Smoother changes between clear skies, clouds and fog reduce brief jumps to 100% when player and controller readings agree.
- The reader discards old readings after a long frame gap and spaces out failed checks during travel.
- F10 gives more detail about delayed readings, multiple overrides and mismatched reader versions.
- The support report records the five most recent interruptions and counts faster recoveries after loading.

## 1.8.61 | Build 067 | 19 December 2026

- Smart Adaptive eases back to the game's wind if an established pair of dry readings is late. A fresh matching pair can restore scaling without a full restart after a short delay.
- A new scene, player change, rain, loading or lost control still cancels the shortcut. Keep the matching reader installed for recovery after travel.
- F10 and the support report help identify when scaling paused. Keep your existing INI.
- The reported fast travel freeze still needs a live retest.

## 1.8.59 | Build 065 | 19 December 2026

- F10 can show the cause of a pause without changing settings. Long pauses leave a reason and duration in the local report.
- Smart keeps scaling through a late frame of up to 525 ms when both readings confirm the same dry field with a single override. A missing player field still has a 300 ms limit.
- Added a guarded travel check for BSX installations where the after-request event is unavailable. A real save or title still waits for world readiness.
- Update the core and Adaptive reader together. Keep your INI. Live verification of the reported fast travel freeze remains open.

## 1.8.56 | Build 062 | 19 December 2026

- The panel key can show a read-only reason while normal wind controls are paused. A held key cannot change settings on return.
- Added guarded recovery on the BSX-only reader path for a missed movie return or a travel request that left the selector unchanged. Four fresh player and controller readings must agree. An elapsed timer alone cannot restore control.
- The report keeps the duration and last observed reason for a long pause. No automatic popups during loads.
- Update both the core and Adaptive reader. Keep your INI and saved Weather overrides preference. Live verification of mission travel and the separate hang report remains open.

# Changelog

## 1.8.49 | Build 055

- Smart can bring Adaptive back from 100% wind when a single override persists in dry weather. It waits for at least three seconds of matching readings. It never clears the override.
- Smart is on by default for new and existing profiles. The switch happens once. Save a different Weather overrides choice in F5 and it stays selected.
- Adaptive can bridge brief gaps in player weather using recent matching controller readings. Classic recovers faster after a reader interruption.
- F10 explains when wind is at full strength or Smart is checking an override. Confirmed faults can replace Initializing. Loading, menus and repeated warnings are handled more quietly.
- On game build 1.0.0.4090 the reader pauses briefly after a travel request. A fast travel hang remains under investigation.
- Added checks for CDAL 0.10.0 with BSX and BSX.Lua 0.8.0 and for mismatched components. The previous 0.9.2 and 0.7.2 combination was also tested offline.

## 1.8.42 | Build 048

- Adaptive can recover a missing player weather reading after three matching BSX weather samples over at least half a second. It waits for player control and respects loading screens, cutscenes and active weather overrides.
- F10 and the local report now identify BSX Safe Mode, an inactive BSX loader and disabled WorldReady or SnapshotProvider settings. A temporary startup marker alone does not trigger a Safe Mode warning.
- Patch diagnostics distinguish missing CDAL game data from pending BSX support and suggest the next step.
- Wind shortcuts now check modifier keys only when a bound key is down, reducing unnecessary Shift polling during travel.

## 1.8.40 | Build 046

- Adaptive Calm responds faster when you adjust it with F7/F8, a mapped controller button or the F5 slider. Automatic weather changes keep their usual pace.
- Sudden gusts ease in during sunny, cloudy and foggy weather. Sustained wind can still reach full strength. If you use Gust Guard, your chosen setting takes precedence.
- Added a short local log of wind readings after Adaptive adjustments to help diagnose delayed gusts.

## 1.8.38 · Build 044

### Since the Living HUD release on Nexus

- Added a 60-second timeline to both F10 layouts. Teal tracks the applied multiplier. Dashed gold shows the target. Event markers help explain gaps and handoffs.
- Added Smart override handling for Adaptive, output checks against paired wind readings, and automatic checks for recovery after an interruption.
- Added a fallback for a stalled character handoff on game executable 1.0.0.4014. Loads, death and cutscenes keep their protections.
- Eased large drops when returning from travel, a switch or a storm. A new storm can still interrupt the return immediately.
- Added optional Wind-only lift and Gust Guard. Improved behaviour when cloud readings fluctuate or a frame is delayed.
- Restored compact feedback for manual adjustments. Kept the filter snapshot steady. Reduced startup and routine notifications. Confirmed warnings remain readable and repeated short faults can produce a single alert.
- Added diagnostics for a ready world with an unavailable weather provider, and for an installed reader that never sends frames.

### For players upgrading from the previous GitHub release

- Build 035 introduced the illustrated Living HUD with detailed and wide layouts, configurable placement, scale, opacity, quality and effects.
- Adaptive gained optional dry-weather cloud tracking, a sunny breeze, a cloud-front response and a rain-arrival gust.
- Settings gained a checked recovery copy. The factory Reload shortcut is now unassigned. Existing custom bindings can be reviewed in the Hotkeys tab.

## 1.5.29 · Build 035 · Nexus

The Living HUD release brought the updated artwork, layout controls and weather response options to Nexus. See the [Build 044 guide](README.md) for current installation instructions.

## 1.3.13 · Build 019 · 13 December 2026

- Fixed the CDAL 0.9.2 version check that could leave wind at 100% with KDW-E201. CDAL 0.9.1 remains supported.
- Added adjustable cloud, fog, rain and snow response, three transition speeds and an optional handoff to detected weather overrides.
- Restored Auto after a Vanilla comparison and improved handling of stale weather samples.
- Added F10 diagnostics, a read-only wind API and separate DMM Core and DMM Reader downloads.

## 1.2.09 · Build 015

Added the Hotkeys tab, controller bindings, shortcut conflict checks and icons for both wind sliders.

## 1.1.05 · Build 011

Published the Atmosphere package and a versioned source snapshot.

## 0.1.0-preview.6 — build 006 — 2026-12-11

- Add configurable hotkeys, Ctrl/Alt/Shift combinations and per-action `NONE`.
- Add global hotkey disable without disabling the saved wind setting.
- Match exact modifier state; reject duplicate/invalid or reserved bindings.
- Retain previous valid bindings after a bad live reload so the reload key can recover.
- Show configured controls on the slider and welcome card.
- Add parser, collision, focus, modifier and hold-repeat checks.

## 0.1.0-preview.5 — build 005 — 2026-12-11

- Replace the brief startup slider with an animated welcome card: “You're running Kilroy's Dynamic Wind”.
- Show version/build and saved wind percentage, with smooth slide-in and slide-out.
- Keep the normal slider for adjustments; hotkeys interrupt the welcome card immediately.
- Add optional `StartupBanner=0` and animation timing/alpha tests.
- Installed and observed the welcome card in the game at 5120×1440 with saved 30% strength.

## 0.1.0-preview.4 — build 004 — 2026-12-11

Private intermediate build; superseded before installation.

- Hide the indicator during startup; show it only for wind hotkeys.
- Initialize the HUD after startup delay so its window has a responsive message loop.
- Parse/save settings independently of the game's numeric locale.
- Show build number on HUD; retain embedded version metadata and startup logging.
- Add portable CMake build, MIT license for original code and release documentation.

## 0.1.0-preview.3 — build 003 — 2026-12-11

- Fix initially invisible HUD with explicit topmost/owner handling and dedicated thread DPI context. User confirmed visibility.
- Check surface allocation and layered-window errors; log presentation diagnostics.
- Test actual alpha pixels at four HUD sizes.
- Begin explicit Windows file version and build numbering.

## 0.1.0-preview.2 — build 002 — 2026-12-11

- Replace refused mid-hooks with original register-preserving result filter through CDAL.
- Add real assembly ABI probe.
- Confirm live scaling, held-key repeat, saved settings and F10 toggle in game.

## 0.1.0-preview.1 — build 001 — 2026-12-11

- Initial private prototype and original HUD design.
- Refused wind hooks stayed off safely. Not a public release.
