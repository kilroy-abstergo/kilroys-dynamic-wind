@echo off
setlocal
cd /d "%~dp0"
if not defined CDAL_SDK (
  echo Set CDAL_SDK to the extracted official CDAL SDK directory first.
  exit /b 1
)
where cl >nul 2>nul
if errorlevel 1 (
  echo Run this from an x64 Native Tools Command Prompt for Visual Studio.
  exit /b 1
)
if not exist build mkdir build
rc /nologo /fo build\version.res src\version.rc
if errorlevel 1 exit /b 1
ml64 /nologo /c /Fo build\wind_thunk.obj src\wind_thunk.asm
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /O2 /MD /W4 /DCDAL_SHARED /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"%CDAL_SDK%\include" /Isrc /Fo:build\ /LD src\KilroyDynamicWind.cpp src\hud.cpp src\wind_thunk_data.cpp build\wind_thunk.obj build\version.res "%CDAL_SDK%\lib\cdal.lib" user32.lib gdi32.lib gdiplus.lib /link /OUT:build\KilroyDynamicWind.asi /INCREMENTAL:NO
if errorlevel 1 exit /b 1
ml64 /nologo /c /Fo build\abi_probe.obj tests\abi_probe.asm
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /O2 /MD /W4 /DNOMINMAX /DWIN32_LEAN_AND_MEAN /Isrc /Fo:build\ tests\tests.cpp src\hud.cpp src\wind_thunk_data.cpp build\wind_thunk.obj build\abi_probe.obj user32.lib gdi32.lib gdiplus.lib /Fe:build\wind-tests.exe
if errorlevel 1 exit /b 1
build\wind-tests.exe build\hud-preview.png build\welcome-preview.png
exit /b %errorlevel%
