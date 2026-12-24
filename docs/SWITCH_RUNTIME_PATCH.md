# Applying Switch optimizations without a local Unity Editor

A private binary delta reproduced the complete optimized runtime exactly. Keep
the delta private. It contains game audio. The result establishes feasibility
for a specific pair of builds, with no change to the public build process.

## Reproduction

Use the packed output of `switch/build.sh` as `stock.apk` and the packed output
of `switch/build.sh --unity` as `optimized.apk`. Save each separately because
the two builds use the same output path. Work in a private temporary directory.
Only the producer needs the optimized APK to generate the delta.

```sh
umask 077
xdelta3 -9 -B 536870912 -S lzma -e -s stock.apk optimized.apk private.delta
xdelta3 -B 536870912 -d -s stock.apk private.delta reconstructed.apk
sha256sum stock.apk optimized.apk reconstructed.apk
cmp optimized.apk reconstructed.apk
```

Measured with xdelta3 3.0.11 and existing local builds on 2026-12-24.

| Input or output | SHA-256 |
| --- | --- |
| Public OpenBonk v0.1.45-beta | `5395fe7692e4f2b4e3cd7072b1dc557bf802af41835f5a5c4e35edbc9968a99a` |
| Packed stock with Steam content | `14d2ba1e13c15c5bc290707fa9f0bac4c920b55465dd8b44855064952ae14a7f` |
| Optimized and reconstructed | `cfe807a9e7e3191637bba03a360091380e8b2a3b90f994d36a182edb3e4a2aed` |

The delta was 81,151,529 bytes. Applying it to the public download failed
with a short source error. The tested base includes the local Steam import.
The same loader can consume the reconstructed file. No hardware run was
performed here. Different Steam versions, platform exports and regenerated
archives may have different bytes. Check both hashes before installing.

## Why a smaller patch needs more work

- **Game content.** After removing secondary compression with
  `xdelta3 recode -S none private.delta raw.delta`, the raw delta contained
  1,024 consecutive bytes starting at offset 65,536 in the optimized
  `assets/bin/Data/sharedassets1.resource` FSB5 audio bank. That sequence
  was absent from the corresponding stock bank. A Steam prerequisite alone
  does not prevent game content from entering the patch.
- **Code.** The optimized IL2CPP metadata includes XpOrbBatch, DamageNumberBatch,
  SharedEffect and SwitchRuntimeDefaults. All four were absent from stock.
  The Switch branch in NativeAndroidBuild.cs also changes compiler settings,
  engine stripping and shader variant retention. Keep the matching engine,
  IL2CPP library, metadata and initialization data together during testing.
- **Scenes.** UnityPy inspection of MonoScript properties and MonoBehaviour
  references found that MyInputManager changes from 56 to 32 serialized bytes
  in levels 1, 2 and 4. PlayerCamera's script ID moves from 88 to 72 and
  Enemy's from 1188 to 1185. ID changes are harmless within a consistent
  archive. Mixing files requires resolving references by script identity.
- **Graphics.** The hashed file containing MK/Toon/Built-in/Standard/Simple
  grows from 75,004 to 160,092 bytes. The two archives share only 390 paths,
  of which 300 differ by CRC. Path comparisons overstate content changes
  because Unity renames hashed files. Match shaders by object name.

## Next experiment

Build a private hybrid using the stock Steam import as the content base.
Keep its audio, textures, meshes and localization. Test the matched runtime
set first, adapting serialized fields and initialization where required.
Then map optimized shader variants and material flags to stock references.
Verify boot, controls in all three scenes, saves, XP orbs, damage numbers
and instancing on the Lite. Repeat the README swarm benchmark against both
baselines. Audit the origin and distribution rights of every supplied
component before publishing anything. A maintainer-built runtime integrated
with upstream's Steam importer would avoid relying on whole-archive hashes.
