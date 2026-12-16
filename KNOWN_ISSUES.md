# Troubleshooting · Build 044

### Wind stays at 100%

Go outdoors, close other menus, choose **Manual** with Shift+F10, and use F7 to select 5%. Give the applied value a few seconds to settle. Reopen F10 to refresh **Filter at open**. An active override with **Use native wind** enabled can suspend scaling. Storms in Adaptive can correctly request 100%.

If Manual still shows **Wind inactive**, check the ASI loader, CDAL version, API and database against the game executable. In `bin64/KilroyDynamicWind-report.txt`, look for `wind_blocker`, `hook` and `native_calls`. A paused game and quiet native wind can leave a measurement blank.

### Manual works but Adaptive has no weather

Check that the reader and core both show Build 044. The reader belongs at `bin64/BSX/plugins/KilroyWindWeather.dll`. Check BSX, BSX.Lua, WorldReady and SnapshotProvider. Remove duplicate Kilroy files. An Auto installation with only the core normally stays in Manual.

If the reader never sends a frame, the mod may have no reliable way to confirm gameplay. In that case it keeps automatic warnings off the loading screen. Open F10 and check `reader_status`, `reader_frames_missing` and the BSX log. The mod can flag an unavailable provider separately when BSX confirms the world is ready.

### Wind changes after switching characters or travelling

Wait until you have control again. Release held shortcuts, then tap F10. Loading, death and cutscenes can pause the reader. The extra character-switch recovery path targets game executable **1.0.0.4014**. Other builds use the normal BSX path. A normal switch may need no recovery marker.

After a large drop, the return begins gradually. A new storm can interrupt it. Check `switch_state`, `last_switch_guard` and `reader_status` if the panel stays unavailable after normal movement resumes.

### The HUD is missing or appears stuck

Use borderless or windowed mode. Check HUD enablement, opacity, hotkeys and conflicts in F5. Close F5 before pressing shortcuts. Turn off the one-time **Initializing** card with `StartupBanner=0` in `[HUD]`. A disabled or transparent HUD also hides warnings. **Filter at open** stays fixed until you reopen the panel.

### Settings will not save

Back up the INI before editing. Close the game to avoid conflicting changes. If the panel offers a known-good backup, open F10, release the keys, and follow **Use backup**. With default bindings this is Ctrl+F10. Recovery applies to the current session. Repair the original INI before restarting. DMM users should back up settings outside the game before using Delete.

### Sending a useful report

Include the game version, Wind build, installation method, CDAL and BSX versions, active mode and the steps that triggered the issue. If available, review and share the relevant part of `bin64/KilroyDynamicWind-report.txt`. Check the session number before using an older `KilroyDynamicWind-incident.txt`. Remove any personal paths first. Diagnostics stay local unless you share them.

Wind scales a shared environmental wind and dust reading. Other modifiers can change the result. The mod cannot identify every source of an override. Gameplay effects and achievement behaviour have not been independently verified.
