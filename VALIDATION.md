# Build 019 validation

**13 December 2026 · Windows x64 · v1.3.13**

| Check | Result |
| --- | --- |
| Public source build | MSVC x64 and the CDAL 0.9.2 SDK built the core and reader in a clean folder. The build script passed the wind, HUD, Atmosphere, menu, settings, Response, timing, API and reader lifecycle tests. |
| In-game test | A manual install on Crimson Desert 2.07.01 (1.0.0.4014) with CDAL 0.9.2 and BSX 0.7.2 showed 5% requested and applied outdoors in Manual. Adaptive reached 0% and 10% in sunny conditions. |
| DMM 5.6.3 | In a disposable folder, fresh install, repeated import, upgrade from 018, disable, rollback and re-enable passed. Delete removed the matching INI. The separate reader remained in place. |
| Published downloads | The three GitHub player packages use the same bytes as the Nexus downloads. Their SHA-256 checksums and the source archive checksum are in the release assets. |

The in-game measurements describe the wind filter. They do not measure boat speed or each individual visual effect. Launching through DMM, achievement unlocks, every controller combination and all weather transitions remain unverified. The Windows version resource retains the prerelease file flag from the tested build. Check the version and build in F10.
