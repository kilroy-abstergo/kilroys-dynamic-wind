# Build 073 validation

17 CTest cases and five Reader lifecycle runs passed. Two simulated nine-second loading pauses followed by direct fog readings (60 and 40) reached a lower target after 1000 ms versus 3000 ms in 071. These times measure the first target change, not the end of the blend. Twelve negative cases rejected the shorter path. The 750 ms stale cutoff remains unchanged. In four fast travel tests on game build 1.0.0.4090, Smart resumed about one second after the world became playable. Wind strength then eased toward the new target over several seconds. The reported fast travel freeze remains under investigation. F10 during cutscenes still needs separate verification.

# Build 071 validation

All 17 offline CTest cases passed, including repeats of clear, cloud and fog changes, reader stalls, the F10 mismatch hint, bounded history and travel retry spacing. Five DLL lifecycle tests passed with the 0.10.0 SDK and BSX 0.8.0 headers. The four simulated dry transitions retained scaling. Character and scene changes still required three seconds of fresh checks. In-game smoothness and the fast travel freeze need live testing.

# Build 067 validation

The release build passed 17 CTest cases and 17 stress suites. Offline tests cover delays at 531, 532, 656, 749 and 750 ms, consecutive interruptions, changes in player or scene and return after travel. The reader was tested with the travel event missing. Live recovery and the cause of the reported freeze remain unverified.

# Build 065 validation

The core and reader passed 17 CTest cases and 17 stress suites. The DLL fixture simulated event 20 being unavailable, a different actor, a cutscene, a save and the title screen. Smart retained direct agreement through 484, 485, 500, 516 and 525 ms. It yielded at 526 ms and during rain. Actual gameplay and the separate fast travel freeze still need verification.

# Build 062 validation

The travel regression uses synthetic player and controller readings, an extended pause, a held shortcut through a load and a fresh panel key. The DLL fixture exercises an interrupted confirmation, a missed movie return, a request with unchanged selector, a save and the title screen. No timer is sufficient to resume wind. Actual gameplay after a series of missions and the separate fast travel freeze require live verification.

# Build 055 validation

The release uses the Smart Adaptive logic from the 054 preview. The version and release channel changed. The maintenance build and a separate build of the public source passed all 16 CTest cases each. The maintenance build also passed 17 stress suites and a simulated day of 5,400,000 worker ticks. The reader lifecycle tests covered five interface versions.

The settings tests cover fresh installs, old override settings, both alternative policies saved through menu callbacks, three restarts, save conflicts and a user edit arriving while the migration is writing. The package tests include the FOMOD schema, clean install, repeated upgrade, preserving the INI, rollback, duplicate files and mixed components.

Isolated tests covered CDAL 0.10.0 with BSX and BSX.Lua 0.8.0, and CDAL 0.9.2 with both at 0.7.2. The BSX host stayed idle and reader callbacks used fixtures. These checks do not establish in-game stability. The reported fast travel hang and recovery in every case of persistent full wind remain unconfirmed.

# Build 048 validation

The release uses the same wind and reader code as the 047 preview. The version and channel identify the public build. Offline tests cover service loss, delayed callbacks, three matching controller samples, settings and shortcut handling. The replay includes 10,000 BSX-only transitions, 10,000 recovery cycles and 10,000 character switch cycles using synthetic data.

The three wind checks matched the local 1.0.0.4090 executable and CDAL data. This does not establish in-game behaviour on 4090. The extra actor reader stays restricted to 4014. The Simple Cinematic Travel report still needs a direct comparison.

# Build 046 validation

The public build retains the wind logic tested in Build 045. The x64 offline checks cover 108 held adjustments, six sampling rates, simultaneous quiet and active wind readings, controller handoffs and a sustained increase in native wind. The test also checks that a lull can reach zero and a storm can pass through at full strength.

In a synthetic replay at 16 ms intervals, the displayed Adaptive multiplier went from 65% to 100% in 272 ms after a direct edit. The same replay with the previous weather response took 3408 ms. These numbers describe the filter in the test, not rendering latency.

# Build 044 validation

The player binaries use the same wind, input, recovery and HUD implementation as Build 043. Release metadata changed in the version header and Windows version resource.

The Windows test set covers wind scaling, weather transitions, settings recovery, paused input, the HUD, character-switch state changes and reader compatibility. The reader lifecycle fixtures exercise four protocol versions. These tests use simulated readings. The offscreen HUD examples show the mod renderer with synthetic weather.

Useful checks after installation include loading a save, comparing Manual with Vanilla, changing characters and fast travelling. Check F10 after normal movement resumes. A normal handoff can succeed without incrementing the alternate reader counter.

Compatibility depends on the game executable, CDAL database and loaded providers. Unrecognised builds retain the ordinary BSX path. Offline results cannot establish frame rates in the game or compatibility with every mod combination.

Both the development tree and a clean copy of the public sources passed all 16 Release CTest cases on Windows. Additional checks covered five synthetic 24-hour sessions, three Gust Guard runs, 17 extended suites, 10,000 simulated character switch cycles and 1,472 offscreen frame comparisons. The extended suites include internal fixtures outside this source distribution.
