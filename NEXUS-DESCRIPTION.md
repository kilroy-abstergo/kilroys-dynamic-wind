# The Atmosphere Update

**Kilroy’s Dynamic Wind · Version 1.3.13 · Build 019**

*On a perfectly sunny afternoon in Pywel, I watched a patch of grass try to leave the continent. The tree beside it looked packed too. That’s how Kilroy’s Dynamic Wind happened.*

Pywel still decides when a gust starts and which way it blows. Kilroy lets you dial back its strength on a clear day and feel it pick up when a storm rolls in. Press **F10** to see the strength being applied and the target it’s moving toward.

## Tune the wind in game

Open **F5** (Xbox **View + LB**), choose **Kilroy’s Dynamic Wind**, then open **Wind**. The gold gust marks the fixed Manual strength, from 0 to 100%. The sun and breeze mark the Adaptive calm baseline. Cloud and rain can raise it. [Optional Crimson Mod Menu 1.5.0](https://www.nexusmods.com/crimsondesert/mods/4701)

![In game, Adaptive is active at a 10% calm baseline with a separate 15% Manual setting.](https://staticdelivery.nexusmods.com/mods/8969/images/4865/4865-1797087035-243914875.jpg)

## Make the shortcuts yours

Open **Hotkeys**. Pick an action under **Keyboard** or **Controller**, select **Record**, then press your new key or button combination. Hold **Space** on **Save** for half a second. Close F5 to try it. All seven keyboard actions have defaults. Controller rows start unbound.

![The in-game Hotkeys tab shows keyboard defaults and unbound controller rows.](https://staticdelivery.nexusmods.com/mods/8969/images/4865/4865-1797087055-1736787213.jpg)

![The Open wind panel controller action is listening for a combination. Esc cancels recording.](https://staticdelivery.nexusmods.com/mods/8969/images/4865/4865-1797087059-946263714.jpg)

**Shortcut conflicts.** If two Kilroy actions share a binding, or you pick the menu or wheel shortcut, Save explains the conflict and keeps the previous settings. To swap two actions, change both rows before saving. For a clash with another mod, rebind the shortcut in either mod.

## Choose your wind mode

- **Adaptive** with default settings uses your calm baseline on clear days. Cloud and fog allow a little more wind. Rain moves the target halfway toward full strength. Storm, snow and wind-only readings target 100% native wind. Transitions ease in.
- **Manual** uses one strength everywhere and keeps the native gust rhythm.
- **Serenity** sets a gentle 8% breeze.
- **Vanilla** lets you compare with full native wind, then return to your previous mode.

## Install or update

**Build 019.** Fixes the version check that left wind at 100% on CDAL 0.9.2. F10 now explains why scaling is inactive. In F5, open Response to choose Classic, Steady or Cinematic, adjust the cloud, fog, rain and snow response, or use native wind during a detected weather override.

**Before you start.** Close Crimson Desert. For all modes, install an x64 ASI loader, the Microsoft Visual C++ x64 runtime and CDAL 0.9.1 or 0.9.2 with its matching game database. For weather-aware Adaptive mode, add matching BSX and BSX.Lua. Use 0.7.1 with CDAL 0.9.1 or 0.7.2 with CDAL 0.9.2. The F10 panel works with the core mod. [CDAL](https://www.nexusmods.com/crimsondesert/mods/4659) · [BSX and BSX.Lua](https://www.nexusmods.com/crimsondesert/mods/4660)

**With DMM 5.6.3.** Back up `bin64/KilroyDynamicWind.ini` outside the game folder. **Delete** removed it in our test. **Disable** kept it. In **Mods → Import**, choose only the **DMM Core** ZIP. Open **ASI Mods** and enable **KilroyDynamicWind** in the default `bin64` folder. No separate Mount step is needed for this ASI.

**Updating an enabled DMM core?** After importing, click **Newer version in your mods folder: update** in **ASI Mods**. Import alone left the old build active. Check for Build 019 with F10 after launch. For Adaptive, manually merge the separate **DMM Reader** ZIP's `bin64` folder into the game root. Deleting the core leaves `bin64/BSX/plugins/KilroyWindWeather.dll` in place.

**With Vortex.** Manage the game with the Crimson Desert extension. Install the ZIP, choose *Core only* or *Core and Adaptive weather*, then enable and deploy. When moving from a manual install, back up the old Kilroy binaries outside the game folder first. [Vortex extension](https://www.nexusmods.com/site/mods/1746) · [Atmosphere (Build 019) main ZIP](https://www.nexusmods.com/crimsondesert/mods/4865?tab=files)

**Manual install.** For Core, copy KilroyDynamicWind.asi into the game’s bin64 folder. For Adaptive, merge the ZIP’s bin64 folder into the Crimson Desert folder. This puts the reader in bin64/BSX/plugins. When upgrading, back up the old Kilroy binaries and keep your own KilroyDynamicWind.ini.

**First launch.** A fresh Auto profile starts at 15% until a valid field-weather reading arrives. Existing installs keep their settings. Use **Shift+F10** to cycle to Adaptive. If explicitly selected Adaptive loses its reading, wind returns to native strength.

## Default keyboard controls

| Shortcut | Action |
|---|---|
| F10 | Open or close the wind panel |
| F7 / F8 | Lower or raise strength in five-point steps. Hold to repeat. |
| F9 | Reload your settings |
| Shift+F10 | Cycle wind modes |
| Ctrl+F10 | Compare with Vanilla and press again to resume |
| Ctrl+Shift+F10 | Restore recommended wind settings and keep your bindings |

Use borderless or windowed mode for the desktop HUD. The in-game menu and the F10 panel share the same wind settings.

## Help and credits

For support, include your build number, the weather you saw and KilroyDynamicWind-report.txt from bin64. Diagnostic files stay on your PC. [Support on Nexus](https://www.nexusmods.com/crimsondesert/mods/4865?tab=posts)

Design and earlier in-game testing by Kilroy. Build 019 reached 5% in Manual and 0% and 10% in sunny Adaptive conditions on a manual install. DMM 5.6.3 file management was tested separately in a disposable Windows folder. Launching through DMM and other DMM versions remain untested. Thanks to the CDAL, BSX, BSX.Lua and Crimson Mod Menu authors. OpenAI Codex assisted with code, UI, promotional art and documentation. The three menu screenshots above were captured in game.
