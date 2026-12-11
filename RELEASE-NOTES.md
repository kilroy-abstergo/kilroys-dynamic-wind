# v0.1.0-preview.6 — build 006

First public preview of Kilroy's Dynamic Wind for Crimson Desert.

- Adjustable 0–100% shared wind/dust intensity, default 10%.
- Hold F7/F8 to adjust, F10 to toggle native strength and F9 to reload settings.
- Remappable hotkeys with Ctrl/Alt/Shift, per-action NONE and global hotkey disable.
- Textured charcoal/gold slider and a versioned welcome banner with slide-in/out.
- Exact CDAL database and instruction checks, safe native fallback on recognized incompatibility.
- Original source released under MIT; CDAL dependencies retain their own licenses.

Requires separately installed official **CDAL 0.9.1** and a working x64 ASI loader. Do not enable another wind-intensity mod alongside this one. Use borderless/windowed mode for the desktop HUD. When updating, replace only the ASI to retain settings.

Tested on one Windows 11 PC at 5120×1440 with game 2.07.01 / executable 1.0.0.4014 and CDAL 0.9.1. The owner confirmed wind adjustment, default slider and welcome disappearance. Offline suite passes 101,303 assertions, including assembly ABI checks and hotkey/animation tests. Remapped chords have not yet been exercised in a recorded live session.

Achievements, future patches, broad mod combinations, exclusive fullscreen and other hardware layouts are not certified. The mod makes no Steam API or save edits. See VALIDATION.md for limits.

AI disclosure: implementation, procedural HUD artwork, tests and documentation were generated using OpenAI Codex under Kilroy's direction. See README.md for full credits and dependency links.
