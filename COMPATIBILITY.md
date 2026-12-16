# Adaptive Reader · Build 044 · Version 1.8.38

Use this download with **DMM Core 044**. The Atmosphere package already includes the reader.

1. Close Crimson Desert. Back up the previous Kilroy files including the INI and its .lastgood copy outside the game folder.
2. Import DMM Core using **Mods → Import** and enable KilroyDynamicWind under **ASI Mods**. Check for an Update action if replacing a previous version.
3. Extract this reader ZIP manually. Merge its `bin64` folder into the game root. Confirm `bin64/BSX/plugins/KilroyWindWeather.dll`. Leave the reader out of DMM.
4. Keep one core at `bin64/KilroyDynamicWind.asi`. Load a save outdoors and check F10. An existing Manual profile can select Adaptive with Shift+F10.

The core needs an x64 ASI loader, the Visual C++ x64 runtime and [CDAL](https://www.nexusmods.com/crimsondesert/mods/4659) API 10+ with the required exports and matching game database. Install [BSX and BSX.Lua](https://www.nexusmods.com/crimsondesert/mods/4660) 0.7.2 with CDAL 0.9.2, or both at 0.7.1 with CDAL 0.9.1. Enable WorldReady and SnapshotProvider. Crimson Mod Menu is optional.

The additional switch recovery path is specific to game executable 1.0.0.4014. Other builds retain normal BSX behaviour. Frameworks are separate downloads.

To remove the reader, close the game and remove only `KilroyWindWeather.dll` from the plugins folder. Select Manual, Serenity or Vanilla for core-only use. Restore matched Kilroy binaries together when rolling back. DMM's Delete action can remove your INI and leave this reader installed.
