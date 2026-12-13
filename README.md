# Kilroy's Dynamic Wind

**The Atmosphere Update · v1.3.13 · Build 019 · Windows x64**

Set a calmer baseline for clear days, let storms pick up or choose one fixed wind strength. The game still decides when gusts arrive and which way they blow. Press **F10** to see the target and applied strength.

[Download Build 019](https://github.com/kilroy-abstergo/kilroys-dynamic-wind/releases/tag/v1.3.13) · [Nexus Mods](https://www.nexusmods.com/crimsondesert/mods/4865?tab=files) · [Release notes](RELEASE-NOTES.md) · [Build from source](BUILDING.md)

## Which file do I need?

| Installation | Download | What to do |
| --- | --- | --- |
| Manual or Vortex | **Atmosphere (Build 019)** | Includes the core and Adaptive reader. For Vortex, choose the components in the installer. |
| Definitive Mod Manager | **DMM Core (Build 019)** | Use Mods → Import and enable the ASI. |
| Adaptive with DMM | **DMM Reader (Build 019)** | Add this alongside DMM Core. Merge its `bin64` folder into the game root manually. |

Choose a single core. Close the game and back up `bin64/KilroyDynamicWind.ini` before updating. In DMM, **Disable** preserves your settings. **Delete** removed the INI in testing.

## Wind stuck at 100% with CDAL 0.9.2

Update the wind mod to Build 019. Confirm that F10 shows 019. The core checks CDAL API 10 and the matching database before enabling wind scaling. For Adaptive, pair CDAL 0.9.2 with BSX and BSX.Lua 0.7.2, or CDAL 0.9.1 with the 0.7.1 pair. Manual works without BSX.

**Choose one installation method.** The main Atmosphere ZIP is for manual or Vortex installation. For DMM, use the DMM Core and optional DMM Reader packages instead. You need an x64 ASI loader, the Microsoft Visual C++ x64 runtime and a matching CDAL database.

## Install or update with DMM 5.6.3

1. Close the game and back up `bin64/KilroyDynamicWind.ini` outside the game folder. **Delete** removed this file in testing. Use **Disable** to turn off the core and keep your settings.
2. If updating, disable the existing core first. In **Mods → Import**, select only the **DMM Core** ZIP. In **ASI Mods**, enable **KilroyDynamicWind** in the default `bin64` folder. This ASI needs no separate Mount step. Use only one core.
3. If the core is already enabled, click **Newer version in your mods folder: update** in **ASI Mods** after importing the new ZIP. Import alone left Build 018 active in our upgrade test. Check that F10 shows Build 019 after launch.
4. For Adaptive, manually merge the separate **DMM Reader** ZIP's `bin64` folder into the game root. Check for `bin64/BSX/plugins/KilroyWindWeather.dll`. Deleting the core leaves this reader in place.

**Check the result** in a playable outdoor area with the menu closed. Choose Manual and set 5%. F10 should show a 5% target and the applied value should settle at 5%. If the panel says Wind inactive, check the hint and the wind_blocker field in KilroyDynamicWind-report.txt. Include the build, CDAL version, API, database, hook status and native_calls when asking for help. A loading screen or an active override with Yield enabled can temporarily return wind to native strength.

## Tune the wind
In Crimson Mod Menu open F5, Kilroy's Dynamic Wind, **Response**. Set separate lifts for cloud, fog, rain and snow. A lift uses the remaining gap to native strength. With Calm at 10% and Rain at 50%, the rain target is 55%. Storm flags always target 100% in Adaptive. Snow includes blizzards, so leave it at 100% if you want native blizzard strength.

**Classic** preserves the previous response. **Steady** and **Cinematic** wait for a sustained weather change and ease out more slowly. Steady needs 0.5 seconds of consistent weather readings and Cinematic needs 1.25 seconds. A new storm flag bypasses this wait. F10 shows status. Ctrl+F10 compares to vanilla. If you began in Auto, the panel shows Resume Auto. Press Ctrl+F10 again to return, even after saving and reloading the comparison. In the INI use [Response] with Cloud=12, Fog=16, Rain=50, Snow=100, Pace=0 and Yield=0 for the defaults. Pace 1 selects Steady and 2 selects Cinematic.

**Yield=1** returns wind to native while the updated reader reports an active weather override. This works across modes and depends on a fresh controller reading. It cannot detect every external mod. Keep the default if you prefer to apply your own curve to weather from other mods.

We tested DMM 5.6.3 file management on Windows in a disposable game folder. A separate manual installation with CDAL 0.9.2 reached 5% in Manual and 0% and 10% in sunny Adaptive conditions. Launching through DMM and other DMM versions remain untested.

## Startup

For a fresh installation, Auto starts with gentle wind at 15%. With the optional field-weather reader and a valid reading, it switches to Adaptive. A storm flag preserves full native gust strength. The game still sets gust timing, direction and weather. An existing installation opens with its saved manual strength or bypass selection.

## Install with Vortex

Close the game. In Vortex, manage Crimson Desert with the [Crimson Desert extension](https://www.nexusmods.com/site/mods/1746). Install the x64 ASI loader, Visual C++ x64 runtime and [CDAL 0.9.1 or 0.9.2](https://www.nexusmods.com/crimsondesert/mods/4659) with its matching database. For Adaptive, also install [matching BSX and BSX.Lua](https://www.nexusmods.com/crimsondesert/mods/4660) for that CDAL release.

1. If moving from a manual installation, close the game and move the existing Kilroy ASI and optional Kilroy weather DLL to a personal backup folder. Keep your KilroyDynamicWind.ini in bin64.
2. Use **Install From File** on Vortex's Mods page and select the original ZIP. Choose **Core only** for Manual, Serenity and Vanilla, or **Core and Adaptive weather** to include the BSX reader.
3. Enable the mod and deploy. Check that the core ASI is beside CrimsonDesert.exe in bin64. Adaptive also places KilroyWindWeather.dll under bin64/BSX/plugins.
4. Load your save and press F10. On an upgrade, Shift+F10 selects Adaptive. If you later switch choices, reinstall the mod in Vortex and deploy again. To remove it, disable it and deploy. To return to the previous manual version, restore the files you backed up after disabling the managed copy.

## Optional Crimson Mod Menu

With Crimson Mod Menu 1.5.0 installed, open F5 (controller View + LB), choose **Kilroy's Dynamic Wind → Wind**, then **hold Space for half a second to save**. If you already pressed Esc, hold Space on the **Unsaved Changes** prompt. **Wind mode** offers Auto, Adaptive, Manual, Serenity and Vanilla. **Manual wind** adjusts the fixed strength. **Adaptive calm wind** adjusts the calm-weather baseline. Discard cancels uncommitted F5 changes. F7/F8 and the F10 panel use the same Kilroy settings. Switching Kilroy off in CMM suspends the wind adjustment and its HUD. Re-enable it to resume.

The gold gust marks **Manual wind**. The sun above a breeze marks **Adaptive calm wind**. Both rows also have text labels.

Open the **Hotkeys** tab to change any of the seven Kilroy shortcuts. Select a keyboard or controller row, activate it and press the key or button combination you want. You can leave a row unbound. Controller shortcuts start empty. Hold **Save** for half a second to apply your edits. Close F5 before trying a gameplay shortcut. One press of a controller wind shortcut changes strength by five percentage points.

If two Kilroy actions share a shortcut, or a new binding uses Crimson Mod Menu's configured menu or wheel shortcut, Save restores your previous settings and shows a message in CMM 1.5.0. You can swap two shortcuts by editing both rows before saving. If a different mod uses the same shortcut, pick another combination in either mod. The Kilroy HUD updates its hints after a rebind.

For an existing Kilroy install with a working ASI loader, close the game and put the author's **CrimsonModMenu.asi** beside KilroyDynamicWind.asi in bin64. Adaptive weather uses its normal BSX prerequisites. [Get the optional Crimson Mod Menu on Nexus](https://www.nexusmods.com/crimsondesert/mods/4701)

## Install manually
Close the game. In Steam choose Manage → Browse local files. The game folder contains `bin64`. Install an x64 ASI loader, the x64 Visual C++ runtime and CDAL 0.9.1 or 0.9.2 with its matching database. Use borderless or windowed mode for the desktop HUD. The inspected game executable was 1.0.0.4014. [CDAL on Nexus Mods](https://www.nexusmods.com/crimsondesert/mods/4659)

1. **Updating?** Back up your existing `bin64/KilroyDynamicWind.asi` and, if present, `bin64/BSX/plugins/KilroyWindWeather.dll` outside the game folder. Keep your own `bin64/KilroyDynamicWind.ini`.
2. **Core only.** Extract the ZIP and copy `bin64/KilroyDynamicWind.asi` into the game's existing `bin64`. If you previously used the optional reader, update it using the next step or remove the old Kilroy reader for a core-only installation.
3. **Adaptive weather.** Install official BSX and BSX.Lua from the same release as CDAL using their standard WorldReady and SnapshotProvider settings. Merge the extracted `bin64` folder into the **game root**. This places the weather reader in `bin64/BSX/plugins/`. After upgrading, use Shift+F10 to select Adaptive. A fresh Auto install switches when the reader reports valid weather. [BSX and BSX.Lua on Nexus Mods](https://www.nexusmods.com/crimsondesert/mods/4660)
4. **Settings.** A fresh install uses the built-in 15% default. To customize bindings before your first adjustment, copy `Examples/KilroyDynamicWind.ini` into `bin64` only if you have no Kilroy INI yet. Otherwise, edit your existing INI.
5. **Undo.** Close the game and restore the Kilroy files you backed up. Remove any Kilroy binary added for the first time by this update. Keep your INI and shared loaders and dependencies.

## Controls
| Key | Action |
|---|---|
| F10 | Open or close the click-through status and controls panel |
| Shift+F10 | Cycle Adaptive, Manual, Serenity and Vanilla |
| Ctrl+F10 | Instant Vanilla comparison, press again to resume the previous mode |
| F7 / F8 | Change strength in 5-point steps. Hold to repeat. Adaptive adjusts the calm preference. Adjusting in Serenity or Vanilla selects Manual |
| F9 | Reload settings and refresh the local diagnostic report |
| Ctrl+Shift+F10 | Restore recommended wind mode and strength; retain your hotkeys and display settings |

Manual applies your chosen 0–100%. Serenity uses 8%. Vanilla applies the original signal immediately. Adaptive uses the game's field weather mask. Clear weather uses your calm preference, cloud and fog allow slightly stronger wind, and rain increases it further. At default settings, storm, snow and wind-only readings target native strength. Unknown or stale readings while Adaptive is selected return to native. The large HUD value is the currently applied percentage. The bar shows applied strength, the triangle marks the target, and the Adaptive card lists your independent calm preference. Select Adaptive with Shift+F10. Its field icon changes with the observed weather.

The quick HUD fades after adjustments. The F10 panel stays open until closed or the game loses focus. Change bindings in `[Hotkeys]`. Use Ctrl, Alt or Shift combinations or NONE to disable an action. A legacy stock F10 toggle moves to Ctrl+F10. Existing custom bindings take priority if one uses F10. The optional BSX Overlay has its own F10 when enabled; leave it off or remap one of the two.

## Diagnostics
In Adaptive mode the F10 panel explains how the reported weather affects the target. For example, rain moves it halfway from your calm preference to full strength. A storm targets full strength.

Beside the ASI in `bin64` are `KilroyDynamicWind.log`, `KilroyDynamicWind-report.txt` and `KilroyDynamicWind-report.json`. Include the TXT or JSON report when requesting support. The reports contain local session status and recent issue codes. Review raw logs before sharing them. Set `[Diagnostics] Level=DEBUG` or `TRACE` for more detail. Normal logging is INFO. Logs rotate at 512 KiB with two backups. All reporting is local.

See KNOWN_ISSUES.md for display, weather and compatibility limits. Kilroy directed design and testing. OpenAI Codex generated implementation, tests, HUD artwork and documentation. The two third-party runtimes are distributed by their maintainers. The project retains its MIT license for Kilroy's code and the included CDAL notices for SDK material.

## Source and testing

See [validation](VALIDATION.md), [known issues](KNOWN_ISSUES.md) and the [license](LICENSE). The versioned source ZIP and its SHA-256 file identify this release. The game, ASI loader and CDAL runtime are distributed separately.
