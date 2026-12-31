# Kilroy's Dynamic Wind 1.8.68 | Build 074

## Smart recovery and precipitation

- Smart Adaptive can recover sooner after a brief gap in matching dry weather readings.
- Classic transitions settle faster after verified fast travel and dry weather recovery. Steady and Cinematic keep their selected pace.
- Light rain and snow can soften wind when the reader confirms precipitation. Full lift and native storm wind are preserved.
- Fixed an F10 chart redraw issue at some display scales.
- The support report separates startup waiting from lost weather data and records precipitation tracking.
- No new settings. Keep your INI and update the core and reader together.

Build 074 passed offline tests. In-game confirmation is still needed for travel recovery and precipitation response. The reported fast travel freeze remains under investigation.

## Updating from Build 073 or earlier

Close the game and keep your INI. Use one core. Update the matching reader if you use Adaptive. There are no new settings.

- **Manual or Vortex** — Use Atmosphere. It includes the reader.
- **Definitive Mod Manager** — Import DMM Core and enable it under ASI Mods. For Adaptive, merge the DMM Reader bin64 folder into the game root manually.

Check Build 074 in F10. If wind stays at 100% after you regain control, save a copy of bin64/KilroyDynamicWind.log and bin64/KilroyDynamicWind-report.json before restarting.
