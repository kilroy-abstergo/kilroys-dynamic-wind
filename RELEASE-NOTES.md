# Kilroy's Dynamic Wind 1.8.49 | Build 055

## Smart Adaptive and wind recovery

- Smart can bring Adaptive back from 100% wind when a single override persists in dry weather. It waits for at least three seconds of matching readings. It never clears the override.
- Smart is on by default for new and existing profiles. The switch happens once. Save a different Weather overrides choice in F5 and it stays selected.
- Adaptive can bridge brief gaps in player weather using recent matching controller readings. Classic recovers faster after a reader interruption.
- F10 explains when wind is at full strength or Smart is checking an override. Confirmed faults can replace Initializing. Loading, menus and repeated warnings are handled more quietly.
- On game build 1.0.0.4090 the reader pauses briefly after a travel request. A fast travel hang remains under investigation.
- Added checks for CDAL 0.10.0 with BSX and BSX.Lua 0.8.0 and for mismatched components. The previous 0.9.2 and 0.7.2 combination was also tested offline.

## Upgrading from Build 048

Close the game. Back up your current Kilroy files, including the INI and its .lastgood copy. Update the core and reader together if you use Adaptive.

- **Manual or Vortex** — Choose Atmosphere. It includes the optional reader.
- **Definitive Mod Manager** — Import DMM Core and enable it under ASI Mods. For Adaptive, also unpack DMM Reader manually into the game root.

Keep your INI. On the first load, Smart (Adaptive only) becomes the default for new and existing profiles, including those set to Keep scaling or Use native wind. To choose another policy, open **F5 → Dynamic Wind → Response → Weather overrides** with Crimson Mod Menu and save. That choice persists across restarts. Your wind mode, Calm strength, display settings and shortcuts stay as you set them.

**Adaptive requirements.** Use CDAL 0.10.0 with BSX and BSX.Lua 0.8.0, or CDAL 0.9.2 with both at 0.7.2. Keep WorldReady and SnapshotProvider enabled and check that CDAL has the database for your game. The frameworks are separate downloads.

**Test scope.** The release passed offline tests. Live gameplay on 1.0.0.4090 and the reported fast travel hang still need confirmation. A persistent override can be intentional. Choose Use native wind if you want to yield to every reported override.
