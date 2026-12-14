# Third-Party Notices and Ecosystem Acknowledgements

NativeVI is an original, proprietary (**All Rights Reserved**) C++20 implementation by BigEnd. It contains zero game code, assets, or binaries, and is not affiliated with Rockstar Games or Take-Two Interactive. Third-party open-source dependencies listed below remain under their respective licenses.

## Bundled Open-Source Dependencies

### Dear ImGui (MIT License)
- Repository: https://github.com/ocornut/imgui
- Copyright (c) 2014-2025 Omar Cornut
- Used under the MIT License for layout geometry and draw-list generation.

### MinHook (BSD 2-Clause License)
- Repository: https://github.com/TsudaKageyu/minhook
- Copyright (c) 2009-2017 Tsuda Kageyu
- Used under the BSD 2-Clause License for x64 function detouring inside `NativeVI.asi`.

### Bundled Typography (SIL Open Font License 1.1)
- **Barlow & Barlow Condensed** (`assets/fonts/Barlow*.ttf`) — Copyright (c) Jeremy Tribby (SIL OFL 1.1).
- **IBM Plex Mono** (`assets/fonts/IBMPlexMono-Medium.ttf`) — Copyright (c) IBM Corp. (SIL OFL 1.1).

## Public Ecosystem Data & Research Acknowledgements

- **GTA VI NativeDB (CC BY 4.0):** Public native names, hashes, and ABI annotations documented by `modpapi/scripthook-vi` and `letilav0/VISE` (`https://creativecommons.org/licenses/by/4.0/`).
- **VISE ABI & RAGE9 Research (MIT):** `letilav0/VISE` public documentation on `VirtualQuery` mapped-PE detection, 16-byte entity handles, and `game_scarlett_master.exe` 1.0.2.1 build profiles.
- **Kerosene & ViceHook Research (MIT):** `ACDevkit/Kerosene` and `0x000NULL/vicehook` public documentation on multi-runner hotkeys, selective input gating, and 1.0.2.1 native ABI behaviors.
- **IMZMapEditor & OpenRage (MIT):** Public documentation of RAGE9 `MurmurHash3_x64_128` (low 64-bit) model hashing and permissive catalog data (`assets/catalogs/vehicles.txt`, `assets/catalogs/props.txt`).
- **Kerosene Permissive Catalog Data (MIT / CC BY 4.0):** `assets/catalogs/peds.txt`, `assets/catalogs/weapons.txt`, and `assets/catalogs/locations.txt` (`locations.txt` licensed under Creative Commons Attribution 4.0 International, `https://creativecommons.org/licenses/by/4.0/`).
- **Public Community Research Credits:** Courteous acknowledgement to public RAGE9 research documented across the GTA VI modding ecosystem, including **KLVS and Z-ROX** and **worldsmith by worldsmithh**.
