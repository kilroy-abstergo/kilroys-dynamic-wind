# Kilroy's Dynamic Wind

**Wind and Weather · Version 1.8.68 · Build 074**

I made this after watching a patch of grass try to leave Pywel on a perfectly sunny afternoon. The tree beside it looked packed too.

Choose how much wind you want on a clear day and let storms build back up. The game keeps control of the weather, gust timing and direction. Kilroy scales the environmental wind strength.

## What's new in Build 074

Smart Adaptive brings the wind back down faster after fast travel or a short break in dry weather readings. This faster transition applies to Classic. Steady and Cinematic keep their usual pace.

Light showers can now feel different from heavy rain. Adaptive uses three matching weather samples to adjust wind strength when precipitation data is available. Snow gets a gentler adjustment. A lift of 100% keeps native wind, and storms still take priority. Weather overrides disable the precipitation adjustment.

Build 074 passed offline tests. In-game confirmation is still needed for travel recovery and precipitation response. The reported fast travel freeze remains under investigation.

## After a cutscene or fast travel

During loading, the game controls the wind. If the wind stays at 100% once you can move, release your keys and tap **F10**. The panel shows what the reader is waiting for. If you changed the shortcut, use your saved binding. The HUD and shortcuts must be enabled.

## Smart Adaptive

With one active weather override in clear, cloudy or foggy conditions, Smart normally checks the player and controller readings for at least three seconds. If a load or a brief gap interrupted stable Smart control, five fresh matching readings over at least one second can shorten that check. Missing or conflicting readings cancel the shortcut. Rain, snow, storms, wind alone and multiple overrides keep this recovery path closed.

Keep your INI. Smart (Adaptive only) is the default on a new install and applies once to profiles from before Build 054. If you saved another policy after that, this update respects it. To choose another policy, open **F5 → Dynamic Wind → Response → Weather overrides** with Crimson Mod Menu and save. That choice persists across restarts. Your wind mode, Calm strength, display settings and shortcuts stay as you set them.

Adaptive can recover from brief weather gaps. The reader pauses briefly after travel requests on 1.0.0.4090. The fast travel hang is still under investigation.

## Try it in a minute

Start outdoors. Tap **F7** or **F8** and watch the little slider. Hold to repeat. Press **Ctrl+F10** to compare with the game's original wind, then press again to return. **F10** opens the full panel.

A fresh Auto profile starts at 15% Manual. With the matching weather reader installed it moves to Adaptive when valid field data arrives. If you're upgrading, your saved mode and percentages carry over.

## Wind that fits your game

- **Adaptive** lets you set the calm baseline. Clouds, fog, rain and snow have their own response controls. Storms can reach full strength.
- **Manual** holds the percentage you choose.
- **Serenity** keeps a light 8% breeze.
- **Vanilla** gives you the original wind for comparison.

## Wind and weather

**A minute of wind at a glance.** F10 plots applied wind in teal and the target in dashed gold. The filter reading stays steady until you reopen the panel. The graph keeps moving.

**Smoother returns.** Large drops after travel, character changes and storms start more gently. The reader has an additional recovery path for character changes on game executable 1.0.0.4014.

**Quieter feedback.** Manual adjustments still show the slider. Ordinary weather changes and successful saves stay quiet. Persistent problems and repeated short faults can show one readable warning.

**More control.** Use native wind yields to every reported override. Gust Guard can soften sustained dry gusts. Wind-only lift lets you tune the pure wind flag, which can also represent dust storms.

## Choose one installation method

Close the game first. Back up your Kilroy binaries and settings outside the game folder. Leave your own INI in place.

- **Manual** · Download Atmosphere. Copy bin64/KilroyDynamicWind.asi beside CrimsonDesert.exe. For Adaptive, merge the full bin64 folder into the game root.
- **Vortex** · Install Atmosphere with the [Crimson Desert extension](https://www.nexusmods.com/site/mods/1746). Choose Core only or Core and Adaptive weather, then enable and deploy.
- **DMM** · Import DMM Core in Mods → Import and enable it under ASI Mods. For Adaptive, extract DMM Reader manually and merge its bin64 folder into the game root. Only the DMM Core ZIP goes into the manager.

If DMM offers Update after import, use it. Its Delete action can remove your settings. Confirm Build 074 in F10. Use one core and a matching reader. Remove the old Kilroy reader when switching to core only.

## What you need

- **Core** · An x64 ASI loader, Microsoft Visual C++ x64 runtime and [CDAL](https://www.nexusmods.com/crimsondesert/mods/4659) with API 10+, the required exports and a matching game database.
- **Adaptive** · The matching reader and [BSX with BSX.Lua](https://www.nexusmods.com/crimsondesert/mods/4660). Use CDAL 0.11.0 with BSX and BSX.Lua 0.9.0, CDAL 0.10.0 with BSX and BSX.Lua 0.8.0, or CDAL 0.9.2 with both at 0.7.2. Enable WorldReady and SnapshotProvider.
- **Optional** · [Crimson Mod Menu](https://www.nexusmods.com/crimsondesert/mods/4701) for F5 settings, HUD layout and controller bindings. Use borderless or windowed mode for the HUD.

## Default shortcuts

- **F7 / F8** · Decrease or increase by five points. In Adaptive this changes Calm.
- **F10** · Open or close the panel.
- **Shift+F10** · Cycle the four wind modes.
- **Ctrl+F10** · Compare with Vanilla and return.
- **Ctrl+Shift+F10** · Restore recommended wind and response settings.
- **F5** · Open Crimson Mod Menu if installed. Save your changes and close F5 before using shortcuts.

## Need a hand?

Try Manual at 5% outdoors. If it settles at 5% but Adaptive stays unavailable, check the reader, BSX and BSX.Lua. If both modes stay at 100%, check the CDAL database and the wind_blocker entry in bin64/KilroyDynamicWind-report.txt.

The mod cannot identify every weather controller. A game event may also produce an override. The percentages show the environmental wind multiplier. Other gameplay effects and achievement behaviour are unverified.

[Source code](https://github.com/kilroy-abstergo/kilroys-dynamic-wind) · [Troubleshooting](https://github.com/kilroy-abstergo/kilroys-dynamic-wind/blob/main/KNOWN_ISSUES.md) · [Report an issue](https://github.com/kilroy-abstergo/kilroys-dynamic-wind/issues)

Made by Kilroy. Thanks to the CDAL, BSX and Crimson Mod Menu teams. OpenAI Codex assisted with implementation, artwork, testing and documentation.
