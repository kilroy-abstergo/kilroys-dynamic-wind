# Build 046 validation

The public build retains the wind logic tested in Build 045. The x64 offline checks cover 108 held adjustments, six sampling rates, simultaneous quiet and active wind readings, controller handoffs and a sustained increase in native wind. The test also checks that a lull can reach zero and a storm can pass through at full strength.

In a synthetic replay at 16 ms intervals, the displayed Adaptive multiplier went from 65% to 100% in 272 ms after a direct edit. The same replay with the previous weather response took 3408 ms. These numbers describe the filter in the test, not rendering latency.

# Build 044 validation

The player binaries use the same wind, input, recovery and HUD implementation as Build 043. Release metadata changed in the version header and Windows version resource.

The Windows test set covers wind scaling, weather transitions, settings recovery, paused input, the HUD, character-switch state changes and reader compatibility. The reader lifecycle fixtures exercise four protocol versions. These tests use simulated readings. The offscreen HUD examples show the mod renderer with synthetic weather.

Useful checks after installation include loading a save, comparing Manual with Vanilla, changing characters and fast travelling. Check F10 after normal movement resumes. A normal handoff can succeed without incrementing the alternate reader counter.

Compatibility depends on the game executable, CDAL database and loaded providers. Unrecognised builds retain the ordinary BSX path. Offline results cannot establish frame rates in the game or compatibility with every mod combination.

Both the development tree and a clean copy of the public sources passed all 16 Release CTest cases on Windows. Additional checks covered five synthetic 24-hour sessions, three Gust Guard runs, 17 extended suites, 10,000 simulated character switch cycles and 1,472 offscreen frame comparisons. The extended suites include internal fixtures outside this source distribution.
