@echo off
setlocal EnableExtensions EnableDelayedExpansion

title NativeVI Updater (SHA-256 Verified)
set "CHECK_ONLY=0"
if /I "%~1"=="/check" set "CHECK_ONLY=1"

set "REPO=NativeVI/NativeVI"
if not "%NATIVEVI_UPDATE_REPO%"=="" set "REPO=%NATIVEVI_UPDATE_REPO%"
set "API_URL=https://api.github.com/repos/%REPO%/releases/latest"
if not "%NATIVEVI_UPDATE_FEED%"=="" set "API_URL=%NATIVEVI_UPDATE_FEED%"

set "WORK_DIR=%TEMP%\NativeVI_Update"
if not exist "%WORK_DIR%" mkdir "%WORK_DIR%" >nul 2>&1

echo [NativeVI] Checking release feed: %API_URL%
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$ErrorActionPreference='Stop';" ^
  "$feed='%API_URL%';" ^
  "if(Test-Path $feed){ $rel = Get-Content -Raw $feed | ConvertFrom-Json } else { $rel = Invoke-RestMethod -Uri $feed -Headers @{'User-Agent'='NativeVI-Updater'} };" ^
  "$zip = $rel.assets | Where-Object { $_.name -eq 'NativeVI-x64.zip' } | Select-Object -First 1;" ^
  "$sum = $rel.assets | Where-Object { $_.name -eq 'NativeVI-x64-SHA256SUMS.txt' } | Select-Object -First 1;" ^
  "if(-not $zip -or -not $sum){ throw 'Release missing NativeVI-x64.zip or NativeVI-x64-SHA256SUMS.txt' };" ^
  "Write-Host ('[NativeVI] Latest version: ' + $rel.tag_name);" ^
  "if('%CHECK_ONLY%' -eq '1'){ exit 0 };" ^
  "$zipPath = Join-Path '%WORK_DIR%' 'NativeVI-x64.zip';" ^
  "$sumPath = Join-Path '%WORK_DIR%' 'NativeVI-x64-SHA256SUMS.txt';" ^
  "if(Test-Path $zip.browser_download_url){ Copy-Item $zip.browser_download_url $zipPath -Force } else { Invoke-WebRequest -Uri $zip.browser_download_url -OutFile $zipPath };" ^
  "if(Test-Path $sum.browser_download_url){ Copy-Item $sum.browser_download_url $sumPath -Force } else { Invoke-WebRequest -Uri $sum.browser_download_url -OutFile $sumPath };" ^
  "$expected = ((Get-Content -Raw $sumPath) -split '\s+')[0].ToUpper();" ^
  "$actual = (Get-FileHash $zipPath -Algorithm SHA256).Hash.ToUpper();" ^
  "if($expected -ne $actual){ throw ('SHA-256 mismatch! expected=' + $expected + ' actual=' + $actual) };" ^
  "Write-Host ('[NativeVI] SHA-256 verified: ' + $actual);" ^
  "$exDir = Join-Path '%WORK_DIR%' 'extracted';" ^
  "if(Test-Path $exDir){ Remove-Item $exDir -Recurse -Force };" ^
  "Expand-Archive -Path $zipPath -DestinationPath $exDir -Force;"

if errorlevel 1 (
    echo [NativeVI] Update aborted due to error or verification failure.
    exit /b 1
)

if "%CHECK_ONLY%"=="1" (
    echo [NativeVI] Check complete. No files modified.
    exit /b 0
)

if exist "%WORK_DIR%\extracted\install.bat" (
    if not "%~1"=="" (
        call "%WORK_DIR%\extracted\install.bat" "%~1"
    ) else (
        call "%WORK_DIR%\extracted\install.bat"
    )
)
exit /b %ERRORLEVEL%
