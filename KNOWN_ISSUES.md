# Troubleshooting · Build 055

## Smart and 100% wind

When one weather override stays active on a clear, cloudy or foggy day, Smart checks the player and controller readings for at least three seconds. If they agree, Adaptive can resume scaling. Rain, snow, storms, wind alone, conflicting readings and multiple overrides keep this recovery path closed.

Keep your INI. On the first load, Smart (Adaptive only) becomes the default for new and existing profiles, including those set to Keep scaling or Use native wind. To choose another policy, open **F5 → Dynamic Wind → Response → Weather overrides** with Crimson Mod Menu and save. That choice persists across restarts. Your wind mode, Calm strength, display settings and shortcuts stay as you set them.

If a setting keeps reverting, check that your INI is writable and that your manager is not restoring an old copy. Restoring an old profile without the migration marker repeats the switch. For a manual INI edit with the game closed, keep SmartDefaultApplied=1 in [Response]. Use Yield=0 and SmartYield=0 for Keep scaling, Yield=1 and SmartYield=0 for Use native wind, or Yield=0 and SmartYield=1 for Smart.

For a persistent 100% reading, check F10 and the local report for override_policy, smart_override_state, adaptive_reason and native_bypass. An override count cannot identify its owner. Persistent travel hangs remain under investigation.

### Adaptive shows BSX Safe Mode

Manual is available if the wind filter is active. Check bin64/BSX/bsx.log. A marker can exist during normal loading. A confirmed interruption means BSX stopped all plugins. The named plugin is where startup stopped and may be unrelated to the cause.

With the game closed, back up BSX and the current and previous logs. Check the paired BSX and BSX.Lua release, repair the indicated plugin and only then move BSX/loading-plugin.txt outside BSX for one retry. For intentionally configured Safe Mode, review the BSX settings after troubleshooting. If it recurs, keep the new marker and logs for diagnosis. Script approval cannot restart blocked plugins.

### Game patch or missing readings

Check patch_status, patch_action, reader_status and reader_hint in KilroyDynamicWind-report.txt. If required, close the game and use bin64/CDAL/Update CDAL.cmd. Wait for matching BSX support when checks are pending. Confirm WorldReady and SnapshotProvider in the BSX and BSX.Lua configuration if the report flags either setting. Dynamic Wind never edits those files.

### Automatic travel stops

Record the game version, both mod versions and bindings. Use the same route, character and input device without switching focus. Compare travel alone with the same route after enabling the wind core. To isolate shortcut polling, back up the INI, set Enabled=0 under [Hotkeys], restart and repeat. Restore the original setting afterwards. Compare the reader separately. A loaded travel module does not identify a cause.

### Wind stays at 100%

Go outdoors, close other menus, choose **Manual** with Shift+F10, and use F7 to select 5%. Give the applied value a few seconds to settle. Reopen F10 to refresh **Filter at open**. An active override with **Use native wind** enabled can suspend scaling. Storms in Adaptive can correctly request 100%.

If Manual still shows **Wind inactive**, check the ASI loader, CDAL version, API and database against the game executable. In `bin64/KilroyDynamicWind-report.txt`, look for `wind_blocker`, `hook` and `native_calls`. A paused game and quiet native wind can leave a measurement blank.

### Manual works but Adaptive has no weather

Check that the reader and core both show Build 055. The reader belongs at `bin64/BSX/plugins/KilroyWindWeather.dll`. Check BSX, BSX.Lua, WorldReady and SnapshotProvider. Remove duplicate Kilroy files. An Auto installation with only the core normally stays in Manual.

If the reader never sends a frame, the mod may have no reliable way to confirm gameplay. In that case it keeps automatic warnings off the loading screen. Open F10 and check `reader_status`, `reader_frames_missing` and the BSX log. The mod can flag an unavailable provider separately when BSX confirms the world is ready.

### Wind changes after switching characters or travelling

Wait until you have control again. Release held shortcuts, then tap F10. Loading, death and cutscenes can pause the reader. The extra character-switch recovery path targets game executable **1.0.0.4014**. Other builds use BSX. Check bsx_field_recoveries for a confirmed recovery from the weather controller. A normal switch may need no recovery marker.

After a large drop, the return begins gradually. A new storm can interrupt it. Check `switch_state`, `last_switch_guard` and `reader_status` if the panel stays unavailable after normal movement resumes.

### The HUD is missing or appears stuck

Use borderless or windowed mode. Check HUD enablement, opacity, hotkeys and conflicts in F5. Close F5 before pressing shortcuts. Turn off the one-time **Initializing** card with `StartupBanner=0` in `[HUD]`. A disabled or transparent HUD also hides warnings. **Filter at open** stays fixed until you reopen the panel.

### Settings will not save

Back up the INI before editing. Close the game to avoid conflicting changes. If the panel offers a known-good backup, open F10, release the keys, and follow **Use backup**. With default bindings this is Ctrl+F10. Recovery applies to the current session. Repair the original INI before restarting. DMM users should back up settings outside the game before using Delete.

### Sending a useful report

Include the game version, Wind build, installation method, CDAL and BSX versions, active mode and the steps that triggered the issue. If available, review and share the relevant part of `bin64/KilroyDynamicWind-report.txt`. Check the session number before using an older `KilroyDynamicWind-incident.txt`. Remove any personal paths first. Diagnostics stay local unless you share them.

Wind scales a shared environmental wind and dust reading. Other modifiers can change the result. The mod cannot identify every source of an override. Gameplay effects and achievement behaviour have not been independently verified.
