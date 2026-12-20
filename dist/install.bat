@echo off
rem Never put a path into a ( ) block through %...%: a path with ")" such as
rem "C:\Program Files (x86)\..." (where GOG and Steam install the game) ends the block early,
rem cmd stops with "... was unexpected at this time." and a double-clicked window closes before
rem anything shows (0.2.3 and earlier). Inside blocks paths are read with !...! (after parsing).
rem Delayed expansion is switched on only after the folder change, so a "!" in the path survives.
setlocal EnableExtensions DisableDelayedExpansion
title Soulbringer Modern - install
rem pushd: also works when the zip was extracted to a network path (\\server\share)
pushd "%~dp0" || goto :nofolder
rem for a second start with administrator rights (see :elevate)
set "SBM_ELEV=/c ""%~f0" elevated %*""
setlocal EnableDelayedExpansion

echo Soulbringer Modern installer
echo.

rem ---- must be run from the game folder (GOG or Steam release)
if not exist "SoulbringeVCnoeax.exe" if not exist "SoulbringeVC.exe" (
    echo ERROR: Soulbringer was not found in this folder:
    echo   !CD!
    echo Extract the whole Soulbringer Modern zip into the folder that contains
    echo SoulbringeVC.exe / SoulbringeVCnoeax.exe and run install.bat from there.
    echo Starting install.bat from inside the zip ^(without extracting^) does not work.
    goto :fail
)
if not exist "SoulbringerModern\D3d7Lib.dll" (
    echo ERROR: SoulbringerModern\D3d7Lib.dll is missing. Extract the whole zip.
    goto :fail
)

rem ---- the game folder must be writable (under Program Files it needs administrator rights)
set ELEVATED=0
for %%A in (%*) do if /i "%%~A"=="elevated" set ELEVATED=1
call :can_write
if errorlevel 1 (
    if "!ELEVATED!"=="1" (
        echo ERROR: the game folder cannot be changed, even with administrator rights:
        echo   !CD!
        echo Check that the game is not running and that no other program locks its files.
        goto :fail
    )
    goto :elevate
)

set INSTALLED=0
call :install_into "."
call :install_into "data\Stealth\Render"

if "%INSTALLED%"=="0" (
    echo ERROR: no D3d7Lib.dll renderer was found in the game folder.
    goto :fail
)

rem ---- bundled tools: "install.bat noddraw" / "noeax" (either or both) leave them out
rem      (noddraw: no DXWrapper; the name is kept from when DDrawCompat was bundled)
set NOEAX=0
set NODDRAW=0
for %%A in (%*) do (
    if /i "%%~A"=="noeax" set NOEAX=1
    if /i "%%~A"=="noddraw" set NODDRAW=1
)
if "%NODDRAW%"=="1" (
    echo   DXWrapper: not installed ^(install.bat noddraw^)
) else (
    call :install_ddraw
    call :install_display
)
if "%NOEAX%"=="1" (
    echo   EAX: DSOAL not installed ^(install.bat noeax^)
) else (
    call :install_dsoal
)

if not exist "SoulbringerModern.ini" (
    echo NOTE: SoulbringerModern.ini not found, defaults will be used.
)

echo.
if exist "SoulbringerModern.exe" (
    echo Done. Start the game with SoulbringerModern.exe ^(the Soulbringer Modern launcher:
    echo monitor, resolution, display mode and the mod's settings^), or as usual.
) else (
    echo Done. Start the game as usual.
)
echo To remove Soulbringer Modern, run uninstall.bat.
echo.
pause
exit /b 0

:install_into
set "DIR=%~1"
if not exist "%DIR%\D3d7Lib.dll" if not exist "%DIR%\D3d7Lib_orig.dll" exit /b 0

if not exist "%DIR%\D3d7Lib_orig.dll" (
    rem first install: the current D3d7Lib.dll must be the original renderer
    for %%F in ("%DIR%\D3d7Lib.dll") do set SIZE=%%~zF
    if not "!SIZE!"=="151552" (
        echo WARNING: %DIR%\D3d7Lib.dll is not the expected original renderer
        echo          ^(size !SIZE! bytes, expected 151552^). Skipping this folder.
        exit /b 0
    )
    ren "%DIR%\D3d7Lib.dll" "D3d7Lib_orig.dll" || (echo ERROR: could not rename %DIR%\D3d7Lib.dll & exit /b 0)
    echo   %DIR%\D3d7Lib.dll  -^>  D3d7Lib_orig.dll  ^(original kept^)
) else (
    echo   %DIR%: original already backed up, updating
)
copy /y "SoulbringerModern\D3d7Lib.dll" "%DIR%\D3d7Lib.dll" >nul || (echo ERROR: could not copy into %DIR% & exit /b 0)
if exist "SoulbringerModern.ini" if not "%DIR%"=="." (
    if not exist "%DIR%\SoulbringerModern.ini" copy /y "SoulbringerModern.ini" "%DIR%\SoulbringerModern.ini" >nul
)
echo   %DIR%\D3d7Lib.dll  installed
set INSTALLED=1
exit /b 0

rem ---- bundled tools: installed only where the game folder has none; a file that was already
rem      there (no marker from an earlier install.bat) is the player's: never replaced or removed.
rem      DXWrapper: its ddraw.dll stub and dxwrapper.dll next to the game exe (keeps the game running
rem      on modern Windows), and its settings for Soulbringer (dxwrapper.ini) where there are none.
:install_ddraw
if not exist "SoulbringerModern\dxwrapper\dxwrapper.dll" (
    echo   DXWrapper: SoulbringerModern\dxwrapper is missing - not installed
    exit /b 0
)
rem a dxwrapper.dll that no install.bat put here is the player's: leave everything as it is
if exist "dxwrapper.dll" if not exist "SoulbringerModern\dxwrapper.installed" (
    echo   DXWrapper: the game folder already has a dxwrapper.dll that is not Soulbringer Modern's.
    echo        It was left alone, and DXWrapper was not installed.
    exit /b 0
)
rem an earlier install.bat put DDrawCompat here: that ddraw.dll is ours to
rem replace (its DDrawCompat.ini is a settings file and stays)
if exist "SoulbringerModern\ddrawcompat.installed" (
    if exist "ddraw.dll" del "ddraw.dll"
    del "SoulbringerModern\ddrawcompat.installed"
    echo   DDrawCompat ^(installed by an earlier Soulbringer Modern^) removed, replaced by DXWrapper
)
if not exist "SoulbringerModern\dxwrapper.installed" (
    if exist "ddraw.dll" (
        fc /b "ddraw.dll" "SoulbringerModern\dxwrapper\ddraw.dll" >nul 2>&1 && (
            echo   DXWrapper: the same ddraw.dll is already in the game folder - kept as yours
            exit /b 0
        )
        echo   DXWrapper: the game folder already has another ddraw.dll ^(DDrawCompat, dgVoodoo,
        echo        another DXWrapper version or another wrapper^). It was left alone.
        exit /b 0
    )
)
rem the settings file, only if the game folder has none; a settings file is never replaced or removed
if not exist "dxwrapper.ini" if exist "SoulbringerModern\dxwrapper\dxwrapper.ini" (
    copy /y "SoulbringerModern\dxwrapper\dxwrapper.ini" "dxwrapper.ini" >nul && echo   dxwrapper.ini  installed ^(DXWrapper's settings for Soulbringer^)
)
copy /y "SoulbringerModern\dxwrapper\ddraw.dll" "ddraw.dll" >nul || (echo ERROR: could not copy ddraw.dll & exit /b 0)
copy /y "SoulbringerModern\dxwrapper\dxwrapper.dll" "dxwrapper.dll" >nul || (echo ERROR: could not copy dxwrapper.dll & exit /b 0)
echo installed by Soulbringer Modern install.bat>"SoulbringerModern\dxwrapper.installed"
echo   ddraw.dll, dxwrapper.dll  installed ^(DXWrapper 1.9.8700.25^)
echo   Do not set a Windows compatibility mode on the game exe: DXWrapper replaces it.
exit /b 0

rem ---- the display module: DXWrapper loads scripts\sbm_display.asi ([Plugins] LoadPlugins = 1); it shows
rem      the game borderless (the default) or windowed without resolution switches (SoulbringerModern.ini
rem      [Display] Mode). Our own file name: replaced on every install, removed by uninstall.bat.
:install_display
if not exist "SoulbringerModern\sbm_display.asi" (
    echo   Display module: SoulbringerModern\sbm_display.asi is missing - not installed
    exit /b 0
)
if not exist "scripts\" mkdir "scripts"
copy /y "SoulbringerModern\sbm_display.asi" "scripts\sbm_display.asi" >nul || (echo ERROR: could not copy scripts\sbm_display.asi & exit /b 0)
echo   scripts\sbm_display.asi  installed ^(display module: [Display] Mode in SoulbringerModern.ini^)
if not exist "dxwrapper.ini" exit /b 0
findstr /r /i /c:"^ *LoadPlugins *= *1" "dxwrapper.ini" >nul && exit /b 0
rem a dxwrapper.ini from an earlier install.bat (DXWrapper's marker): only LoadPlugins is switched on;
rem the player's own dxwrapper.ini is never changed
if exist "SoulbringerModern\dxwrapper.installed" (
    call :loadplugins_on
    exit /b 0
)
echo   NOTE: dxwrapper.ini has LoadPlugins = 0, so DXWrapper does not load the display
echo        module and the game runs in exclusive fullscreen. For borderless or windowed
echo        set LoadPlugins = 1 in dxwrapper.ini.
exit /b 0

:loadplugins_on
powershell -NoProfile -ExecutionPolicy Bypass -Command "$p='dxwrapper.ini'; $t=[IO.File]::ReadAllText($p); $n=[regex]::Replace($t,'(?im)^(\s*LoadPlugins\s*=\s*)0','${1}1'); if ($n -ne $t) { [IO.File]::WriteAllText($p,$n) }" >nul 2>&1
findstr /r /i /c:"^ *LoadPlugins *= *1" "dxwrapper.ini" >nul && (
    echo   dxwrapper.ini: LoadPlugins = 1 ^(DXWrapper loads the display module; nothing else changed^)
) || (
    echo   NOTE: LoadPlugins could not be set in dxwrapper.ini. For borderless or windowed
    echo        set LoadPlugins = 1 there yourself.
)
exit /b 0

rem      DSOAL (EAX): its dsound.dll and OpenAL driver next to the game exe.
:install_dsoal
if not exist "SoulbringerModern\dsoal\dsound.dll" (
    echo   EAX: SoulbringerModern\dsoal is missing - DSOAL not installed
    exit /b 0
)
if exist "dsound.dll" if not exist "SoulbringerModern\dsoal.installed" (
    fc /b "dsound.dll" "SoulbringerModern\dsoal\dsound.dll" >nul 2>&1 && (
        echo   EAX: the same DSOAL is already in the game folder - kept as yours
        exit /b 0
    )
    echo   EAX: the game folder already has a dsound.dll that is not Soulbringer Modern's.
    echo        It was left alone. To use the bundled DSOAL, remove it and run install.bat again.
    exit /b 0
)
rem      DSOAL needs Microsoft's Visual C++ 2015-2022 runtime, 32-bit (x86); it is not shipped with this
rem      mod. The game is a 32-bit program, so it needs the 32-bit runtime on 64-bit Windows too: there it
rem      is in SysWOW64, on 32-bit Windows in System32. Without it dsound.dll cannot load, and the game
rem      (which links DirectSound directly) would not start: DSOAL is then not installed, and one that an
rem      earlier install.bat put here is removed. SBM_RUNTIME_DIR (if set) replaces the folder: for tests.
set "RTDIR=%WINDIR%\System32"
if exist "%WINDIR%\SysWOW64\" set "RTDIR=%WINDIR%\SysWOW64"
if defined SBM_RUNTIME_DIR set "RTDIR=%SBM_RUNTIME_DIR%"
set "RTMISSING="
for %%R in (msvcp140.dll vcruntime140.dll msvcp140_atomic_wait.dll ucrtbase.dll) do if not exist "!RTDIR!\%%R" set "RTMISSING=!RTMISSING! %%R"
if defined RTMISSING (
    echo.
    echo   ERROR - EAX: DSOAL was NOT installed. It needs the Microsoft Visual C++ 2015-2022
    echo        Redistributable ^(x86, 32-bit^), which is missing on this PC
    echo        ^(not found in !RTDIR!:!RTMISSING!^).
    echo        Without it the game would not start with DSOAL. The game runs without EAX.
    echo        To get EAX: install vc_redist.x86.exe from Microsoft
    echo          https://aka.ms/vs/17/release/vc_redist.x86.exe
    echo        ^(the x86 one, also on 64-bit Windows^), then run install.bat again.
    if exist "SoulbringerModern\dsoal.installed" (
        if exist "dsound.dll" del "dsound.dll"
        if exist "dsoal-aldrv.dll" del "dsoal-aldrv.dll"
        del "SoulbringerModern\dsoal.installed"
        echo        The DSOAL that an earlier install.bat put here was removed, so the game starts.
    )
    echo.
    exit /b 0
)
copy /y "SoulbringerModern\dsoal\dsound.dll" "dsound.dll" >nul || (echo ERROR: could not copy dsound.dll & exit /b 0)
copy /y "SoulbringerModern\dsoal\dsoal-aldrv.dll" "dsoal-aldrv.dll" >nul || (echo ERROR: could not copy dsoal-aldrv.dll & exit /b 0)
echo installed by Soulbringer Modern install.bat>"SoulbringerModern\dsoal.installed"
echo   dsound.dll, dsoal-aldrv.dll  installed ^(DSOAL: EAX environmental audio^)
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

rem ---- start install.bat again with administrator rights (Windows asks first); its new window does the work
:elevate
echo The game folder cannot be changed without administrator rights
echo ^(usual under C:\Program Files or C:\Program Files ^(x86^)^).
echo Windows will ask for permission; the installer then continues in a new window.
powershell -NoProfile -Command "Start-Process -FilePath $env:ComSpec -ArgumentList $env:SBM_ELEV -Verb RunAs -ErrorAction Stop" >nul 2>&1
if errorlevel 1 (
    echo.
    echo ERROR: administrator rights were not given. Right-click install.bat and choose
    echo "Run as administrator", or move the game to a folder outside Program Files.
    goto :fail
)
exit /b 0

:nofolder
echo ERROR: could not open the folder of install.bat:
echo   %~dp0
echo Extract the whole Soulbringer Modern zip into the game folder and run install.bat there.
pause
exit /b 1

:fail
echo.
echo Installation did not complete. Nothing was changed unless listed above.
pause
exit /b 1
