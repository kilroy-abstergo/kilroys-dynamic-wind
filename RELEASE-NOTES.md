# Kilroy's Dynamic Wind 1.8.38 · Build 044

## A calmer return to Pywel

When a storm breaks or you regain control after travelling, a big drop in wind now starts more gently. If another storm rolls in, the wind can build again straight away. Your saved strength stays yours.

### What's new since Build 035

- **See the last minute of wind.** F10 plots the target and the applied percentage together. The filter reading stays fixed while the panel is open. Close and reopen it for a fresh snapshot.
- **Get feedback when you ask for it.** F7 and F8 bring up the compact slider. Automatic saves, ordinary weather changes and successful recovery stay quiet. The short startup card says **Initializing**.
- **Spend less time guessing.** A persistent problem can show an explanation with a suggested action. Brief interruptions stay quiet. Ten separate occurrences of the same monitored fault within 30 seconds can trigger one warning.
- **Recover after interruptions.** The reader checks for a usable field after character changes. A separate recovery path on game executable 1.0.0.4014 can help if the normal reading remains unavailable. The mod waits through protected loads and cutscenes.
- **Work alongside other weather controls.** Smart lets Adaptive yield during a reported override and checks for stable readings before resuming. A game event can also produce an override.
- **Tune dry gusts.** Optional Gust Guard softens sustained peaks. Wind-only lift adjusts the response to a wind-only weather reading. Both preserve the existing response at their default values.

### Upgrading

Back up your INI, its recovery copy and the previous Kilroy binaries. Use one core and update the reader at the same time if you use Adaptive. Existing settings are retained. If you last used Build 019, Reload is now unassigned by default. Rebind it in F5 if you need it.

See the [installation guide](README.md) and [troubleshooting notes](KNOWN_ISSUES.md).
