@echo off
setlocal EnableExtensions EnableDelayedExpansion
title Soulbringer Modern - install
cd /d "%~dp0"

echo Soulbringer Modern installer
echo.

rem ---- must be run from the game folder (GOG or Steam release)
if not exist "SoulbringeVCnoeax.exe" if not exist "SoulbringeVC.exe" (
    echo ERROR: Soulbringer was not found in this folder:
    echo   %CD%
    echo Extract the Soulbringer Modern zip into the folder that contains
    echo SoulbringeVC.exe / SoulbringeVCnoeax.exe and run install.bat from there.
    goto :fail
)
if not exist "SoulbringerModern\D3d7Lib.dll" (
    echo ERROR: SoulbringerModern\D3d7Lib.dll is missing. Extract the whole zip.
    goto :fail
)

set INSTALLED=0
call :install_into "."
call :install_into "data\Stealth\Render"

if "%INSTALLED%"=="0" (
    echo ERROR: no D3d7Lib.dll renderer was found in the game folder.
    goto :fail
)

rem ---- bundled tools: "install.bat noddraw" / "noeax" (either or both) leave them out
set NOEAX=0
set NODDRAW=0
for %%A in (%*) do (
    if /i "%%~A"=="noeax" set NOEAX=1
    if /i "%%~A"=="noddraw" set NODDRAW=1
)
if "%NODDRAW%"=="1" (
    echo   DDrawCompat: not installed ^(install.bat noddraw^)
) else (
    call :install_ddraw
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
echo Done. Start the game as usual.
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
rem      DDrawCompat: ddraw.dll next to the game exe (keeps the game running on modern Windows).
:install_ddraw
if not exist "SoulbringerModern\ddrawcompat\ddraw.dll" (
    echo   DDrawCompat: SoulbringerModern\ddrawcompat is missing - not installed
    exit /b 0
)
rem its settings file (DDrawCompat's own sample: every setting at its default, commented out),
rem only if the game folder has none; a settings file is never replaced or removed
if not exist "DDrawCompat.ini" if exist "SoulbringerModern\ddrawcompat\DDrawCompat.ini" (
    copy /y "SoulbringerModern\ddrawcompat\DDrawCompat.ini" "DDrawCompat.ini" >nul && echo   DDrawCompat.ini  installed ^(DDrawCompat's settings, all at their defaults^)
)
if exist "ddraw.dll" if not exist "SoulbringerModern\ddrawcompat.installed" (
    fc /b "ddraw.dll" "SoulbringerModern\ddrawcompat\ddraw.dll" >nul 2>&1 && (
        echo   DDrawCompat: the same ddraw.dll is already in the game folder - kept as yours
        exit /b 0
    )
    echo   DDrawCompat: the game folder already has another ddraw.dll ^(another DDrawCompat
    echo        version or another wrapper^). It was left alone.
    exit /b 0
)
copy /y "SoulbringerModern\ddrawcompat\ddraw.dll" "ddraw.dll" >nul || (echo ERROR: could not copy ddraw.dll & exit /b 0)
echo installed by Soulbringer Modern install.bat>"SoulbringerModern\ddrawcompat.installed"
echo   ddraw.dll  installed ^(DDrawCompat v0.7.2^)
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

:fail
echo.
echo Installation did not complete. Nothing was changed unless listed above.
pause
exit /b 1
