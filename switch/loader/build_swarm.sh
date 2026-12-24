#!/usr/bin/env bash
# One-run timing experiment. Only launch with a disposable save.
set -euo pipefail
case "${1:-timing}" in
    timing|equipped|visibility|particles|lean|crowd|compare|walls) ;;
    *) echo "Use timing, equipped, visibility, particles, lean, crowd, compare or walls" >&2; exit 2 ;;
esac
here=$(cd "$(dirname "$0")" && pwd)
base="$here/../../build/unity-loader"
bash "$here/build.sh" Profile
dest=$(mktemp -d "$base/swarm.XXXXXX")
cp -a "$base/Profile/." "$dest/"
cd "$dest"
patch --batch -p1 < "$here/swarm.patch"
sed -i '/^  select_handheld();$/i\  if (!__nxlink_host.s_addr) { // no PC attached, as in an emulator: keep the reports in a file\n    char out[512];\n    snprintf(out, sizeof out, "%s/ob-stdout.txt", path_base());\n    if (freopen(out, "w", stdout)) {\n      setvbuf(stdout, NULL, _IOLBF, 0);\n      __nxlink_host.s_addr = 1;\n    }\n  }' source/main.c
if [[ ${1:-timing} == visibility || ${1:-timing} == particles || ${1:-timing} == lean ]]; then
    cp "$here/swarm_loadout.h" "$here/swarm_visibility.h" "$here/swarm_replay.h" source/
    # The script's clock counts frames once gameplay starts (swarm_replay.h).
    sed -i 's/armGetSystemTick()/ob_script_tick()/; s/^#include <vkdk.h>$/&\nu64 ob_script_tick(void);\nvoid ob_script_pad(u64 *, int *, int *);/; s/^  pad_of(0, held, lx, ly, rx, ry);$/&\n  ob_script_pad(held, lx, ly);/' source/test_script.c
    # Every [frames] line covers the same 120 frames of play in each run.
    sed -i 's/^  extern _Atomic int ob_count, ob_final;$/  extern _Atomic unsigned ob_play_frames;\n  static unsigned window;\n  if (!count \&\& active) {\n    unsigned next = ob_play_frames \/ 120;\n    if (next == window) {\n      gpu = vkdkGpuBusyTotalNs();\n      vkdkTakeStats(\&stats);\n      return;\n    }\n    window = next;\n  }\n&/; s/"high=%d final=%d",$/"high=%d final=%d window=%u",/; s/^           lo, hi, active_frames);$/           lo, hi, active_frames, window);/' source/main.c
    sed -i '/^  config.gfx_mt = 1;/a\  config.native_crowd = 1;' source/main.c
    if [[ ${OVERLAP:-} == 1 ]]; then
        sed -i '1i#define OVERLAP_COMPARE' source/dispatch.c source/particles.c
    fi
    if [[ $1 == particles ]]; then
        sed -i '/^  config.gfx_mt = 1;/a\  config.particle_interval = 2;' source/main.c
        sed -i '1i#define PARTICLE_COMPARE' source/particles.c
    elif [[ $1 == lean ]]; then
        sed -i '/^  config.gfx_mt = 1;/a\  config.lean_scripts = 1;' source/main.c
        sed -i '1i#define LEAN_COMPARE' source/lean.c
        sed -i '/^  config.gfx_mt = 1;/a\  config.fast_dispatch = 1;' source/main.c
        sed -i '1i#define DISPATCH_COMPARE' source/dispatch.c
        sed -i '/^  config.gfx_mt = 1;/a\  config.worker_spin_us = 40;' source/main.c
        sed -i '/^  config.gfx_mt = 1;/a\  config.gc_headroom_mb = 128;' source/main.c
        cp "$here/page_probe.c" source/
        sed -i 's/^  vkdkTakeStats(&stats);$/&\n  extern unsigned long long ob_command_bytes;\n  ob_command_bytes = stats.command_bytes;/' source/main.c
        sed -i '1i#define WAKE_COMPARE' source/wake.c source/main.c source/libc_shim.c
    fi
    { echo '#define EQUIPPED_SWARM'; echo '#define SCREEN_COUNTS'; [[ ${EFFECTS:-} != 1 ]] || echo '#define EFFECT_COUNTS'; cat "$here/swarm.c"; } >source/swarm.c
elif [[ ${1:-timing} == equipped ]]; then
    cp "$here/swarm_loadout.h" source/
    { echo '#define EQUIPPED_SWARM'; cat "$here/swarm.c"; } >source/swarm.c
elif [[ ${1:-timing} == crowd || ${1:-timing} == compare || ${1:-timing} == walls ]]; then
    if [[ $1 == compare ]]; then
        sed -i '1i#define CROWD_COMPARE' source/crowd.c
    elif [[ $1 == walls ]]; then
        sed -i '1i#define WALL_COMPARE' source/crowd.c
    fi
    # Native contacts and pursuit with an unchanged physics step and starter kit.
    sed -i '/^  config.gfx_mt = 1;/a\  config.native_crowd = 1;' source/main.c
    { echo '#define CROWD_STRESS'; cat "$here/swarm.c"; } >source/swarm.c
else
    cp "$here/swarm.c" source/
fi
case ${1:-timing} in
    # The baselines keep Unity's own crowd physics.
    timing|equipped) sed -i '/^  config.gfx_mt = 1;/a\  config.native_crowd = 0;' source/main.c ;;
esac
sed -i 's/^  vkdkSetZcull(config.zcull == 1);$/&\n  vkdkTimePasses(1);/; s/^  if (__nxlink_host.s_addr) puts(report);$/&\n  if (__nxlink_host.s_addr) vkdkReportPasses(print_pass);/; s/^static void setup_vulkan(void) {$/&/' source/main.c
sed -i '0,/^static int compare_ns(/s//static void print_pass(const char *text) { printf("[gpu] %s\\n", text); }\n&/' source/main.c
if [[ ${STOCK_PROBE:-0} == 1 ]]; then
    cp "$here"/stock_{target,orbs,quads}.h source/
    sed -i '1i#define OB_STOCK_PROBE' source/crowd.c
fi
make clean MODE=Profile
make -j4 MODE=Profile
echo "$dest/openbonk-unity.nro"
