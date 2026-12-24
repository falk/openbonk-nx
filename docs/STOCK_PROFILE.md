# Stock OpenBonk targeting and XP experiment

The experiment lives in the Profile swarm benchmark. The regular loader and
the contents of both APKs are unchanged. Only use the stress harness with a
disposable save. It changes the equipped weapons, simulation clock and player
health for the test process.

## Build and compare

From the repository root with devkitPro configured, use the NRO printed by
each command. Keep the two outputs in their separate build directories.

```sh
bash switch/loader/test.sh
OVERLAP=1 bash switch/loader/build_swarm.sh visibility
OVERLAP=1 STOCK_PROBE=1 bash switch/loader/build_swarm.sh visibility
```

Use the first NRO for the two reference runs and the second for the stock
experiment. Use the same Profile input script, replay route, settings and
handheld clocks on every run. Put a single `n` in the test directory's
`ob-overlap.txt` to hold frame overlap on. Capture nxlink output separately.
The original runs used the local test rig's `build/cpu/active.txt` and
`build/cpu/route.txt`. They are outside the tracked source tree.

```sh
python3 switch/loader/stock_report.py stock.log experimental.log unity.log
```

The report intersects complete 120-frame gameplay windows by replay index
and divides total frames by elapsed time. It excludes menus, partial windows
and windows missing from any log. The second half uses the latter half of
that intersection. The diagnostic counters cover each full log.

## Scope

- `stock_target.h` replaces the candidate search in EnemyTargeting when a
  current native crowd snapshot exists. It builds a separate managed collider
  array. The game still chooses targets and checks visibility. The snapshot
  precedes physics integration and can return a different order or set of
  enemies. Identical replay inputs do not guarantee identical combat.
- `stock_orbs.h` and `stock_quads.h` draw XP pickups as camera-facing quads
  using the stock material, transform, colors and mesh API. The atlas layout
  and layer are specific to this build. Excess pickups stay on stock rendering.
  The original particle renderer is hidden only after a draw submission.
  This does not batch damage text, enemy meshes or weapon effects.
- The first trial used a 512-orb buffer and left particle simulation running.
  The revision uses 256 slots, stops the replaced particle systems, and reuses
  identical consecutive searches within a physics tick. The two changes were
  tested together. No claim about their individual effects follows.
- These are process-lifetime Profile probes. They do not establish gameplay
  or visual parity, compatibility with other APKs, or redistribution rights.

## Lite results, 24 December 2026

One run per configuration, handheld 1280×720, 460.8 MHz GPU, 60 FPS cap.
All four runs reached 300 enemies. There were 92 shared windows (11,040
frames) over replay indices 1–97. Results use these same windows throughout.
The APK hashes match the packed stock and optimized inputs recorded in
[the private delta experiment](SWITCH_RUNTIME_PATCH.md).

| Configuration | FPS | Later half FPS | Frame ms | GPU ms | Draws/frame | Mean enemies |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Stock (qrefs) | 47.57 | 43.72 | 21.02 | 10.46 | 989.4 | 74.1 |
| First trial (qxp1) | 46.28 | 42.92 | 21.61 | 10.74 | 989.3 | 75.5 |
| Revised (qxp2) | 47.82 | 44.07 | 20.91 | 10.27 | 997.8 | 79.8 |
| Unity (qrefn) | 59.04 | 59.52 | 16.94 | 8.22 | 386.4 | 74.5 |

The revised run recorded 36,896 native results (one exact reuse), 20,969
fallbacks and 12,903 XP batch submissions, with no reported invocation
failures. The final screenshot was largely obscured by red and black geometry.
It could not establish visual parity. The revised second half averaged 75.1
enemies against 62.8 for stock. One run at each workload cannot establish a
speedup of 0.25 FPS. Keep the experiment disabled for ordinary builds.

The benchmarks used the same locally retained swarm tree for both references
and both trials, with the probe added only for the trials. The retained tree
has a different particle signature scan in engine_scan.h from the current
checkout. The current build command was also compiled and tested on the host.
Local logs and the per-window CSV are in build/cpu. Future work should isolate
each change and count draws by material and pass before choosing the next batch.
