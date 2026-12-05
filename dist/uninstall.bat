@echo off
setlocal EnableExtensions
title Soulbringer Modern - uninstall
cd /d "%~dp0"

echo Soulbringer Modern uninstaller
echo.
call :restore "."
call :restore "data\Stealth\Render"
if exist "data\Stealth\Render\SoulbringerModern.ini" del "data\Stealth\Render\SoulbringerModern.ini"
rem bundled tools: only if install.bat put them there (marker); the player's own copies stay
if exist "SoulbringerModern\dxwrapper.installed" (
    if exist "ddraw.dll" del "ddraw.dll"
    if exist "dxwrapper.dll" del "dxwrapper.dll"
    del "SoulbringerModern\dxwrapper.installed"
    echo   ddraw.dll, dxwrapper.dll removed ^(DXWrapper^). Most systems need a wrapper to run
    echo   the game: put a ddraw.dll wrapper back if the game no longer starts.
) else if exist "SoulbringerModern\ddrawcompat.installed" (
    if exist "ddraw.dll" del "ddraw.dll"
    del "SoulbringerModern\ddrawcompat.installed"
    echo   ddraw.dll removed ^(DDrawCompat, from an earlier Soulbringer Modern^).
) else (
    if exist "ddraw.dll" echo   ddraw.dll was not installed by Soulbringer Modern - left alone
)
if exist "scripts\sbm_display.asi" (
    del "scripts\sbm_display.asi"
    rd "scripts" 2>nul
    echo   scripts\sbm_display.asi removed ^(display module^)
)
if exist "SoulbringerModern\dsoal.installed" (
    if exist "dsound.dll" del "dsound.dll"
    if exist "dsoal-aldrv.dll" del "dsoal-aldrv.dll"
    del "SoulbringerModern\dsoal.installed"
    echo   dsound.dll, dsoal-aldrv.dll removed ^(DSOAL^)
) else (
    if exist "dsound.dll" echo   dsound.dll was not installed by Soulbringer Modern - left alone
)
echo.
echo Done. The original renderer is restored.
echo You can delete SoulbringerModern.ini, the SoulbringerModern folder,
echo install.bat and uninstall.bat yourself.
echo.
pause
exit /b 0

:restore
set "DIR=%~1"
if not exist "%DIR%\D3d7Lib_orig.dll" exit /b 0
if exist "%DIR%\D3d7Lib.dll" del "%DIR%\D3d7Lib.dll"
ren "%DIR%\D3d7Lib_orig.dll" "D3d7Lib.dll" && echo   %DIR%\D3d7Lib.dll restored
exit /b 0
