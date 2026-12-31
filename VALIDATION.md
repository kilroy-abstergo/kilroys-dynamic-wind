# Build 074 validation

The release uses CDAL SDK 0.11.0 with BSX 0.9.0 headers. The 17 offline tests cover the wind worker, reader fallback, load barriers, HUD redraws and settings. The reader lifecycle fixtures exercise V1 through V6. The development build also passed 17 tests against SDK 0.10.0.

In synthetic Classic replays, Smart resumed after one second and the displayed wind reached the rounded target in 3.87 to 4.82 seconds from the first playable reading. A short dry gap must be followed by fresh agreement. The 750 ms cutoff for stale data still applies.

Precipitation is a relative controller reading. Only matching player and controller weather with no override and three valid observations can soften wet lift. Storms keep priority. Confirm the range in gameplay before interpreting it as intensity.

This build has no live gameplay results yet. Verify dry travel, cutscenes, light and heavy rain, snow, FPS and interruption recovery. The support report records wet_polls_scaled, wet_polls_override and wet_polls_missing. A confirmed fix for the previously reported freeze is still outstanding.
