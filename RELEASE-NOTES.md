# Kilroy's Dynamic Wind 1.8.67 | Build 073

## Faster recovery after fast travel

- Smart Adaptive can resume after five matching dry readings over at least one second when loading interrupts stable wind control. The usual check takes at least three seconds.
- Smoother changes between clear skies, clouds and fog reduce brief jumps to 100% when player and controller readings agree.
- The reader discards old readings after a long frame gap and spaces out failed checks during travel.
- F10 gives more detail about delayed readings, multiple overrides and mismatched reader versions.
- The support report records the five most recent interruptions and counts faster recoveries after loading.

In four fast travel tests on game build 1.0.0.4090, Smart resumed about one second after the world became playable. Wind strength then eased toward the new target over several seconds. The reported fast travel freeze remains under investigation.

## Updating from Build 067 or earlier

Close the game and keep your INI. Use one core. Update the matching reader if you use Adaptive. There are no new settings.

- **Manual or Vortex** — Use Atmosphere. It includes the reader.
- **Definitive Mod Manager** — Import DMM Core and enable it under ASI Mods. For Adaptive, merge the DMM Reader bin64 folder into the game root manually.

Check Build 073 in F10. If wind stays at 100% after you regain control, save a copy of bin64/KilroyDynamicWind.log and bin64/KilroyDynamicWind-report.json before restarting.
