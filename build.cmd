@echo off
setlocal
cd /d "%~dp0"
if not defined CDAL_SDK (
  echo Set CDAL_SDK to the extracted official 0.9.1 or 0.9.2 SDK.
  exit /b 1
)
where cl >nul 2>nul
if errorlevel 1 (
  echo Use the x64 Native Tools Command Prompt for Visual Studio.
  exit /b 1
)
if not exist build mkdir build
if not "%~1"=="" (
  echo Unknown build variant.
  exit /b 2
)
set "FLAGS=/nologo /std:c++17 /EHsc /O2 /MD /W4 /utf-8 /DNOMINMAX /DWIN32_LEAN_AND_MEAN /Isrc"
rc /nologo /fo build\version.res src\version.rc
if errorlevel 1 exit /b 1
cl %FLAGS% /Fobuild\ tools\bake_valley.cpp /Fe:build\kdw-bake.exe
if errorlevel 1 exit /b 1
build\kdw-bake.exe build\valley.bin build\valley.rc
if errorlevel 1 exit /b 1
rc /nologo /fo build\valley.res build\valley.rc
if errorlevel 1 exit /b 1
ml64 /nologo /c /Fo build\wind_thunk.obj src\wind_thunk.asm
if errorlevel 1 exit /b 1
cl %FLAGS% /DCDAL_SHARED /I"%CDAL_SDK%\include" /Fobuild\ /LD /DKDW_PACKED_VALLEY src\KilroyDynamicWind.cpp src\hud.cpp src\valley_resource.cpp build\valley.res src\wind_thunk_data.cpp build\wind_thunk.obj build\version.res "%CDAL_SDK%\lib\cdal.lib" version.lib delayimp.lib user32.lib gdi32.lib gdiplus.lib /link /DELAYLOAD:cdal.dll /OUT:build\KilroyDynamicWind.asi /INCREMENTAL:NO
if errorlevel 1 exit /b 1
rc /nologo /d KDW_READER /fo build\reader.res src\version.rc
if errorlevel 1 exit /b 1
cl %FLAGS% /I"%CDAL_SDK%\bsx\include" /Fobuild\ /LD src\weather_bridge.cpp build\reader.res /link /OUT:build\KilroyWindWeather.dll /INCREMENTAL:NO
if errorlevel 1 exit /b 1
ml64 /nologo /c /Fo build\abi_probe.obj tests\abi_probe.asm
if errorlevel 1 exit /b 1
cl %FLAGS% /Fobuild\ /DKDW_PACKED_VALLEY tests\tests.cpp src\hud.cpp src\valley_resource.cpp build\valley.res src\wind_thunk_data.cpp build\wind_thunk.obj build\abi_probe.obj user32.lib gdi32.lib gdiplus.lib /Fe:build\wind-tests.exe
if errorlevel 1 exit /b 1
cl %FLAGS% /I"%CDAL_SDK%\bsx\include" /Fobuild\ tests\atmosphere_tests.cpp src\hud.cpp user32.lib gdi32.lib gdiplus.lib /Fe:build\atmosphere-tests.exe
if errorlevel 1 exit /b 1
build\wind-tests.exe build\hud-preview.png build\welcome-preview.png
if errorlevel 1 exit /b 1
build\atmosphere-tests.exe "%cd%\build"
if errorlevel 1 exit /b 1
cl %FLAGS% /Fobuild\ tests\cmm_tests.cpp /Fe:build\cmm-tests.exe
if errorlevel 1 exit /b 1
build\cmm-tests.exe
if errorlevel 1 exit /b 1
cl %FLAGS% /Fobuild\ tests\response_tests.cpp /Fe:build\response-tests.exe
if errorlevel 1 exit /b 1
build\response-tests.exe
if errorlevel 1 exit /b 1
cl %FLAGS% /Fobuild\ tests\offline\resume.cpp /Fe:build\resume-tests.exe
if errorlevel 1 exit /b 1
build\resume-tests.exe
if errorlevel 1 exit /b 1
cl %FLAGS% /DKDW_TEST_CONSUMER /Fobuild\ examples\read_wind.cpp /Fe:build\client-test.exe
if errorlevel 1 exit /b 1
build\client-test.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c11 /W4 /WX /Isrc /c tests\offline\contract.c /Fobuild\contract.obj
if errorlevel 1 exit /b 1
cl %FLAGS% /WX /Fobuild\ tests\offline\clouds.cpp /Fe:build\clouds-tests.exe
if errorlevel 1 exit /b 1
build\clouds-tests.exe
if errorlevel 1 exit /b 1
cl %FLAGS% /Fobuild\ tests\offline\cadence.cpp /Fe:build\cadence-tests.exe
if errorlevel 1 exit /b 1
build\cadence-tests.exe
if errorlevel 1 exit /b 1
cl %FLAGS% /Fobuild\ tests\offline\consumer.cpp /Fe:build\consumer-tests.exe
if errorlevel 1 exit /b 1
build\consumer-tests.exe
if errorlevel 1 exit /b 1
cl %FLAGS% /Fobuild\ tests\runtime_probe.cpp /Fe:build\runtime-probe.exe
if errorlevel 1 exit /b 1
build\runtime-probe.exe
if errorlevel 1 exit /b 1
cl %FLAGS% /DCDAL_SHARED /I"%CDAL_SDK%\include" /Fobuild\ tests\offline\worker.cpp build\hud.obj build\wind_thunk_data.obj build\wind_thunk.obj "%CDAL_SDK%\lib\cdal.lib" version.lib delayimp.lib user32.lib gdi32.lib gdiplus.lib psapi.lib /Fe:build\worker-tests.exe /link /DELAYLOAD:cdal.dll /INCREMENTAL:NO
if errorlevel 1 exit /b 1
build\worker-tests.exe
if errorlevel 1 exit /b 1
cl %FLAGS% /Fobuild\ tests\offline\settings_io.cpp /Fe:build\settings-io-tests.exe
if errorlevel 1 exit /b 1
build\settings-io-tests.exe
if errorlevel 1 exit /b 1
cl %FLAGS% /WX /Fobuild\ tests\offline\reader_paths.cpp /Fe:build\reader-paths-tests.exe
if errorlevel 1 exit /b 1
build\reader-paths-tests.exe
if errorlevel 1 exit /b 1
cl %FLAGS% /WX /Fobuild\ tests\offline\crash_write.cpp /Fe:build\crash-tests.exe
if errorlevel 1 exit /b 1
build\crash-tests.exe
if errorlevel 1 exit /b 1
cl %FLAGS% /Fobuild\ tests\monitor_tests.cpp build\hud.obj user32.lib gdi32.lib gdiplus.lib /Fe:build\monitor-tests.exe
if errorlevel 1 exit /b 1
build\monitor-tests.exe build
if errorlevel 1 exit /b 1
call tests\Test-Switch.cmd
if errorlevel 1 exit /b 1
call tests\Test-Reader.cmd
exit /b %errorlevel%
