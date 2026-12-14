# NativeVI (v0.2 — Early Alpha)

A cleanroom, proprietary (**All Rights Reserved**) C++20 DirectX 12 trainer and multi-host mod framework for **Grand Theft Auto VI (Windows x64)**.

> [!WARNING]
> **Early Alpha Notice (Version 0.2):**
> NativeVI is currently at **version 0.2** and under active development. **Many options do not work properly yet or do not work at all** depending on your game build, story progress, or compatibility layer. Expect bugs, incomplete modules, and unmapped RAGE9 natives — always back up your saves before testing.

---

## Highlights

- **Original C++20 Codebase (All Rights Reserved)** — written from scratch in modern C++20; unauthorized copying, redistribution, or AI training/scraping is strictly prohibited.
- **Linear.app Technical UI** — deep dark surfaces (`#08090D` / `#121214`), crisp `1px` borders, `tabular-nums` monospace telemetry, dynamic JSON themes, and zero neon clutter.
- **True DirectX 12 + HDR Overlay** — `ExecuteCommandLists`, `Present`, and `ResizeBuffers` hooks with dedicated HLSL pixel shaders for **SDR**, **HDR10 (ST.2084 PQ / Rec.2020)**, and **scRGB Linear** (configurable paper-white nits).
- **Race-Free Live Hot-Reload** — `NativeVI.asi` owns all MinHook detours and drains in-flight calls before swapping `NativeVI_Core.dll` shadow copies.
- **SEH Crash Quarantine** — isolated `/EHa` SEH boundary catches faulting natives and quarantines them instead of crashing the game.
- **Multi-Host & Offline Preview** — supports `ViceHook` (`mods\` plugin), `VISE`, standalone proxy (`version.dll` / `xinput1_4.dll`), plus an offline desktop simulator (`NativeVI_Preview.exe`).
- **Community i18n (UTF-8)** — English (`en-US`) default + Polish (`pl-PL`) included; add any language by dropping a `.json` file into `assets/locales/` or `%LOCALAPPDATA%\NativeVI\locales\` without recompiling.

---

## Modules Overview (v0.2)

- **Player** — God Mode, Quick Heal, Wanted Level controls, Wallet/Pocket Cash, Noclip, Run/Swim Speed, Super Jump, Never Ragdoll.
- **Teleport** — Waypoint teleport, 1,400+ Leonida locations catalog, custom coordinates, and bookmarks.
- **Weapons** — Infinite Ammo, No Reload, Explosive Ammo, Damage Multiplier, Impact Gun modes, Weapon Catalog *(experimental in v0.2)*.
- **Vehicle Spawner** — 350+ vehicles across 16 categories, Auto Remove Tracker toggle, Unlock/Hotwire, Max Fuel & Nitro, Warp into Driver Seat.
- **Vehicle Options & Customs** — Repair, Wash, Flip, Remove Tracker, Claim Vehicle Ownership, God Mode, Bulletproof Tyres, Horn Boost, Speedometer, plus RAGE9 Vehicle Customs (Paint, Performance, Bodywork, Presets, and Dynamic Slot Browser).
- **Wardrobe** — Story character appearance controls *(early WIP in v0.2)*.
- **Animations** — Core `TASK::` player actions (Hands Up, Cower, Guard Stance, Jump, Climb, Use Nearest Scenario) + custom `scenarios.txt` hash loader.
- **Peds / NPC** — Ped Spawner with `IS_MODEL_A_PED` filtering, Bodyguard toggle, and Dismiss All *(experimental in v0.2)*.
- **NPC Inspector** — Live target HUD, raycast acquisition, save/load NPCs, and Send to 6-DOF Spooner.
- **World** — Live in-game Clock Hour/Minute sliders, Pause/System Time sync, Time Scale, Weather controls, Ocean Beaufort scale, Density sliders, Clear Area.
- **Visuals** — Timecycle modifiers, PostFX, Night Vision, Blackout Lights, OBS Clean Mode, Radar Zoom, Scripted Camera FOV Override.
- **Creator (6-DOF Spooner & FreeCam)** — Detached FreeCam (`F2`), cursor-driven prop placement & manipulation across 15,000+ props.
- **Mission & Diagnostics** — Diagnostics export (`nativevi_diag.txt`), build/host info, tick profiler.
- **Settings** — Rebindable hotkeys, JSON themes, UI scale, HDR paper-white, language selector, `.nvi` Macro Engine, and C ABI Plugin SDK.

---

## Known Limitations in v0.2

Because NativeVI v0.2 targets early Windows x64 builds (`1.0.2.1`), several features are incomplete or limited by currently discovered natives:

- **Many options are still experimental or non-functional** — some toggles/actions may have no visible effect or only work on specific models.
- **Vehicle Customs** — available body parts, paints, and underglow depend on the vehicle's RAGE9 mod kit (e.g. police cruisers do not have underglow/spoiler slots).
- **Vehicle Ownership** — early story chapters do not expose a permanent personal-vehicle garage icon; *Claim Vehicle Ownership* currently operates at the entity flag level (clears stolen flag, unlocks doors/ignition, prevents despawn).
- **Weapons, Peds & Wardrobe** — inventory transactions, ped model streaming, and wardrobe dressing are still being stabilized across builds.
- **Animations** — GTA VI scenario hashes are not fully mapped yet; built-in actions use verified `TASK::` natives, while custom scenario hashes can be added via `assets/catalogs/scenarios.txt`.
- **Camera FOV Override** — `1.0.2.1` has no direct gameplay-camera FOV native, so FOV override currently uses a scripted follow camera.

---

## Installation (Nexus Mods / End-Users)

### Option A: ViceHook / `mods\` Folder (Recommended)
1. Download and extract `NativeVI-x64.zip`.
2. Copy `NativeVI.asi`, the `assets/` folder, and `NativeVI_Core.dll` (inside `mods\NativeVI_Core\` for hot-reload, or directly in `mods\`) into your runner's `mods\` directory — or run `install.bat` for guided setup.
3. Launch the game and press **`F4`** (or **`RB + D-Pad Right`** on controller) to open the menu.

### Option B: Standalone Proxy Loader
1. Copy `version.dll` (or `xinput1_4.dll`), `NativeVI.asi`, `NativeVI_Core.dll`, and `assets/` next to the game executable.
2. Launch the game.

### Option C: Offline Preview (No Game Required)
Run `NativeVI_Preview.exe` directly on your Windows desktop to preview the DX12 Linear.app UI, test themes, and configure hotkeys/locales offline.

---

## Default Controls

| Action | Keyboard | Numpad | Controller |
| :--- | :--- | :--- | :--- |
| **Open / Close Menu** | `F4` | — | `RB + D-Pad Right` |
| **Navigate Up / Down** | `Arrow Up / Down` / Mouse Wheel | `Num 8 / Num 2` | `D-Pad Up / Down` |
| **Adjust Left / Right** | `Arrow Left / Right` | `Num 4 / Num 6` | `D-Pad Left / Right` |
| **Select / Toggle** | `Enter` | `Num 5` | `A` |
| **Back** | `Backspace` | `Num 0` / `Num -` | `B` |
| **Favourite Item** | `Tab` | — | — |
| **Noclip** | `F6` | — | — |
| **FreeCam** | `F2` | — | — |
| **OBS Clean Mode** | `F3` | — | — |

*(All hotkeys can be rebound in **Settings → Keybinds**. NativeVI also adapts default keys automatically on compatibility layers that reserve `F1`–`F8`.)*

---

## Adding a Community Translation

1. Copy `assets/locales/en-US.json` to `assets/locales/<your-locale>.json` (or `%LOCALAPPDATA%\NativeVI\locales\<your-locale>.json`).
2. Translate the UTF-8 values (keep keys unchanged). Any missing key automatically falls back to `en-US`.
3. Restart or reload and select your language in **Settings → Language**.

---

## Building from Source (Windows x64 / MSVC 2022)

```powershell
cmake --preset windows-x64-release
cmake --build build/windows-x64-release --config Release --parallel
ctest --test-dir build/windows-x64-release -C Release --output-on-failure
.\tools\Package-Release.ps1
```

Logs and user configuration are stored under `%LOCALAPPDATA%\NativeVI\` (`logs\nativevi.log`, `config.ini`).

---

## Story Mode Only

NativeVI enforces an offline / Story Mode policy (`OnlineGuard`) and automatically disables gameplay modifications if an online session is detected.

## License & Copyright

**Copyright (c) 2026 BigEnd. All Rights Reserved.**

This project is **not open source**. Unauthorized copying, modification, redistribution, re-uploading, or commercial use is strictly prohibited without prior written permission from the author. **Use of this source code or repository for AI / LLM training, scraping, or automated code copying is expressly forbidden.**

See [LICENSE](LICENSE) for full terms and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for third-party library notices.
