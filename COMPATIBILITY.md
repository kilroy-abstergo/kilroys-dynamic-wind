# Kilroy's Dynamic Wind | DMM Reader | 1.3.13 | Build 019


Update the wind mod to Build 019. Confirm that F10 shows 019. The core checks CDAL API 10 and the matching database before enabling wind scaling. For Adaptive, pair CDAL 0.9.2 with BSX and BSX.Lua 0.7.2, or CDAL 0.9.1 with the 0.7.1 pair. A separate BSX install is optional for Manual.

**Choose one installation method.** The main Atmosphere ZIP is for manual or Vortex installation. For DMM, use the DMM Core and optional DMM Reader packages instead. You need an x64 ASI loader, the Microsoft Visual C++ x64 runtime and a matching CDAL database.

### Install or update with DMM 5.6.3

1. Close the game and back up `bin64/KilroyDynamicWind.ini` outside the game folder. **Delete** removed this file in testing. Use **Disable** to turn off the core and keep your settings.
2. If updating, disable the existing core first. In **Mods → Import**, select only the **DMM Core** ZIP. In **ASI Mods**, enable **KilroyDynamicWind** in the default `bin64` folder. This ASI needs no separate Mount step. Use only one core.
3. If the core is already enabled, click **Newer version in your mods folder: update** in **ASI Mods** after importing the new ZIP. Import alone left Build 018 active in our upgrade test. Check that F10 shows Build 019 after launch.
4. For Adaptive, manually merge the separate **DMM Reader** ZIP's `bin64` folder into the game root. Check for `bin64/BSX/plugins/KilroyWindWeather.dll`. Deleting the core leaves this reader in place.

**Check the result** in a playable outdoor area with the menu closed. Choose Manual and set 5%. F10 should show a 5% target and the applied value should settle at 5%. If the panel says Wind inactive, check the hint and the wind_blocker field in KilroyDynamicWind-report.txt. Include the build, CDAL version, API, database, hook status and native_calls when asking for help. A loading screen or an active override with Yield enabled can temporarily return wind to native strength.


For Adaptive, use the standard BSX WorldReady and SnapshotProvider settings. Keep one direct wind modifier enabled. Remove only KilroyWindWeather.dll from bin64/BSX/plugins when uninstalling the reader. Leave shared files intact.
