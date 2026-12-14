param(
    [Parameter(Mandatory = $true)]
    [string]$GameDir,

    [ValidateSet("ViceHook", "ProxyVersion", "ProxyXInput")]
    [string]$Mode = "ViceHook",

    [string]$BinDir = ""
)

$ErrorActionPreference = "Stop"
if ([string]::IsNullOrWhiteSpace($BinDir)) {
    $BinDir = Join-Path $PSScriptRoot "..\build\windows-x64-release\Release"
}
if (-not (Test-Path $GameDir)) {
    throw "Game directory not found: $GameDir"
}
if (-not (Test-Path $BinDir)) {
    throw "Build output directory not found: $BinDir"
}

Write-Host "[NativeVI] Installing ($Mode) from $BinDir -> $GameDir" -ForegroundColor Cyan

# Copy core runtime files
$coreFiles = @("NativeVI.asi", "NativeVI_Core.dll")
foreach ($f in $coreFiles) {
    $src = Join-Path $BinDir $f
    if (-not (Test-Path $src)) { throw "Missing artifact: $src" }
    $dst = Join-Path $GameDir $f
    Copy-Item $src $dst -Force
    $hash = (Get-FileHash $dst -Algorithm SHA256).Hash
    Write-Host "  + $f  SHA256=$hash"
}

# Copy runtime assets directory
$assetsSrc = Join-Path $BinDir "assets"
$assetsDst = Join-Path $GameDir "assets"
if (Test-Path $assetsSrc) {
    Copy-Item $assetsSrc $assetsDst -Recurse -Force
    Write-Host "  + assets/ synced"
}

# Optional sample SDK plugin
$pluginsSrc = Join-Path $BinDir "plugins"
if (Test-Path $pluginsSrc) {
    Copy-Item $pluginsSrc (Join-Path $GameDir "plugins") -Recurse -Force
    Write-Host "  + plugins/ synced"
}

# Optional Windows proxy DLL
if ($Mode -eq "ProxyVersion" -or $Mode -eq "ProxyXInput") {
    $proxyName = if ($Mode -eq "ProxyVersion") { "version.dll" } else { "xinput1_4.dll" }
    $proxySrc = Join-Path $BinDir $proxyName
    $proxyDst = Join-Path $GameDir $proxyName
    if (Test-Path $proxyDst) {
        Copy-Item $proxyDst ($proxyDst + ".bak") -Force
        Write-Host "  ! Backed up existing $proxyName -> $proxyName.bak" -ForegroundColor Yellow
    }
    Copy-Item $proxySrc $proxyDst -Force
    $hash = (Get-FileHash $proxyDst -Algorithm SHA256).Hash
    Write-Host "  + $proxyName  SHA256=$hash"
}

Write-Host "[NativeVI] Installation complete." -ForegroundColor Green
