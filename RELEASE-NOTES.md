# Kilroy's Dynamic Wind | 1.3.13 / Build 019 | 13 December 2026

The menu could open while wind stayed at 100% on CDAL 0.9.2. Build 019 accepts both CDAL 0.9.1 and 0.9.2 with API 10. All game database, wind site and ownership checks still apply.

If scaling stops, F10 shows Wind inactive with a reason. The support report now includes cdal_api and wind_blocker. In Manual, try 5% outdoors. A working filter should target 5% and settle there after a short transition. Check native_calls in the report as well.

For DMM 5.6.3, close the game and back up `bin64/KilroyDynamicWind.ini` outside the game folder. **Disable** preserved the INI in testing. **Delete** removed it. Use **Mods → Import** for the DMM Core ZIP only. In **ASI Mods**, enable **KilroyDynamicWind** in the default `bin64` folder. For an enabled core, click **Newer version in your mods folder: update** after importing. This ASI needs no separate Mount step. Install DMM Reader separately for Adaptive. For Vortex or manual use, choose the main player archive.

A manual install with CDAL 0.9.2 reached 5% in Manual and 0% and 10% in sunny Adaptive conditions. A separate DMM 5.6.3 test in a disposable Windows folder verified duplicate import, upgrade from 018, disable, enable and deletion. Launching through DMM and other DMM versions remain untested.

The new Response tab in Crimson Mod Menu lets you adjust the extra wind for cloud, fog, rain and snow. Choose Classic, Steady or Cinematic, and optionally yield wind control during a reported weather override. Ctrl+F10 can restore Auto after a Vanilla comparison.
