#!/usr/bin/env bash
# Build the Switch loader for the Android Unity player.
set -euo pipefail
mode=${1:-Release}
case "$mode" in
    Debug|Profile|Release) ;;
    *) echo "Use Debug, Profile or Release" >&2; exit 2 ;;
esac
root=$(cd "$(dirname "$0")/../.." && pwd)
src="$root/build/unity-loader/$mode"
bash "$root/switch/loader/prepare.sh" "$src"
cd "$src"
cp "$root/switch/loader/"{crowd.c,crowd_solver.c,crowd_solver.h,pursuit.h,pursuit_bridge.h,wall_bridge.h,wall_cache.h} source/
# tools/build_vkdk.sh uses Ninja directly. Limit parallelism for smaller hosts.
sed 's/^ninja -C/ninja -j4 -C/' tools/build_vkdk.sh >tools/build_local.sh
"$DEVKITPRO/tools/bin/uam" -s vert -o grass.dksh "$root/switch/loader/grass.vert"
xxd -i grass.dksh | sed 's/^unsigned/static const unsigned/' >vkdk/src/openbonk_grass.inc
cp "$root/switch/loader/cpu_sample.c" source/
cp "$root/switch/loader/visibility.c" "$root/switch/loader/"{particles.c,particles_core.h,lean.c,dispatch.c,dispatch_core.h,engine_scan.h,wake.c,wake.h,menu_gc.c,anim.c} source/
cp "$root/switch/loader/draw_bindings.hpp" vkdk/src/
sh tools/build_local.sh
make clean MODE="$mode"
make -j4 MODE="$mode"
echo "$src/openbonk-unity.nro"
