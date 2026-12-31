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
if errorlevel 1 exit /b 1
if not exist build\reader-v3 mkdir build\reader-v3
cl /DCHECK_V2 /DCHECK_V3 /nologo /EHsc /O2 /LD /Fobuild\reader-v3\ tests\reader_core_stub.cpp /link /OUT:build\reader-v3\KilroyDynamicWind.asi /IMPLIB:build\reader-v3\fixture.lib /INCREMENTAL:NO
if errorlevel 1 exit /b 1
cl /DCHECK_V2 /DCHECK_V3 /nologo /EHsc /O2 /std:c++17 /I"%CDAL_SDK%\bsx\include" /Fobuild\reader-v3\ tests\reader_lifecycle.cpp /Fe:build\reader-v3\reader-tests.exe
if errorlevel 1 exit /b 1
build\reader-v3\reader-tests.exe "%cd%\build\KilroyWindWeather.dll" "%cd%\build\reader-v3\KilroyDynamicWind.asi"
if errorlevel 1 exit /b 1
if not exist build\reader-v4 mkdir build\reader-v4
cl /DCHECK_V2 /DCHECK_V3 /DCHECK_V4 /nologo /EHsc /O2 /std:c++17 /LD /Fobuild\reader-v4\ tests\reader_core_stub.cpp /link /OUT:build\reader-v4\KilroyDynamicWind.asi /IMPLIB:build\reader-v4\fixture.lib /INCREMENTAL:NO
if errorlevel 1 exit /b 1
cl /DCHECK_V2 /DCHECK_V3 /DCHECK_V4 /nologo /EHsc /O2 /std:c++17 /I"%CDAL_SDK%\bsx\include" /Fobuild\reader-v4\ tests\reader_lifecycle.cpp /Fe:build\reader-v4\reader-tests.exe
if errorlevel 1 exit /b 1
build\reader-v4\reader-tests.exe "%cd%\build\KilroyWindWeather.dll" "%cd%\build\reader-v4\KilroyDynamicWind.asi"
if errorlevel 1 exit /b 1
if not exist build\reader-v5 mkdir build\reader-v5
cl /DCHECK_V2 /DCHECK_V3 /DCHECK_V4 /DCHECK_V5 /nologo /EHsc /O2 /std:c++17 /LD /Fobuild\reader-v5\ tests\reader_core_stub.cpp /link /OUT:build\reader-v5\KilroyDynamicWind.asi /IMPLIB:build\reader-v5\fixture.lib /INCREMENTAL:NO
if errorlevel 1 exit /b 1
cl /DCHECK_V2 /DCHECK_V3 /DCHECK_V4 /DCHECK_V5 /nologo /EHsc /O2 /std:c++17 /I"%CDAL_SDK%\bsx\include" /Fobuild\reader-v5\ tests\reader_lifecycle.cpp /Fe:build\reader-v5\reader-tests.exe
if errorlevel 1 exit /b 1
build\reader-v5\reader-tests.exe "%cd%\build\KilroyWindWeather.dll" "%cd%\build\reader-v5\KilroyDynamicWind.asi"
if errorlevel 1 exit /b 1
if not exist build\reader-v6 mkdir build\reader-v6
cl /DCHECK_V2 /DCHECK_V3 /DCHECK_V4 /DCHECK_V5 /DCHECK_V6 /nologo /EHsc /O2 /std:c++17 /LD /Fobuild\reader-v6\ tests\reader_core_stub.cpp /link /OUT:build\reader-v6\KilroyDynamicWind.asi /IMPLIB:build\reader-v6\fixture.lib /INCREMENTAL:NO
if errorlevel 1 exit /b 1
cl /DCHECK_V2 /DCHECK_V3 /DCHECK_V4 /DCHECK_V5 /DCHECK_V6 /nologo /EHsc /O2 /std:c++17 /I"%CDAL_SDK%\bsx\include" /Fobuild\reader-v6\ tests\reader_lifecycle.cpp /Fe:build\reader-v6\reader-tests.exe
if errorlevel 1 exit /b 1
build\reader-v6\reader-tests.exe "%cd%\build\KilroyWindWeather.dll" "%cd%\build\reader-v6\KilroyDynamicWind.asi"
exit /b %errorlevel%
