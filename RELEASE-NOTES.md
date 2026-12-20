# Kilroy's Dynamic Wind 1.8.61 | Build 067

## Smoother Smart Adaptive

With one steady dry override, Smart can ease back to the game's wind when a confirmed reading arrives late. After eight consistent readings, a matching update between 525 and 750 ms can recover quickly. Missing player data still has a shorter 300 ms limit. A scene change or loading screen requires a fresh check.

## After a cutscene or fast travel

If the wind stays at 100% after a mission, release your keys and tap **F10**. While the reader is waiting for play, the panel shows what it needs. Tap again to close it. The panel closes automatically when play resumes. If you changed the panel shortcut, use that keyboard binding. The HUD and shortcuts must be enabled.

On the BSX-only path, a missed movie callback or an unchanged travel request can now recover after four fresh, matching player and weather readings. On supported BSX setups missing the after-request event, the reader can also recheck an interrupted request against the same player after a longer wait. A real load, active scene, death or missing player confirmation still leaves the game in control of the wind. Held shortcuts cannot change your settings when you return.

The report keeps the length and last recorded reason for a pause of at least 15 seconds. Full-strength wind during a real pause is intentional. The separate fast travel freeze still needs an in-game reproduction.

## Upgrading from Build 055 or earlier

Close the game. Back up your current Kilroy files, including the INI and its .lastgood copy. Update the core and reader together if you use Adaptive.

- **Manual or Vortex** — Choose Atmosphere. It includes the optional reader.
- **Definitive Mod Manager** — Import DMM Core and enable it under ASI Mods. For Adaptive, also unpack DMM Reader manually into the game root.

Keep your INI. Smart (Adaptive only) is the default on a new install and applies once to profiles from before Build 054. If you saved another policy after that, this update respects it. To choose another policy, open **F5 → Dynamic Wind → Response → Weather overrides** with Crimson Mod Menu and save. That choice persists across restarts. Your wind mode, Calm strength, display settings and shortcuts stay as you set them.

**Adaptive requirements.** Use CDAL 0.10.0 with BSX and BSX.Lua 0.8.0, or CDAL 0.9.2 with both at 0.7.2. Keep WorldReady and SnapshotProvider enabled and check that CDAL has the database for your game. The frameworks are separate downloads.

**Test scope.** The release passed offline tests. Live gameplay on 1.0.0.4090 and the reported fast travel hang still need confirmation. A persistent override can be intentional. Choose Use native wind if you want to yield to every reported override.
