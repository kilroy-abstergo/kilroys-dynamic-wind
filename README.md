# Kilroy's Dynamic Wind

**Keep the gusts. Choose their strength.**

An independent Crimson Desert mod with live 0–100% wind adjustment and an original textured charcoal-and-gold HUD. The indicator animates in when you adjust wind, stays visible while a key is held, and fades after release. A separate welcome card slides in once at startup, shows the version and saved strength, then slides out.

**0.1.0-preview.6 · build 006 — early public preview.** See [VALIDATION.md](VALIDATION.md) for tested scope and remaining checks. Compatibility with every patch and mod combination is not guaranteed.

## Requirements

- Crimson Desert for Windows x64 with an exact matching official CDAL database and compatible wind instruction layout.
- [Official CDAL 0.9.1](https://github.com/cdal-dev/CDAL/releases/tag/v0.9.1), installed separately. Its runtime is not bundled.
- A working x64 ASI loader, such as [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases). Keep an existing working loader.
- Microsoft Visual C++ v14 x64 runtime, normally present with the game.
- Borderless/windowed mode for the desktop HUD. Exclusive fullscreen visibility is not supported.

## Install or update

1. Exit the game normally and keep a backup of your existing mod configuration.
2. Disable other wind-intensity mods, including Calmer Dynamic Wind. Keep their files as a backup; do not enable both.
3. Install the unchanged official CDAL runtime as directed by CDAL: `cdal.dll` and its `CDAL` folder beside `CrimsonDesert.exe` in the game's `bin64` folder.
4. Copy our `KilroyDynamicWind.asi` and `KilroyDynamicWind.ini` into `bin64`. **When updating, replace only the ASI to keep your settings.**
5. Start through Steam and allow about 20 seconds for initialization. A welcome card appears once after initialization. Once the game has focus, use F7/F8.

This is a manual installation. Mod-manager installation has not been validated.

## Controls

| Key | Action |
|---|---|
| F7 | Decrease by 5 percentage points; hold to repeat |
| F8 | Increase by 5 percentage points; hold to repeat |
| F9 | Reload the INI and show status |
| F10 | Toggle between the chosen strength and native 100% |

Hotkeys operate only while the game is in the foreground. F7/F8 re-enable the effect. Changes save after releasing the keys; the HUD does not take focus or intercept clicks. It displays the build number for support.

### Change hotkeys and avoid conflicts

The defaults above can be changed in the INI:

```ini
[Hotkeys]
Enabled=1
Decrease=Ctrl+F7
Increase=Ctrl+F8
Reload=Ctrl+F9
Toggle=Ctrl+F10
```

Restart after editing, or press the **previously configured Reload key** to load new settings. The HUD labels update too. Use `NONE` for an individual action, or `Enabled=0` to disable all hotkeys while keeping the saved wind setting active. To re-enable disabled hotkeys, edit the INI and restart.

Supported: F1–F24, A–Z, 0–9, Home, End, Insert, Delete, PageUp, PageDown and arrow names, optionally prefixed with `Ctrl+`, `Alt+`, `Shift+` or combinations. Modifiers must precede one main key. Alt+F4 and Ctrl+Alt+Delete are rejected. Matching uses the exact modifier combination; extra modifiers do not activate our binding.

Duplicate or invalid bindings at startup disable hotkeys and log why. An invalid live reload retains the previous valid bindings, allowing recovery with the old Reload key. Wind strength remains independent of hotkey validity.

These keys are not reserved globally and cannot prevent another mod or the game from responding. If another mod checks F7 without checking modifiers, **Ctrl+F7 may still trigger it**. Choose a different main key or disable the other binding. Automatic detection of another mod's hotkeys is not supported.

## Settings

```ini
[Wind]
Enabled=1
Multiplier=0.10

[HUD]
Enabled=1
StartupBanner=1
```

`Multiplier` uses a decimal point and ranges from `0.00` to `1.00`. The default is 10%. At 100%, the getter returns its native output. At 0%, this shared getter contributes zero intensity; other weather systems may still create motion. `HUD Enabled=0` hides the indicator. Press F9 after editing while the game runs.

`StartupBanner=0` hides only the welcome card. The default card slides in over 0.52 seconds, holds until 4.2 seconds, and slides out over 0.6 seconds. Adjusting wind replaces it immediately with the normal slider. F9 above refers to the default Reload binding.

Invalid values leave effective strength at native 100% and log a reason. F7/F8 can restore a valid setting. If the folder is not writable, changes work for that session but cannot persist; the log reports a save failure.

## Compatibility and limits

The mod scales the shared dynamic wind/dust intensity result. Gust timing still comes from the game. It can also affect dust and other consumers of that value; effects driven by other systems may remain unchanged.

Game addresses come from CDAL. The exact database match, required IDs and expected instructions are checked before the hook is installed. Missing or changed contracts leave wind untouched and log why. Future patches may need a CDAL update or a new mod build. Do not force a failed gate.

No Steam API or achievement edits, save edits, or on-disk game executable patches are made by this mod. **A legitimate Steam achievement unlock has not been tested, so achievement compatibility is not guaranteed.**

Exclusive fullscreen, multi-monitor layouts, alternate DPI settings and every overlay combination have not been validated. Try borderless mode if the HUD is hidden. The native game HUD is not modified.

## Disable, uninstall and recover

- F10 disables scaling and saves the disabled state.
- To disable fully, exit the game and rename the ASI to `KilroyDynamicWind.asi.disabled`.
- To uninstall, exit and remove only this mod's ASI, INI and log. Keep CDAL and the loader if other mods use them.
- No save restoration is required by this mod's design. Keep normal save backups.
- After an update, update CDAL from its official project and check our log for `READY` or `OFF`. Report unsupported builds rather than enabling a conflicting wind mod alongside this one.

## Reporting problems

Include mod version/build, game executable version, CDAL version, display mode/resolution, other wind/overlay mods and relevant `START`, `READY`, `OFF`, `ADJUST` or `HUD ERROR` lines from `KilroyDynamicWind.log`. Review logs for private paths before posting. This mod does not send logs or make network requests.

## Credits and permissions

- **Kilroy:** concept, visual direction, gameplay testing and release owner.
- **OpenAI Codex:** AI-generated implementation, procedural HUD artwork, tests and documentation under Kilroy's direction. Nexus disclosure: **AI-Generated Content** and **AI Media** for the generated page description where supported.
- **Ratty123 and CDAL contributors:** [CDAL](https://github.com/cdal-dev/CDAL), the separate address database and shared hook manager. Its source-available license and notices are included in `licenses/`.
- **ThirteenAG and contributors:** optional Ultimate ASI Loader dependency, distributed by its own project.

Independent implementation, not a fork or update of Calmer Dynamic Wind. No code, binary or assets from that mod are included. Original Kilroy code is **MIT licensed**: reuse and modification are welcome with copyright and license notices retained. This does not relicense dependencies.

See [BUILDING.md](BUILDING.md) and [CHANGELOG.md](CHANGELOG.md).

