@echo off
setlocal
cd /d "%~dp0.."
if not exist build\reader-fixture mkdir build\reader-fixture
cl /nologo /EHsc /O2 /LD /Fobuild\reader-fixture\ tests\reader_core_stub.cpp /link /OUT:build\reader-fixture\KilroyDynamicWind.asi /IMPLIB:build\reader-fixture\fixture.lib /INCREMENTAL:NO
if errorlevel 1 exit /b 1
cl /nologo /EHsc /O2 /std:c++17 /I"%CDAL_SDK%\bsx\include" /Fobuild\reader-fixture\ tests\reader_lifecycle.cpp /Fe:build\reader-fixture\reader-tests.exe
if errorlevel 1 exit /b 1
build\reader-fixture\reader-tests.exe "%cd%\build\KilroyWindWeather.dll" "%cd%\build\reader-fixture\KilroyDynamicWind.asi"
if errorlevel 1 exit /b 1
if not exist build\reader-v2 mkdir build\reader-v2
cl /DCHECK_V2 /nologo /EHsc /O2 /LD /Fobuild\reader-v2\ tests\reader_core_stub.cpp /link /OUT:build\reader-v2\KilroyDynamicWind.asi /IMPLIB:build\reader-v2\fixture.lib /INCREMENTAL:NO
if errorlevel 1 exit /b 1
cl /DCHECK_V2 /nologo /EHsc /O2 /std:c++17 /I"%CDAL_SDK%\bsx\include" /Fobuild\reader-v2\ tests\reader_lifecycle.cpp /Fe:build\reader-v2\reader-tests.exe
if errorlevel 1 exit /b 1
build\reader-v2\reader-tests.exe "%cd%\build\KilroyWindWeather.dll" "%cd%\build\reader-v2\KilroyDynamicWind.asi"
exit /b %errorlevel%
