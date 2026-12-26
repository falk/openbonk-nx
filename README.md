# OpenBonk NX

Unofficial Nintendo Switch port of **Megabonk**, built on the [OpenBonk](https://github.com/martin2844/OpenBonk) Android runtime and [Project Dream NX](https://github.com/aks796/projectdream_nx) (`vkdk` on `deko3d`).

> **No game files or ready-made downloads.** You build it from your own Steam copy of Megabonk with one command. A Unity licence is optional: see [Build](#build).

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

## Build

You need Linux, Docker and your own Steam copy of Megabonk. There are two ways to build, and **you do not need a Unity licence to play**:

| | Without a Unity licence | With a Unity licence |
|---|---|---|
| Command | `switch/build.sh` | `switch/build.sh --unity` |
| Switch loader (`openbonk-unity.nro`) with its CPU and GPU work | ✅ | ✅ the same file |
| Game code and shaders | OpenBonk's ready-made Android build (`v0.1.45-beta`) | Compiled from this repo, tuned for Switch |
| Fewer draw calls: instanced shaders, damage numbers and XP orbs drawn as single meshes | – | ✅ |
| Faster enemy, targeting, pickup, HUD and map scripts | – | ✅ |
| Speed on a Switch Lite, whole test¹ | about 46 FPS | about 59 FPS |
| Speed on a Switch Lite, second half (heaviest)¹ | about 41 FPS | about 59 FPS |
| Extra software | – | Unity `2023.2.22f1` with Android Build Support, Python 3 |
| Free disk space | about 10 GB | about 20 GB, plus 13 GB for the Unity editor |

¹ Average of two runs of each, about four minutes of play, handheld, with a 60 FPS limit: the same scripted fight with four fully upgraded weapons and up to about 300 enemies, running, jumping and turning the camera. Normal play is lighter.

Start without a licence. If big fights are too slow for you, build again with one.

### Without a Unity licence

```sh
git clone https://github.com/falk/openbonk-nx.git
cd openbonk-nx
switch/build.sh
```

The script looks for Megabonk in your Steam libraries. If it is somewhere else, add `--game /path/to/Megabonk`.

### With a Unity licence

The free **Unity Personal** licence is enough if you qualify: at the time of writing, no more than US$200,000 in revenue or funding over the last 12 months. See [Unity's plans](https://unity.com/products) and [terms](https://unity.com/legal/editor-terms-of-service/software) for the current rules.

1. Install [Unity Hub](https://unity.com/download) and sign in. That normally activates Unity Personal; if not, use **Settings → Licenses → Add license → Get a free personal license**.
2. Install [Unity `2023.2.22f1`](https://unity.com/releases/editor/whats-new/2023.2.22f1), exactly that version, with **Android Build Support** including **OpenJDK** and **Android SDK & NDK Tools**.
3. Check the setup, then build:
   ```sh
   switch/build.sh --unity --check
   switch/build.sh --unity
   ```

If Unity is not in Unity Hub's usual folder, use `--unity /path/to/2023.2.22f1/Editor/Unity`. Temporary files go to `../openbonk-nx-work`, or to `--work DIR`. Everything else (AssetRipper, the Lua library, exporting your game) is handled by the script, and later builds reuse the export. Unity's code converter (`il2cpp`) sometimes crashes at random; the script then tries that step once more.

### Install

Copy the folder `dist/openbonk-unity/` to `/switch/` on your SD card, so that you have:

```
/switch/openbonk-unity/openbonk-unity.nro
/switch/openbonk-unity/OpenBonk.apk
```

Start `openbonk-unity.nro` from hbmenu or Sphaira **through a game** (hold `R` while launching one). That gives it all the memory and 3 CPU cores; a forwarder can allow 4. Do not start it from the Album.

`OpenBonk.apk` contains your game files either way. **Keep it private and never share it.**

## Docked Mode & `config.txt`

Hot dock/undock is supported automatically. Handheld requests `460.8 MHz` GPU (`0x92220008`, restored on exit); docked uses Horizon's native clocks. `config.txt` is generated next to `openbonk-unity.nro` on first launch:

- `docked_1080 0|1` — `0` renders 720p when docked (default); `1` renders native 1080p when docked and switches back to 720p when undocked.
- `particle_interval 2` — Half-rate particle updates with time compensation (`1` for full rate).
- `native_crowd 1` — Faster code for large crowds of enemies pushing each other and chasing you (`0` for Unity physics only). See [what changes](#what-native_crowd-changes).
- `fast_dispatch 1` / `lean_scripts 1` — Native fast paths for script dispatch, input sampling, and pooling.
- `fog_cull 0` / `object_distance 0` — Optional and off by default. `fog_cull 1` clips distant geometry behind fog and `object_distance 140` caps the Object layer; both are faster, but distant objects can pop in.

The game's own Video settings also help: lowering bloom, ambient occlusion, motion blur, anti-aliasing and shadows there saves GPU time. Low performance mode turns the heavy effects down together, but also limits the game to 30 FPS and 480p.

### What `native_crowd` changes

It replaces one part of the physics: enemies pushing other enemies. Ground, walls, objects, projectiles and contact with the player always use Unity physics.

| | `native_crowd 1` (default) | `native_crowd 0` |
|---|---|---|
| Enemies pushing each other | This loader's solver, using the same sizes, weights and speeds, with no friction or bounce | Unity physics |
| When it runs | From 48 enemies, until there are fewer than 32 (or more than 700) | – |
| Enemies chasing you | The game's own rules in faster code; it checks its first results against the game and switches itself off if one differs | The game's script |
| Flying enemies climbing a wall | May reuse the last wall check for up to two physics steps | Checks every step |
| Enemies swelling before they explode | Push others at their normal size | Push others at their swollen size |
| Area attacks (Unity licence build only) | Find enemies where they were just before the current physics step | Ask Unity physics |

Measured on a PC against Unity's physics, with the game's physics settings and 50–300 enemies on flat ground chasing one target:

- **Moving target:** the crowd keeps the same distance (within 1 %) and is 1–3 % slower. About 3–7 % more enemies touch the target at any moment.
- **Target standing still:** the crowd packs 4–7 % closer and jostles less. With 200 or more enemies it moves at less than half the speed Unity gives it.
- **Overlap:** touching enemies sink into each other a little more, on average 1–4 % of their size instead of 0.2–2 %.

Single enemies end up in different places, so a fight never plays out exactly the same. Set `0` if you want the original physics.

While a Slime, a Wisp or the scorpion miniboss is alive, the whole crowd uses Unity physics, because their collision shapes are off-centre. You then get the original behaviour without the speedup.

## Loader checks

Run `bash switch/loader/test.sh` on Linux with devkitPro (including devkitA64 and libnx), GCC, Clang, LLD, Python 3, Git, Make, GNU patch, zlib development headers and qemu-aarch64. The tests prepare the pinned loader in a temporary directory, check logging flags for all three build modes, and exercise APK extraction, physics, particles, rendering and threading. They need no game files or Unity licence. The first run fetches the loader source if the local cache is empty.

Release keeps SD logging and frame statistics off. Debug and Profile enable both. See the [shared loader measurements](docs/SHARED_LOADER_PERFORMANCE.md) for results on both builds and the [runtime patch research](docs/SWITCH_RUNTIME_PATCH.md) for why the two build paths remain separate.

## Credits

- **Megabonk** — Original game by **Vedinad** (unofficial fan port; not affiliated or endorsed).
- **OpenBonk** — Android port, reconstructed C# scripts, shaders, mod runtime, and Steam importer by **[martin2844](https://github.com/martin2844/OpenBonk)**.
- **Project Dream NX & `vkdk`** — Switch ARM64 loader and Vulkan-to-`deko3d` layer by **[aks796](https://github.com/aks796/projectdream_nx)**.
- **devkitPro** — `devkitA64`, `libnx`, `deko3d`, `uam`, and Switch portlibs.
- **AssetRipper**, **Ryujinx / Ryubing**, and **Atmosphère** — Tooling and homebrew ecosystem.
