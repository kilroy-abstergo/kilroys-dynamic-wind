@echo off
setlocal
cd /d "%~dp0.."
if not exist build mkdir build
cl /nologo /std:c++17 /EHsc /O2 /MD /W4 /utf-8 /wd4191 /wd4996 /DNOMINMAX /DWIN32_LEAN_AND_MEAN /Isrc /I"%CDAL_SDK%\include" /I"%CDAL_SDK%\bsx\include" /Fobuild\ tests\offline\switch.cpp /Fe:build\switch-tests.exe || exit /b 1
build\switch-tests.exe
exit /b %errorlevel%
