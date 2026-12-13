# Build Kilroy's Dynamic Wind 1.3.13 on Windows

Use the source archive for Build 019 or check out tag `v1.3.13`. Work in a new writable folder, separate from the game.

1. Install Visual Studio with MSVC x64 C++ tools, MASM and a Windows SDK. The release was checked with Visual Studio 18.
2. Extract the [CDAL 0.9.2 SDK](https://github.com/cdal-dev/CDAL/releases/tag/v0.9.2) separately. Its root must contain `include/cdal/cdal.hpp`, `lib/cdal.lib` and `bsx/include`.
3. Open the x64 Native Tools Command Prompt in the project root and set `CDAL_SDK` to that root. Run the commands below with your own SDK path.

```bat
set "CDAL_SDK=C:\SDKs\CDAL-0.9.2"
build.cmd
```

The script builds `build\KilroyDynamicWind.asi` and `build\KilroyWindWeather.dll`, then runs offline tests. It does not install files into Crimson Desert. Run it without arguments. The SDK itself is distributed separately.

## Alternative CMake build

CMake 3.28+ and Ninja can run a smaller test suite from the same prompt.

```bat
cmake -S . -B build-cmake -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release -DCMAKE_MSVC_DEBUG_INFORMATION_FORMAT=Embedded
cmake --build build-cmake
ctest --test-dir build-cmake --output-on-failure
```

The core uses CDAL API 10 and checks the matching game database at runtime. The weather reader uses the BSX SDK headers. See [validation](VALIDATION.md) for tested versions. The release archive checksums cover the published files. Recompilation may change timestamps and binary hashes.
