# NativeVI

A cleanroom, MIT-licensed C++20 DirectX 12 trainer and multi-host mod framework for **Grand Theft Auto VI (PC & Windows x64 runners)**.

## Highlights
- **100% Cleanroom MIT** — built from scratch in modern C++20.
- **Linear.app Aesthetic** — sharp `1px` borders, deep `#08090D`/`#121214` surfaces, `tabular-nums` monospace telemetry, zero visual clutter.
- **True DirectX 12 + HDR Pipeline** — `ExecuteCommandLists` + `Present` + `ResizeBuffers` hooks with dedicated HLSL pixel shaders for **SDR**, **HDR10 (ST.2084 PQ / Rec.2020)**, and **scRGB Linear**.
- **Race-Free Live Hot-Reload** — `NativeVI.asi` owns all MinHook detours and atomically drains in-flight calls before swapping `NativeVI_Core.dll` shadow copies.
- **Multi-Host Ready** — runs standalone via `version.dll` / `xinput1_4.dll` proxies, or as a plugin for `ViceHook` / `VISE`, plus offline testing via `NativeVI_Preview.exe`.
- **Dynamic UTF-8 i18n** — `en-US` default with `pl-PL` included and automatic fallback; drop any `.json` file into `assets/locales/` or `%LOCALAPPDATA%\NativeVI\locales\`.

## Quick Build (Windows x64 / MSVC 2022)
```powershell
cmake --preset windows-x64-release
cmake --build build/windows-x64-release --config Release --parallel
ctest --test-dir build/windows-x64-release -C Release --output-on-failure
.\build\windows-x64-release\Release\NativeVI_Preview.exe
```

## Story Mode Only
NativeVI enforces an offline/story-mode policy (`OnlineGuard`) and disables gameplay modifications if an online session is detected.
