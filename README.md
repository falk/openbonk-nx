# OpenBonk NX

Unofficial Nintendo Switch port of **Megabonk**, built on the [OpenBonk](https://github.com/martin2844/OpenBonk) Android runtime and [Project Dream NX](https://github.com/aks796/projectdream_nx) (`vkdk` on `deko3d`).

> **No game files or prebuilt binaries included.** Supply your own Steam copy of Megabonk to build and pack locally.

## Controls

| Action | Button |
|---|---|
| Move / Look | Left Stick / Right Stick |
| Jump | `A` or `R` |
| Slide | `B` or `L` |
| Interact | `X` |
| Aim | `Y` or `ZL` |
| Map & Stats | `ZR` or `−` |
| Ability | `L3` |
| Pause / Back | `+` / `B` in menus |

## Build with Docker (No Unity License Required)

Builds `openbonk-unity.nro` (with all native Switch loader optimizations) and packs your Steam copy of Megabonk against the upstream `v0.1.45-beta` base APK:

```sh
docker build -t openbonk-nx-builder .
docker run --rm \
  -v "$PWD:/workspace" \
  -v "/path/to/Steam/steamapps/common/Megabonk:/megabonk:ro" \
  openbonk-nx-builder bash switch/docker-build.sh /megabonk
```

Copy `dist/openbonk-unity/` to `sdmc:/switch/openbonk-unity/` on your Switch SD card and launch `openbonk-unity.nro` via **hbmenu / Sphaira title override** (hold `R` while launching a game) for full RAM and 3 CPU cores, or use a 4-core forwarder.

## Extra Performance Build (With Unity License)

To also compile this repo's Switch C# and GPU-instanced shader optimizations (`OPENBONK_SWITCH=1`) into `OpenBonk.apk`, you need **Unity `2023.2.22f1`** (with Android Build Support and a free Personal license) and **AssetRipper `2.0.0`**:

1. Export a local Unity project from your Steam copy of Megabonk:
   ```sh
   python3 tools/export-steam-unity-project.py \
     --game /path/to/Megabonk \
     --assetripper /path/to/AssetRipper.GUI.Free \
     --output /path/to/steam-export
   ```
2. Build the Switch-tuned APK locally (data-embedded — keep private, never redistribute):
   ```sh
   OPENBONK_SWITCH=1 python3 tools/build-local-unity-apk.py \
     --base-project /path/to/steam-export/ExportedProject \
     --unity /path/to/2023.2.22f1/Editor/Unity \
     --lua-library build/android/lib/arm64-v8a/libmegabonk_lua.so \
     --output /path/to/switch-build \
     --application-id com.openbonk.nx
   ```
3. Build `openbonk-unity.nro` with Docker above and copy `Megabonk-arm64-launcher-test.apk` as `OpenBonk.apk` next to `openbonk-unity.nro` (optionally repacked uncompressed as `ZIP_STORED` for faster SD reads).

## Docked Mode & `config.txt`

Hot dock/undock is supported automatically. Handheld requests `460.8 MHz` GPU (`0x92220008`, restored on exit); docked uses Horizon's native clocks. `config.txt` is generated next to `openbonk-unity.nro` on first launch:

- `docked_1080 0|1` — `0` renders 720p when docked (default); `1` renders native 1080p when docked and switches back to 720p when undocked.
- `particle_interval 2` — Half-rate particle updates with time compensation (`1` for full rate).
- `native_crowd 1` — Native ARM64/NEON crowd separation and pursuit; close to Unity physics but not identical (`0` for Unity physics).
- `fast_dispatch 1` / `lean_scripts 1` — Native fast paths for script dispatch, input sampling, and pooling.
- `fog_cull 0` / `object_distance 0` — Optional and off by default. `fog_cull 1` clips distant geometry behind fog and `object_distance 140` caps the Object layer; both are faster, but distant objects can pop in.

The game's own Video settings also help: lowering bloom, ambient occlusion, motion blur, anti-aliasing and shadows there saves GPU time. Low performance mode turns the heavy effects down together, but also limits the game to 30 FPS and 480p.

## Credits

- **Megabonk** — Original game by **Vedinad** (unofficial fan port; not affiliated or endorsed).
- **OpenBonk** — Android port, reconstructed C# scripts, shaders, mod runtime, and Steam importer by **[martin2844](https://github.com/martin2844/OpenBonk)**.
- **Project Dream NX & `vkdk`** — Switch ARM64 loader and Vulkan-to-`deko3d` layer by **[aks796](https://github.com/aks796/projectdream_nx)**.
- **devkitPro** — `devkitA64`, `libnx`, `deko3d`, `uam`, and Switch portlibs.
- **AssetRipper**, **Ryujinx / Ryubing**, and **Atmosphère** — Tooling and homebrew ecosystem.
