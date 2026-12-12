@echo off
setlocal EnableExtensions EnableDelayedExpansion

title NativeVI Installer (Cleanroom MIT)
set "SRC_DIR=%~dp0"
if "%SRC_DIR:~-1%"=="\" set "SRC_DIR=%SRC_DIR:~0,-1%"

if not exist "%SRC_DIR%\NativeVI.asi" (
    echo [NativeVI] ERROR: NativeVI.asi not found next to install.bat. Extract the full release archive first.
    exit /b 1
)

if /I "%~1"=="minixs" (
    call :install_minixs
    exit /b %ERRORLEVEL%
)

if not "%~1"=="" (
    call :install_folder "%~1"
    exit /b %ERRORLEVEL%
)

echo.
echo   NativeVI Installer
echo   ==================
echo   [1] Auto-detect game / layer folder (larp, Nerr, Vodka, MiniXS, darner, bandaid)
echo   [2] Paste folder path manually
echo.
set /p "CHOICE=Select option [1/2]: "
if "%CHOICE%"=="2" (
    set /p "TARGET_INPUT=Paste target game folder path: "
    if "!TARGET_INPUT!"=="" exit /b 1
    call :install_folder "!TARGET_INPUT!"
    exit /b %ERRORLEVEL%
)

call :autodetect
exit /b %ERRORLEVEL%

:autodetect
set "FOUND_COUNT=0"
for %%D in ("%LOCALAPPDATA%\larp\mods" "%USERPROFILE%\Desktop\larp" "%USERPROFILE%\Downloads\larp" "C:\Games\larp" "D:\larp" "D:\Games\larp") do (
    if exist "%%~D\bin\larp.exe" (
        set /a FOUND_COUNT+=1
        set "FOUND_!FOUND_COUNT!=%%~D"
    )
)
for %%D in ("%USERPROFILE%\Desktop" "%USERPROFILE%\Downloads" "C:\Games" "D:") do (
    for /d %%S in ("%%~D\*Nerr*" "%%~D\*Vodka*" "%%~D\*darner*") do (
        if exist "%%~S\runtime\bin\larp.exe" (
            set /a FOUND_COUNT+=1
            set "FOUND_!FOUND_COUNT!=%%~S"
        ) else if exist "%%~S\vodka.exe" (
            set /a FOUND_COUNT+=1
            set "FOUND_!FOUND_COUNT!=%%~S"
        ) else if exist "%%~S\darner.exe" (
            set /a FOUND_COUNT+=1
            set "FOUND_!FOUND_COUNT!=%%~S"
        )
    )
)
if exist "%LOCALAPPDATA%\larp" (
    tasklist /FI "IMAGENAME eq MiniXS.exe" 2>nul | find /I "MiniXS.exe" >nul
    if not errorlevel 1 (
        echo [NativeVI] Detected running MiniXS -> %LOCALAPPDATA%\larp\mods
        call :install_minixs
        exit /b %ERRORLEVEL%
    )
)

if "%FOUND_COUNT%"=="0" (
    echo [NativeVI] No supported layer folder auto-detected.
    set /p "TARGET_INPUT=Paste game / layer folder path: "
    if "!TARGET_INPUT!"=="" exit /b 1
    call :install_folder "!TARGET_INPUT!"
    exit /b %ERRORLEVEL%
)

echo.
echo Detected installations:
for /L %%I in (1,1,%FOUND_COUNT%) do (
    echo   [%%I] !FOUND_%%I!
)
echo   [P] Paste another folder
echo.
set /p "PICK=Choose [1-%FOUND_COUNT% or P]: "
if /I "%PICK%"=="P" (
    set /p "TARGET_INPUT=Paste target folder path: "
    if "!TARGET_INPUT!"=="" exit /b 1
    call :install_folder "!TARGET_INPUT!"
    exit /b %ERRORLEVEL%
)
if "%PICK%"=="" set "PICK=1"
call set "CHOSEN=%%FOUND_%PICK%%%"
if "%CHOSEN%"=="" exit /b 1
call :install_folder "%CHOSEN%"
exit /b %ERRORLEVEL%

:install_minixs
set "MODS_DIR=%LOCALAPPDATA%\larp\mods"
call :backup_and_copy_mods "%MODS_DIR%" "%LOCALAPPDATA%\larp\NativeVI-backup"
echo [NativeVI] Installed for MiniXS in "%MODS_DIR%" (no loader needed).
exit /b 0

:install_folder
set "ROOT=%~1"
if "%ROOT:~-1%"=="\" set "ROOT=%ROOT:~0,-1%"
if not exist "%ROOT%" (
    echo [NativeVI] ERROR: Folder does not exist: %ROOT%
    exit /b 1
)

set "LOADER_DIR="
set "MODS_DIR="
set "BACKUP_DIR=%ROOT%\NativeVI-backup"

if exist "%ROOT%\runtime\bin\larp.exe" (
    echo [NativeVI] Layer detected: Nerr (runtime layout^)
    set "LOADER_DIR=%ROOT%\runtime\bin"
    set "MODS_DIR=%ROOT%\runtime\mods"
    set "BACKUP_DIR=%ROOT%\runtime\NativeVI-backup"
) else if exist "%ROOT%\bin\larp.exe" (
    echo [NativeVI] Layer detected: larp
    set "LOADER_DIR=%ROOT%\bin"
    set "MODS_DIR=%ROOT%\mods"
) else if exist "%ROOT%\vodka.exe" (
    echo [NativeVI] Layer detected: Vodka
    set "LOADER_DIR=%ROOT%"
    set "MODS_DIR=%ROOT%\mods"
) else if exist "%ROOT%\bandaid.exe" (
    echo [NativeVI] Layer detected: bandaid
    set "LOADER_DIR=%ROOT%"
    set "MODS_DIR=%ROOT%\mods"
) else if exist "%ROOT%\MiniXS.exe" (
    echo [NativeVI] Layer detected: MiniXS
    call :install_minixs
    exit /b %ERRORLEVEL%
) else if exist "%ROOT%\darner.exe" (
    echo [NativeVI] Layer detected: darner
    set "LOADER_DIR=%ROOT%"
    set "MODS_DIR=%ROOT%\mods"
    call :configure_darner "%ROOT%" "%BACKUP_DIR%"
) else (
    echo [NativeVI] Generic / NativePC layout: installing proxy + mods into "%ROOT%"
    set "LOADER_DIR=%ROOT%"
    set "MODS_DIR=%ROOT%\mods"
)

if not "%LOADER_DIR%"=="" if exist "%SRC_DIR%\xinput1_4.dll" (
    if exist "%MODS_DIR%\ViceHook.dll" if exist "%LOADER_DIR%\xinput1_4.dll" (
        echo [NativeVI] Existing ViceHook loader detected - keeping existing xinput1_4.dll intact.
    ) else (
        if exist "%LOADER_DIR%\xinput1_4.dll" (
            if not exist "%BACKUP_DIR%" mkdir "%BACKUP_DIR%" >nul 2>&1
            copy /Y "%LOADER_DIR%\xinput1_4.dll" "%BACKUP_DIR%\xinput1_4.dll.bak" >nul
        )
        if not exist "%LOADER_DIR%" mkdir "%LOADER_DIR%" >nul 2>&1
        copy /Y "%SRC_DIR%\xinput1_4.dll" "%LOADER_DIR%\xinput1_4.dll" >nul
    )
)

call :backup_and_copy_mods "%MODS_DIR%" "%BACKUP_DIR%"
echo [NativeVI] Installation complete! Press F4 (or F5 on Nerr) in-game, or RB + D-Pad Right.
exit /b 0

:backup_and_copy_mods
set "DEST_MODS=%~1"
set "DEST_BAK=%~2"
if not exist "%DEST_MODS%" mkdir "%DEST_MODS%" >nul 2>&1
if not exist "%DEST_BAK%" mkdir "%DEST_BAK%" >nul 2>&1

for %%F in (NativeVI.asi NativeVI_Core.dll) do (
    if exist "%DEST_MODS%\%%F" copy /Y "%DEST_MODS%\%%F" "%DEST_BAK%\%%F.bak" >nul
    copy /Y "%SRC_DIR%\%%F" "%DEST_MODS%\%%F" >nul
)
if exist "%SRC_DIR%\assets" (
    xcopy /E /I /Y /Q "%SRC_DIR%\assets" "%DEST_MODS%\assets" >nul
)
if exist "%SRC_DIR%\plugins" (
    xcopy /E /I /Y /Q "%SRC_DIR%\plugins" "%DEST_MODS%\plugins" >nul
)
exit /b 0

:configure_darner
set "D_ROOT=%~1"
set "D_BAK=%~2"
set "D_CFG=%LOCALAPPDATA%\darner\darner-settings.txt"
if exist "%D_ROOT%\darner-settings.txt" set "D_CFG=%D_ROOT%\darner-settings.txt"
if not exist "%D_BAK%" mkdir "%D_BAK%" >nul 2>&1
if exist "%D_CFG%" (
    copy /Y "%D_CFG%" "%D_BAK%\darner-settings.txt.bak" >nul
    powershell -NoProfile -Command "$p='%D_CFG%'; $lines=Get-Content $p | Where-Object { $_ -notmatch '^DARNER_NO_MODS=' -and $_ -notmatch '^DARNER_MODS=' }; $lines += 'DARNER_MODS=1'; Set-Content -Path $p -Value $lines -Encoding UTF8"
) else (
    if not exist "%LOCALAPPDATA%\darner" mkdir "%LOCALAPPDATA%\darner" >nul 2>&1
    echo DARNER_MODS=1>"%D_CFG%"
)
exit /b 0
