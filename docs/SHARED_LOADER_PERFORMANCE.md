# Performance work shared by both Switch builds

26 December 2026 · Compared with loader source at `c4838cc`

Both build paths use the same Switch executable. The largest measured change
is in checking an existing installation. The loader reads about 100 MB less
from the APK during setup. In gameplay, the changes save microseconds in
crowd physics and particle scheduling. The [wall-climbing follow-up](#wall-climbing-cooldown-follow-up)
measures FPS with the new cooldown check enabled and disabled. That test
isolates the cooldown change from the other optimizations.

## Starting the game

The loader already has the ZIP directory in memory. Resolving each entry's
local header while looking for libraries could pull in a 256 KiB block for
an unrelated asset. [The APK patch](../switch/loader/apk_directory.patch)
filters names first and resolves only entries whose exact location is
needed. Extraction checks all selected library headers before replacing
any libraries. Asset enumeration and the video resource check also filter
by name first.

| Local APK | First extraction, MB read | Reusing libraries, MB read | Cache block reads on reuse |
|---|---:|---:|---:|
| Stock Android | 202.78 → 102.11 | 101.91 → 1.51 | 389 → 6 |
| Tuned Unity export | 191.24 → 93.34 | 99.35 → 1.44 | 380 → 6 |
| Tuned runtime with local Steam import | 193.74 → 93.34 | 101.84 → 1.44 | 389 → 6 |

The [Linux harness](../switch/loader/test_apk_directory.c) runs the loader's
`apk_setup`, ZIP reader and filesystem cache in a fresh process for each
measurement. Each MB represents one million bytes returned by the host
stand-in for `fsFileRead`. The library cache is empty on the first run and populated on
the second. Extracted library names and SHA-256 hashes matched the baseline
for every package. Some assets may be read later. Measuring physical SD
traffic or time to the menu requires a separate test.

## Crowd physics and particles

[The native solver](../switch/loader/crowd_solver.c) shifts eight indices at
once on ARM64 when the entire block must move. A strict comparison keeps
equal bounds in their original order. Contact projection reuses inverse
masses already loaded into registers and the known contact count.

[Particle ordering](../switch/loader/particles_core.h) now partitions systems
in one pass per half, preserving order within each priority group. It
rechecks flags after Unity runs the first half. The [engine scan](../switch/loader/engine_scan.h)
tries the original 0x1200 instruction words first and retries up to 0x1800
for the stock layout. Both ranges require unique signatures and the correct
marking target. A single wide scan would find a second trigger on tuned.
Unrecognized layouts retain the existing fallback.

### Paired results on the grey Switch Lite

| Routine | Build | Median time saved per call | Faster samples |
|---|---|---:|---:|
| Physics, ≥150 bodies | Stock | 24.92 µs (1.79%) | 100 / 108 |
| Physics, ≥150 bodies | Tuned | 26.35 µs (2.08%) | 102 / 107 |
| Physics, all sizes | Stock | 0.94 µs | 315 / 514 |
| Physics, all sizes | Tuned | 0.94 µs | 319 / 502 |
| Particle ordering | Stock | 10.31 µs | 644 / 683 |
| Particle ordering | Tuned | 2.29 µs | 626 / 655 |

All 1,016 physics comparisons and 1,338 particle orderings matched. Each
saving is the median of the per-call differences. Percentages use the
median of the per-call ratios. The dense cases are included in the totals.
Median input counts for particle ordering were 247 systems on stock and
85 on tuned. Both replays showed combat effects, enemies and the HUD in
the final capture. These single views cannot verify every effect.

The second routine can benefit from warm caches. In dense physics, running
the new code first still saved a median 22 µs on stock and 26 µs on tuned.
For particle ordering those figures were 6.9 and 1.1 µs. Below 150 bodies
the physics gain was inconsistent and changed sign with execution order.
One synthetic case with 210 already sorted bodies and no contacts used
10.7% more ARM64 instructions. Its running time on the Lite is unknown.

### How the Lite measurements work

The grey Switch Lite ran one scripted 1280×720 combat replay per build at a 60 Hz
limit with frame overlap enabled, reduced effects and no stack sampling.
The tuned test used the private Steam import. Its engine and all 25 runtime
entries matched the tuned export. The asset archives differ. Both runs
reported `in_turns=1`. The table includes every paired sample through
shutdown, after gameplay window 58 on stock and 59 on tuned.

A temporary Profile executable ran both versions of each routine on the
same inputs, alternating which ran first. Every seventh native solver call
restored the original bodies before each version and compared the results,
sorted indices, pair counts and contacts including accumulated impulses.
Every eleventh ordering call with systems present compared the exact
pointer sequence. Unity ran the resulting update once. Timers excluded
copying the test inputs, checking the answers and reporting results.

The particle test compares the two ordering algorithms *after* child
marking. It excludes Unity's simulation and cannot quantify the separate
effect of enabling staggered scheduling on stock. The diagnostic executable
kept graphics counters and used the earlier APK setup. That session's
Release executable included the four changes measured or described above.

### Where to look next

In the 14 dense 50-step reports per build, [wall checks](../switch/loader/wall_bridge.h)
averaged 0.80 ms per step on stock and 0.45 ms on tuned. Each report had
50 active steps and at least seven samples, all with ≥150 bodies. The
timings include the original calls. The follow-up below separates the
common cooldown case from active climbing. The remaining calls include
collision queries and checks that can still exit early.

In gameplay windows 45–57 the timed Unity particle calls averaged 2.06 ms
per frame on stock and 0.73 ms on tuned. The difference in systems passed
to Unity was substantial (189 versus 51 per frame). Investigate where the
extra systems originate before reducing effect quality. Neither timing is
an estimate of how much work can safely be removed.

## Wall-climbing cooldown follow-up

The stock game casts on every active climb. Tuned can wait 60 ms while
climbing. Both immediately return zero if the enemy is **not climbing**
and its next check is strictly in the future. [The updated hook](../switch/loader/wall_bridge.h)
handles only that shared case. It reads the live `MyTime.time` field and
keeps the existing code for active climbs, checks due now and occupied
cache slots requiring invalidation. The existing two-tick approximation
for continuing climbs is unchanged.

The first 256 eligible calls go to the original game. A different return
value, climbing flag or deadline disables the shortcut. Missing clock or
deadline metadata leaves the previous hook in place. [Host tests](../switch/loader/test_wall.c)
cover expiry, clock changes, active climbing, cache collisions, missing
fields and verification failures. A separate 500,000-call simulation
matched the old hook's return values, state and cached probe on every call.

**Neither build showed a clear overall FPS gain.** Both spent about
6 µs less per physics step in the wall hook. The shortcut avoided calling
the game for about 93% of checks. Those calls already returned without
performing a collision query.

| Build | Baseline FPS | Updated FPS | Change | 95% resampling range for change | Wall time per step | Frames per mode |
|---|---:|---:|---:|---:|---:|---:|
| Stock | 46.81 | 46.85 | +0.04 | −0.23 to +0.31 | 191.3 → 185.5 µs | 4,800 |
| Tuned | 58.64 | 58.78 | +0.14 | −0.04 to +0.34 | 131.6 → 125.8 µs | 4,704 |

Stock changed by −0.48 and +0.54 FPS in the two passes. Tuned changed
by +0.15 and +0.13 FPS. Keeping the transition frames changed the pooled
deltas to +0.02 and +0.14 FPS respectively. The 95th percentile of
frame time went from 29.24 to 29.30 ms on stock and 21.23 to 21.15 ms on
tuned.

In the dense section (windows 11–15, about 208 enemies), stock went
from 45.74 to 45.35 FPS and tuned from 55.11 to 55.97 FPS. This covers
only 480 intervals per mode. The larger differences over this short
section warrant caution. All four runs passed the 256-call check.

### What the FPS test measures

Each APK ran the same seeded 720p route twice on the grey Lite with a
60 Hz limit, a 460.8 MHz GPU, overlapping frames and reduced effects.
Stock used the Android package. Tuned used the original Unity export.
Both ran the same diagnostic Profile executable. Each physics step ran
one implementation. The baseline includes the previous wall cache and
the shared physics and particle changes above.

Within each 120-frame gameplay window, four 30-frame blocks used the
order old/new/new/old or its inverse. The second pass reversed every
assignment. FPS is total measured frames divided by elapsed time at the
presentation callback. The replay's simulated 60 Hz clock only drives
gameplay. The first five intervals per block were skipped to allow
rendering to catch up with the switch. Intervals 6–29 give equal sample
counts even when the presentation thread sees 29 or 31 frames in a block.
Wall time includes all calls across the corresponding physics steps.

The comparison starts at window 2 and ends at 57, inclusive. It requires
complete windows in both passes on the same APK, with 24–26 fixed steps
per block. Stock omits windows 2, 3, 17, 22, 23 and 40. Tuned omits 2, 3,
17, 22, 24, 40 and 54. These exclusions cover verification, interruptions,
incomplete measurements and the scripted equipment grants. The reported
uncertainty range resamples adjacent pairs of windows 10,000 times,
keeping both runs together.
It describes variation along this route. Two replays per build cannot
establish a general FPS improvement.

## Release rendering

[Release builds](../switch/loader/build.sh) now omit the graphics layer's
unused draw and binding counters, submission timestamp lists and wait-time
measurements. [The patch](../switch/loader/vkdk_stats.patch) preserves Vulkan
timestamp queries, queue ordering, fences, semaphores, copy diagnostics and
nxlink output. The size of any frame-time gain remains unmeasured.

## Verification

Run `bash switch/loader/test.sh` on Linux. It covers synthetic APK setup
and cache invalidation, missing and malformed entries, both particle layouts,
ambiguous and truncated signatures, ordering ties, scalar and ARM64 crowd
tests, and the graphics symbols with instrumentation on and off. No APK
is needed. To check a private engine, compile
[`test_engine_scan.c`](../switch/loader/test_engine_scan.c) with `cc -O2`
and run it on the APK's ARM64 `libunity.so`.

The suite passed, including a 5,000-frame particle simulation. A separate
comparison of the old and new solvers passed 720 cases on the host and
emulated ARM64, including equal bounds and contact overflow. The standard
scalar-versus-NEON test disables fused multiply-add contraction. With the
production compiler defaults, scalar and NEON can round differently in
both revisions. The on-device comparison checks old against new NEON.

Release, Profile and Debug built successfully. Inspection of the linked
binaries confirmed that only Profile and Debug contain the frame statistics
and SD log paths. Before the wall change, a separate Release launch with
the stock APK reached the main menu on the Lite. After shutdown the two existing SD logs retained
their names, sizes and SHA-256 hashes. No new log appeared in the test
folder. This check covered normal startup and the menu. It did not induce
a crash or measure gameplay FPS.
