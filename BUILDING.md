# Build from source

Requires Windows x64, Visual Studio C++ tools (MSVC, Windows SDK and MASM) and the unmodified [official CDAL SDK 0.9.1](https://github.com/cdal-dev/CDAL/releases/tag/v0.9.1). Extract the SDK separately; no game installation or another mod is required to compile or run the offline tests.

## CMake

Use CMake 3.28 or later with a generator supporting your Visual Studio installation:

```powershell
cmake -S . -B build-release -A x64 -DCDAL_SDK="C:/path/to/CDAL-SDK"
cmake --build build-release --config Release
ctest --test-dir build-release -C Release --output-on-failure
```

Output: `build-release/Release/KilroyDynamicWind.asi`. The test writes `build-release/hud-preview.png`.

## Without CMake

In an **x64 Native Tools Command Prompt for Visual Studio**:

```bat
set "CDAL_SDK=C:\path\to\CDAL-SDK"
build.cmd
```

Output and tests are in `build/`. Both routes use the dynamic MSVC runtime and unmodified CDAL import library.

## Releases

`src/version.h` is the binary version source of truth. Bump version/build for each changed deliverable and update the INI, README, changelog and validation record. Never silently replace a published archive with different bytes under the same version.

Ship only our ASI, default INI, documentation and applicable licenses. Never bundle `cdal.dll`, game files, saved games, another author's mod or local logs. Keep SDK/runtime dependencies external. Record SHA-256 checksums.

Run `cdal-studio check` against the clean source and review `FEATURES.md` and `cdal-port-handover.md`. Offline tests do not replace the in-game checklist in `VALIDATION.md`.

## Implementation

The assembly wrapper calls the native getter, then scales the low float of XMM0 while preserving native post-call general registers, RFLAGS and other XMM lanes. CDAL publishes the next-function pointer before enabling its managed hook. Optimized game callers can depend on these private register semantics; keep the assembly ABI probe when changing this code.

The dedicated UI worker uses a click-through, nonactivating owned layered window and a thread-local DPI context. It never changes process-wide DPI or the native HUD. No allocation, logging or file I/O runs in the getter filter.
