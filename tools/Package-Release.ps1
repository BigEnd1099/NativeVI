param(
    [string]$BinDir = (Join-Path $PSScriptRoot "..\build\windows-x64-release\Release"),
    [string]$RepoRoot = (Join-Path $PSScriptRoot ".."),
    [string]$OutZip = (Join-Path $PSScriptRoot "..\dist\NativeVI-x64.zip")
)

$ErrorActionPreference = "Stop"
if (-not (Test-Path $BinDir)) { throw "Build output not found: $BinDir" }

$distDir = Split-Path -Parent $OutZip
$stageDir = Join-Path $distDir "stage_NativeVI"
if (Test-Path $stageDir) { Remove-Item $stageDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $stageDir | Out-Null

foreach ($f in @("NativeVI.asi", "NativeVI_Core.dll", "version.dll", "xinput1_4.dll", "NativeVI_Preview.exe")) {
    $src = Join-Path $BinDir $f
    if (Test-Path $src) { Copy-Item $src (Join-Path $stageDir $f) -Force }
}

if (Test-Path (Join-Path $BinDir "assets")) {
    Copy-Item (Join-Path $BinDir "assets") (Join-Path $stageDir "assets") -Recurse -Force
}
if (Test-Path (Join-Path $BinDir "plugins")) {
    Copy-Item (Join-Path $BinDir "plugins") (Join-Path $stageDir "plugins") -Recurse -Force
}
foreach ($doc in @("LICENSE", "THIRD_PARTY_NOTICES.md", "README.md")) {
    $src = Join-Path $RepoRoot $doc
    if (Test-Path $src) { Copy-Item $src (Join-Path $stageDir $doc) -Force }
}
Copy-Item (Join-Path $PSScriptRoot "Install-NativeVI.ps1") (Join-Path $stageDir "Install-NativeVI.ps1") -Force
Copy-Item (Join-Path $PSScriptRoot "install.bat") (Join-Path $stageDir "install.bat") -Force
Copy-Item (Join-Path $PSScriptRoot "update.bat") (Join-Path $stageDir "update.bat") -Force

if (Test-Path $OutZip) { Remove-Item $OutZip -Force }
Compress-Archive -Path (Join-Path $stageDir "*") -DestinationPath $OutZip -CompressionLevel Optimal
Remove-Item $stageDir -Recurse -Force

$zipHash = (Get-FileHash $OutZip -Algorithm SHA256).Hash
$sumFile = Join-Path $distDir "NativeVI-x64-SHA256SUMS.txt"
$zipName = Split-Path -Leaf $OutZip
"$zipHash  $zipName" | Set-Content -Path $sumFile -Encoding ASCII
Write-Host "[NativeVI] Packaged: $OutZip  SHA256=$zipHash" -ForegroundColor Green
Write-Host "[NativeVI] Checksums: $sumFile" -ForegroundColor Green
