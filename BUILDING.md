# Build from source

Use Windows x64 with MSVC, the Windows SDK, the x64 assembler and the resource compiler. The command build uses the bundled HUD artwork generator. No game installation is required to build or run the offline tests.

1. Obtain the official [CDAL SDK](https://github.com/cdal-dev/CDAL) with the matching BSX headers. The release build used the 0.10.0 SDK. The expected tree contains `include/cdal/cdal.hpp`, `lib/cdal.lib` and `bsx/include/bsx/world.h`.
2. Extract the source in a writable directory. Open an **x64 Native Tools Command Prompt** there and point `CDAL_SDK` at the SDK root.
3. Run the command build.

```bat
set "CDAL_SDK=C:\SDK\CDAL"
build.cmd
```

The build produces `build\KilroyDynamicWind.asi` and `build\KilroyWindWeather.dll`. It also builds local test fixtures, including substitute ASIs in reader test subfolders. Only the two files directly inside **build** are mod binaries. Never copy a fixture directory into the game.

## Alternative CMake build

Use CMake 3.28 or later with Ninja from the same prompt.

```bat
cmake -S . -B build-cmake -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build-cmake
ctest --test-dir build-cmake --output-on-failure
```

Use `build.cmd` for the separate four-version reader lifecycle tests. To replay a synthetic day after the command build, run `build\worker-tests.exe --day 4014`. The test uses temporary files and synthetic inputs. It does not launch the game.

## Sources

The environmental wind filter lives in `src/KilroyDynamicWind.cpp` and the x64 thunk. The reader in `src/weather_bridge.cpp` publishes field snapshots for Adaptive. The worker handles settings, transitions, fault confirmation and HUD rendering. The public read-only interface is in `src/kilroy_wind_api.h` with examples under `examples/`.

Keep the original MIT license and the notices in `licenses/` when redistributing. CDAL, BSX and the game are separate dependencies.
