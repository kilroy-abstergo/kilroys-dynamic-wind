# Kilroy's Dynamic Wind

Independent C++ mod by Kilroy, implemented with the official CDAL SDK. No Calmer Dynamic Wind code, binaries or assets are included.

| Feature | Implementation | Gate / fallback |
|---|---|---|
| Proportional dynamic wind | CDAL Weather::GetDustIntensity result filter; original x64 assembly changes only XMM0 low float | One Feature.require call, exact CDAL database, resolved/verified IDs and instruction validation at entry and both documented path sites |
| Both native getter paths | Scale the native final result, retaining dynamic changes | Preserve all native register outputs and flags; no C++ callback around the getter; factor 1 before activation |
| F7 / F8 adjustment | 5 percentage-point steps, held-key repeat, 0–100% limits | Game foreground only |
| Configurable hotkeys | INI bindings, exact modifiers, per-action NONE and global disable | Validate names and duplicate chords; retain valid bindings after a bad reload |
| Welcome card | Original versioned card with 520 ms entrance and 600 ms exit | Once per process after initialization; optional StartupBanner=0 |
| Animated indicator | Original GDI+ textured charcoal/gold, click-through layered window | Borderless/windowed display; no game graphics hooks; hide when game loses focus |
| F10 toggle / F9 reload | Atomic effective factor and module-relative INI | Invalid settings leave effective wind at native 100%; display/log fault |
| Diagnostics | Getter counter, paired native/scaled result, own log | No I/O or allocation in the result filter |

No Steam API hooks, achievement edits, save edits, weather/time forcing, exe-on-disk changes or copied mod assets. Steam unlock behavior requires an actual legitimate unlock test; source scope alone is not a guarantee.

The CDAL SDK is used under its supplied source-available license. Ship its license and notices, but require users to install the official CDAL runtime separately.

The C ABI hook installation is the public CDAL hook manager, with owner and priority; it writes the assembly's next-function slot before enabling the hook. `cdal::hooks::Handle` owns the result. This avoids a race from copying a C++ wrapper's original pointer after installation. The assembly probe verifies volatile general registers, RFLAGS, XMM0 upper lanes and XMM1–5 across enabled and disabled calls, including non-finite inputs. XMM6–15 are never touched by the result filter.
