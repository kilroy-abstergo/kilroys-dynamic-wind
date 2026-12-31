# Kilroy's Dynamic Wind

**Version 1.8.68 · Build 074 · Crimson Desert · Windows x64**

Set a breeze for clear days and let the wind build as a storm rolls in. Crimson Desert still decides when the weather changes, which way the wind blows and when a gust arrives. Kilroy scales the strength of the game's environmental wind.

[Download on Nexus Mods](https://www.nexusmods.com/crimsondesert/mods/4865?tab=files) · [GitHub release](https://github.com/kilroy-abstergo/kilroys-dynamic-wind/releases/latest) · [Release notes](RELEASE-NOTES.md) · [Troubleshooting](KNOWN_ISSUES.md)

![F10 wind panel with the last minute of applied and target wind](docs/images/KDW-044-Timeline.png)

*Build 044 panel rendered with simulated readings.* [Settings guide](FEATURES.md) · [Build from source](BUILDING.md) · [Changes since Build 019](CHANGELOG.md)

## What's new in Build 074

Smart Adaptive brings the wind back down faster after fast travel or a short break in dry weather readings. This faster transition applies to Classic. Steady and Cinematic keep their usual pace.

Light showers can now feel different from heavy rain. Adaptive uses three matching weather samples to adjust wind strength when precipitation data is available. Snow gets a gentler adjustment. A lift of 100% keeps native wind, and storms still take priority. Weather overrides disable the precipitation adjustment.

Build 074 passed offline tests. In-game confirmation is still needed for travel recovery and precipitation response. The reported fast travel freeze remains under investigation.

## After a cutscene or fast travel

During loading, the game controls the wind. If the wind stays at 100% once you can move, release your keys and tap **F10**. The panel shows what the reader is waiting for. If you changed the shortcut, use your saved binding. The HUD and shortcuts must be enabled.

## Smart Adaptive

With one active weather override in clear, cloudy or foggy conditions, Smart normally checks the player and controller readings for at least three seconds. If a load or a brief gap interrupted stable Smart control, five fresh matching readings over at least one second can shorten that check. Missing or conflicting readings cancel the shortcut. Rain, snow, storms, wind alone and multiple overrides keep this recovery path closed.

Keep your INI. Smart (Adaptive only) is the default on a new install and applies once to profiles from before Build 054. If you saved another policy after that, this update respects it. To choose another policy, open **F5 → Dynamic Wind → Response → Weather overrides** with Crimson Mod Menu and save. That choice persists across restarts. Your wind mode, Calm strength, display settings and shortcuts stay as you set them.

## Choose your download

| How you install mods | Download | What to install |
| --- | --- | --- |
| Manual | **Atmosphere** | Copy `bin64/KilroyDynamicWind.asi` beside `CrimsonDesert.exe`. For Adaptive, merge the entire `bin64` folder into the game root. |
| Vortex | **Atmosphere** | Use [the Crimson Desert extension](https://www.nexusmods.com/site/mods/1746). Install from file, choose **Core only** or **Core and Adaptive weather**, enable and deploy. |
| Definitive Mod Manager | **DMM Core** | Use **Mods → Import**. In **ASI Mods**, enable KilroyDynamicWind in the default `bin64` folder. |
| Adaptive with DMM | **DMM Reader** in addition to DMM Core | Unzip the Reader manually and merge its `bin64` folder into the game root. Only the Core ZIP goes into DMM. |

**Use one core.** Close the game and back up the Kilroy binaries, `bin64/KilroyDynamicWind.ini` and its `.lastgood` copy outside the game folder before upgrading. Leave your settings in place. The example INI is for reference. DMM may offer a separate **Update** action after import. Use it if offered, then confirm Build 074 in F10. DMM's **Delete** action can remove your INI.

### Requirements

- **All modes** need a working x64 ASI loader, Microsoft Visual C++ x64 runtime and [CDAL](https://www.nexusmods.com/crimsondesert/mods/4659) with API 10+, the required exports and the database matching your game executable.
- **Adaptive** also needs Build 074's `bin64/BSX/plugins/KilroyWindWeather.dll` and [BSX with BSX.Lua](https://www.nexusmods.com/crimsondesert/mods/4660). Use CDAL 0.11.0 with BSX and BSX.Lua 0.9.0, CDAL 0.10.0 with BSX and BSX.Lua 0.8.0, or CDAL 0.9.2 with both at 0.7.2. Enable WorldReady and SnapshotProvider.
- **Optional** [Crimson Mod Menu](https://www.nexusmods.com/crimsondesert/mods/4701) adds live settings and controller bindings. Use borderless or windowed mode for the HUD.

## Your first minute in Pywel

1. Load a save outdoors. Press **F10** to check the mode and applied wind. A new Auto profile starts at 15% Manual and selects Adaptive when the first supported weather reading arrives. Upgrades keep your existing mode.
2. Close F10 and tap **F7** or **F8**. Hold to repeat. The small slider shows the new setting and fades after release. Adaptive adjusts the calm baseline, so cloudy weather can still lift the target above it.
3. Press **Ctrl+F10** to compare with the game's normal wind. Press again to return to your previous setting. Changes save automatically after you finish adjusting.

| Default key | Action |
| --- | --- |
| F7 / F8 | Lower / raise by five percentage points. Adjusting from Serenity or Vanilla selects Manual. |
| F10 | Open or close the wind panel. |
| Shift+F10 | Cycle Adaptive, Manual, Serenity and Vanilla. |
| Ctrl+F10 | Compare with Vanilla and return. Follow the on-screen instructions if a settings backup is offered instead. |
| Ctrl+Shift+F10 | Restore recommended wind and response settings with Auto. Keeps display preferences and bindings. |
| F5 with Crimson Mod Menu | Change wind, response, hotkeys and HUD preferences. Save, then close the menu before using shortcuts. |

**Manual** holds your selected percentage. **Serenity** sets a gentle 8%. **Vanilla** returns to native strength. **Adaptive** responds to field weather and lets storms reach 100%. If usable field data disappears, Adaptive yields to native wind until it can resume.

![Compact slider shown while adjusting Adaptive Calm](docs/images/KDW-044-Adjustment.png)

## Read the wind

F10 shows the last **60 seconds**. Teal shows the applied multiplier and dashed gold shows the target. A gap marks unavailable data. The percentage describes how much of the game's wind passes through the filter. It is independent of wind direction and physical speed.

**Filter at open** takes a snapshot when the panel opens. Reopen F10 for a fresh reading. The graph keeps moving. Ordinary changes stay quiet. A confirmed fault can temporarily replace the graph with an explanation.

In **F5 → Response**, try **Steady** for slower changes, **Follow cloud cover** for a gradual dry-weather response, or **Gust Guard** to soften sustained dry gusts. If you want to yield even when dry readings agree, select **Use native wind**. A game event can also cause an override.

## Remove or roll back

Close the game. Disable the managed core or remove `bin64/KilroyDynamicWind.asi`. Remove the separate Kilroy reader from `bin64/BSX/plugins` if installed. Leave shared loaders and frameworks in place. Restore the previous matching core and reader together with your saved INI to roll back.

[Report a problem](https://github.com/kilroy-abstergo/kilroys-dynamic-wind/issues) · [Source and build guide](BUILDING.md)

Made by Kilroy. OpenAI Codex assisted with implementation, artwork, testing and documentation. Original work is licensed under the [MIT License](LICENSE). Third-party notices are included.
