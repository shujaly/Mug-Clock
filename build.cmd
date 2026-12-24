@echo off
rem Builds MugClock.exe with the Visual Studio 2022 Build Tools. "build dev" makes out\dev.exe instead, which draws into files.
rem Both can run at the same time.
setlocal
if not defined VSCMD_VER call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
cd /d "%~dp0"
set KIND=app
if "%1"=="dev" set KIND=dev
if not exist out\%KIND% mkdir out\%KIND%
rc /nologo /c65001 /fo out\%KIND%\app.res res\app.rc || exit /b 1
set SHARED=src\clock.cpp src\raster.cpp src\text.cpp src\picture.cpp src\settings.cpp src\view.cpp src\match.cpp src\screen.cpp src\reader.cpp src\follow.cpp src\behind.cpp
set FLAGS=/nologo /std:c++20 /O2 /MT /EHsc /utf-8 /W4 /MP /DUNICODE /D_UNICODE /Foout\%KIND%\ /Fdout\%KIND%\
set LIBS=user32.lib gdi32.lib ole32.lib windowscodecs.lib dwrite.lib shell32.lib dwmapi.lib advapi32.lib d3d11.lib windowsapp.lib delayimp.lib /DELAYLOAD:d3d11.dll
if "%KIND%"=="dev" (
  cl %FLAGS% src\dev.cpp src\dev_look.cpp src\detect.cpp %SHARED% out\dev\app.res /Fe:out\dev.exe /link %LIBS% || exit /b 1
) else (
  cl %FLAGS% /GL /Gy /Gw src\main.cpp src\overlay.cpp src\window.cpp src\detect.cpp %SHARED% out\app\app.res /Fe:MugClock.exe /link /LTCG /OPT:REF /OPT:ICF /SUBSYSTEM:WINDOWS /MANIFEST:EMBED /MANIFESTINPUT:res\app.manifest %LIBS% || exit /b 1
)
exit /b 0
