# Validation — 2026-12-11

Release: **0.1.0-preview.6, build 006**. Early preview, not a broad compatibility certification.

## Offline checks

- MSVC x64 Release build succeeds through CMake without compiler warnings.
- CTest: 1/1 suite passes, **101,303 assertions**. This includes 50,000 randomized native-path comparisons; the assertion count is not a count of independent test scenarios.
- Real assembly ABI probe compares native versus filtered general registers, flags and XMM0–5 across 32 calls, including NaN, infinity, negative and disabled cases.
- Contract mutations, invalid numeric settings, endpoint bounds and paired telemetry are checked.
- Hotkey parser, all function keys, disabled bindings, duplicate detection, exact modifiers, focus gating and hold/release repeat are checked.
- Welcome/slider timing and monotonic entrance/exit are checked. Both cards produce nontransparent pixels at four sizes.
- Default HUD previews use the actual renderer, not concept artwork.

## In-game evidence so far

Windows 11, 5120×1440, Crimson Desert game 2.07.01 / executable 1.0.0.4014, official CDAL 0.9.1 with exact database 1.0.0.4014.

- Build 002: actual getter calls scaled proportionally; user confirmed the wind effect. F7/F8 held repeat and saved values worked.
- Build 003: user confirmed the HUD appeared. Logs confirm 906×208 presentation, F10 native-100% toggle and return to configured 30%.
- Build 005: installed and observed the versioned welcome card at startup with persisted 30%. The tool was interrupted before visually confirming its full slide-out. Timing is verified offline.
- Build 006: installed, exact CDAL database matched, retained 30%, and user confirmed the welcome card disappears correctly and F7/F8 still display the slider. Remapped modifier combinations are verified offline; a live remapping session is not yet recorded.

## Release scope and follow-up

- Installation, startup persistence, welcome disappearance and default slider are confirmed on the owner's machine.
- The preview packages source and runtime separately with licenses and checksums. No game files, third-party mod files, local logs or CDAL runtime are bundled.
- Follow-up testing: live remapped chords, disabled hotkeys, background focus and a full reversible uninstall/reinstall cycle. These are not claimed as verified.

## Explicitly untested

Legitimate Steam achievement unlock; long sessions; different computers; alternate DPI and multi-monitor layouts; exclusive fullscreen; arbitrary mod combinations; mod managers; future patches. No claim of universal compatibility, guaranteed achievements or crash-proof behavior.
