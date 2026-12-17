# Kilroy's Dynamic Wind 1.8.42 | Build 048

## Adaptive weather recovery and patch diagnostics

- Adaptive can recover a missing player weather reading after three matching BSX weather samples over at least half a second. It waits for player control and respects loading screens, cutscenes and active weather overrides.
- F10 and the local report now identify BSX Safe Mode, an inactive BSX loader and disabled WorldReady or SnapshotProvider settings. A temporary startup marker alone does not trigger a Safe Mode warning.
- Patch diagnostics distinguish missing CDAL game data from pending BSX support and suggest the next step.
- Wind shortcuts now check modifier keys only when a bound key is down, reducing unnecessary Shift polling during travel.

## Updating from Build 046

Close the game and back up your INI and its .lastgood copy. Keep your settings and use the same install method as before.

- **Manual or Vortex** — Use Atmosphere. It includes the optional Adaptive reader.
- **DMM** — Import DMM Core and enable it under ASI Mods. For Adaptive, also extract DMM Reader manually into the game folder. Use the matching Build 048 pair.

After a game patch, check that CDAL has matching data. If needed, run Update CDAL.cmd in bin64/CDAL with the game closed. Manual remains available with a working wind core while BSX is unavailable.

Offline checks covered game build 1.0.0.4090. In-game character switching on that patch and compatibility with Simple Cinematic Travel are still unconfirmed. The extra actor recovery path remains specific to 1.0.0.4014.
