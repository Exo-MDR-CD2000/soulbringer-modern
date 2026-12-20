@echo off
rem Never put a path into a ( ) block through %...%: a ")" in it, as in "C:\Program Files (x86)\...",
rem ends the block early and cmd stops before anything shows (see install.bat).
setlocal EnableExtensions DisableDelayedExpansion
title Soulbringer Modern - uninstall
pushd "%~dp0" || goto :nofolder
set "SBM_ELEV=/c ""%~f0" elevated %*""

echo Soulbringer Modern uninstaller
echo.
rem the game folder must be writable (under Program Files it needs administrator rights)
set ELEVATED=0
for %%A in (%*) do if /i "%%~A"=="elevated" set ELEVATED=1
call :can_write
if errorlevel 1 if "%ELEVATED%"=="1" (
    echo ERROR: the game folder cannot be changed, even with administrator rights.
    echo Check that the game is not running and that no other program locks its files.
    goto :fail
)
if errorlevel 1 goto :elevate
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
if exist "SoulbringerModern.exe" (
    del "SoulbringerModern.exe"
    echo   SoulbringerModern.exe removed ^(launcher; the game's own Soulbringer.exe is untouched^)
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

rem ---- 0 when a file can be made in the game folder and in data\Stealth\Render
:can_write
set "PROBE=sbm_write_test_%RANDOM%.tmp"
(echo test>"%PROBE%") 2>nul
if not exist "%PROBE%" exit /b 1
del "%PROBE%" >nul 2>&1
if not exist "data\Stealth\Render\" exit /b 0
(echo test>"data\Stealth\Render\%PROBE%") 2>nul
if not exist "data\Stealth\Render\%PROBE%" exit /b 1
del "data\Stealth\Render\%PROBE%" >nul 2>&1
exit /b 0

rem ---- start uninstall.bat again with administrator rights (Windows asks first)
:elevate
echo The game folder cannot be changed without administrator rights
echo ^(usual under C:\Program Files or C:\Program Files ^(x86^)^).
echo Windows will ask for permission; the uninstaller then continues in a new window.
powershell -NoProfile -Command "Start-Process -FilePath $env:ComSpec -ArgumentList $env:SBM_ELEV -Verb RunAs -ErrorAction Stop" >nul 2>&1
if errorlevel 1 (
    echo.
    echo ERROR: administrator rights were not given. Right-click uninstall.bat and
    echo choose "Run as administrator".
    goto :fail
)
exit /b 0

:nofolder
echo ERROR: could not open the folder of uninstall.bat:
echo   %~dp0
pause
exit /b 1

:fail
echo.
echo Nothing more was changed.
pause
exit /b 1
