# Kilroy's Dynamic Wind

**Keep the gusts. Choose their strength.**

Dial wind down while you play, with a textured charcoal-and-gold indicator that appears when needed and fades afterward. Hold F7/F8 to adjust from 0–100%, or use F10 to return to native strength.

**0.1.0-preview.6 · build 006.** Early public preview; read the included validation record for tested coverage.

## Features

- Live 5% adjustments, held-key repeat and saved settings.
- Gust timing remains driven by the game.
- Original animated percentage, gold slider and build label.
- Animated welcome card with version and saved strength; no mouse interaction or focus stealing.
- CDAL gates leave wind unchanged when required functions are unavailable or changed.

## How to use

F7: less. F8: more. Hold to repeat. F10: toggle. F9: reload INI. The game must have focus. Default strength is 10%.

### Change hotkeys / avoid conflicts

1. Open `KilroyDynamicWind.ini` in the game's `bin64` folder, beside `CrimsonDesert.exe`.
2. Find `[Hotkeys]` and change the keys. For example:

```ini
[Hotkeys]
Enabled=1
Decrease=Ctrl+F7
Increase=Ctrl+F8
Reload=Ctrl+F9
Toggle=Ctrl+F10
```

3. Save the INI. Restart the game, or press the **previous Reload key** to apply it. With the defaults still loaded, that means F9; after the example above loads, Reload becomes Ctrl+F9. The HUD shows your chosen bindings.

Use `NONE` to disable one action, such as `Decrease=NONE`. Set `Enabled=0` under `[Hotkeys]` to disable all hotkeys while keeping the saved wind strength. Re-enable in the INI and restart.

Supports F1–F24, A–Z, 0–9, Home/End, Insert/Delete, PageUp/PageDown and arrow names, with optional Ctrl/Alt/Shift combinations. Give every active action a unique combination.

**Another mod using the same key can react at the same time.** If it ignores modifiers, Ctrl+F7 can still trigger its F7 action. Pick a different main key, or disable one binding. This mod cannot automatically detect or reserve another mod's hotkeys.

The welcome banner shows version and saved strength, slides in, stays readable, then slides out. Set `[HUD] StartupBanner=0` to disable just the welcome banner.

## Requirements and installation

Requires **CDAL 0.9.1**, separately installed from https://github.com/cdal-dev/CDAL/releases/tag/v0.9.1, and a working x64 ASI loader. Borderless/windowed mode is required for the desktop HUD.

Exit the game and disable other wind-intensity mods. Install official CDAL beside `CrimsonDesert.exe`, then place our ASI and INI in the same `bin64` folder. Start through Steam and allow roughly 20 seconds. Updating Kilroy's mod? Replace only the ASI to keep settings.

## Scope and compatibility

Scales the game's shared dynamic wind/dust intensity. Dust and other consumers can also be affected; effects from separate weather systems may remain. At 0%, this getter contributes zero intensity. At 100%, it returns its native output.

No save, on-disk game executable, Steam API or achievement edits are made by this mod. **Steam achievement unlocking has not been tested and is not guaranteed.**

An exact CDAL database match and compatible instructions are required. Future patches may need updated CDAL or a new mod build. Other wind mods must stay disabled. Exclusive fullscreen and broad hardware/mod combinations are untested.

## Uninstall

Exit and remove this mod's ASI, INI and log, or reversibly disable it by renaming its ASI to `KilroyDynamicWind.asi.disabled`. Keep shared dependencies if other mods need them. No save restoration is required by this mod's design.

## Credits, source and disclosure

**Kilroy:** concept, direction, gameplay testing and release owner. **OpenAI Codex:** generated implementation, procedural HUD artwork, tests and documentation under Kilroy's direction. Disclosure: **AI-Generated Content**, plus AI-generated page media.

**Ratty123 and CDAL contributors:** https://github.com/cdal-dev/CDAL — required address database and shared hook manager. Applicable source-available license/notices included. **ThirteenAG and contributors:** https://github.com/ThirteenAG/Ultimate-ASI-Loader — optional loader dependency.

Independent implementation. No Calmer Dynamic Wind code, binary or assets are included. Original Kilroy code is MIT licensed: reuse/modification welcome with notices retained. Dependencies keep their own licenses.

For support, supply the build number, game/CDAL versions, display mode/resolution, other wind/overlay mods and relevant `KilroyDynamicWind.log` lines. Review logs for private paths first. This mod makes no network requests.

