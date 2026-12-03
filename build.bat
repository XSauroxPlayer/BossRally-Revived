@echo off
rem Builds wrapper\build\ddraw\Release\ddraw.dll and wrapper\build\launcher\Release\BossRally.exe (32-bit)
rem and copies them, with the default BossRallyRevived.ini, into game\ (made by tools\build.py).
rem Needs Visual Studio 2022 with the C++ desktop tools.
setlocal
set "CMAKE=%ProgramFiles%\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if not exist "%CMAKE%" set CMAKE=cmake
cd /d "%~dp0"
if not exist wrapper\build\CMakeCache.txt (
    "%CMAKE%" -S wrapper -B wrapper\build -A Win32 || exit /b 1
)
"%CMAKE%" --build wrapper\build --config Release --target ddraw launcher -- /m /v:minimal || exit /b 1
if exist game\BRD3D.dll (
    copy /y wrapper\build\ddraw\Release\ddraw.dll game\ >nul
    copy /y wrapper\build\launcher\Release\BossRally.exe game\ >nul
    if not exist game\BossRallyRevived.ini copy /y wrapper\BossRallyRevived.ini game\ >nul
    echo game\ddraw.dll, game\BossRally.exe updated
) else (
    echo game\ not built yet: run python tools\build.py
)
