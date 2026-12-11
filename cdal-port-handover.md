# Kilroy's Dynamic Wind — CDAL handover

## Verdict

**Fully ported** — independent SDK implementation; all game addresses/hooks use CDAL. Code completion is distinct from live release validation.

## Works now

- Exact-database, required-ID and instruction-contract gates, with safe native fallback on recognized failure.
- Register-preserving final-result filter for Weather::GetDustIntensity.
- Live wind scaling and default controls demonstrated in game; textured HUD and startup welcome observed.
- Configurable hotkeys and animated timing pass offline checks. See VALIDATION.md for pending live tests.

## Off until you do something

None.

## I could not do

None.

## Done means

- [x] DllMain checks the process and starts a worker; CDAL and configuration work occur outside DllMain.
- [x] Worker initializes CDAL and logs errors.
- [x] One feature require lists all three used IDs; missing IDs or failed hook disable the feature with a reason.
- [x] No hardcoded game addresses or scanning signatures. Byte arrays validate the documented instruction contracts only.
- [x] Game hook uses the public CDAL manager with Kilroy's owner name, priority zero and checked installation.
- [x] No bundled third-party program to port; official CDAL and ASI loader remain separate dependencies.
- [x] No game file size/hash/version allowlist; exact database and semantic instruction gates determine support.
- [x] CDAL_SHARED and unmodified cdal.lib are used; no directly embedded hook library.
- [x] No cdal.dll bundled; applicable license and third-party notices included.
- [x] Release x64 build and offline checks pass. Live validation is recorded honestly in VALIDATION.md.

Optional enrollment (not submitted): from the source directory, use `cdal-studio enroll --name "Kilroy's Dynamic Wind" --author kilroyza --source . --code --print`, then review the output before submitting to the official CDAL project. No automatic third-party submission is performed.
