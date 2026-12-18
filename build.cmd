@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
if errorlevel 1 (
    call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
)
if errorlevel 1 (
    echo ERROR: Visual Studio 2022 x64 Build Tools not found.
    exit /b 1
)
if not exist build mkdir build
lib /nologo /DEF:src\ViceHook.def /MACHINE:X64 /OUT:build\ViceHook.lib
if errorlevel 1 exit /b 2
cl /nologo /O2 /LD /EHsc /MT /W3 /std:c++17 src\IslamicGTA.cpp build\ViceHook.lib user32.lib /Fo:build\IslamicGTA.obj /Fe:build\IslamicGTA.asi
if errorlevel 1 exit /b 3
echo Build succeeded: build\IslamicGTA.asi
