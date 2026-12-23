#!/usr/bin/env bash
# Build the Switch loader for the Android Unity player.
set -euo pipefail
mode=${1:-Release}
case "$mode" in
    Debug|Profile|Release) ;;
    *) echo "Use Debug, Profile or Release" >&2; exit 2 ;;
esac
root=$(cd "$(dirname "$0")/../.." && pwd)
revision=53a1f9ddaba8a145fb9386c8054b172a3b41deda
base="$root/build/unity-loader"
src="$base/$mode"
mkdir -p "$src"
if [ ! -d "$base/upstream.git" ]; then
    git init --bare "$base/upstream.git"
fi
if ! git -C "$base/upstream.git" cat-file -e "$revision^{commit}" 2>/dev/null; then
    git -C "$base/upstream.git" fetch --depth 1 https://github.com/aks796/projectdream_nx.git "$revision"
fi
cd "$src"
git -C "$base/upstream.git" archive "$revision" | tar -xf -
patch --batch -p1 < "$root/switch/loader/openbonk.patch"
patch --batch -p1 < "$root/switch/loader/crowd.patch"
patch --batch -p1 < "$root/switch/loader/particles.patch"
patch --batch -p1 < "$root/switch/loader/lean.patch"
patch --batch -p1 < "$root/switch/loader/dispatch.patch"
patch --batch -p1 < "$root/switch/loader/wake.patch"
patch --batch -p1 < "$root/switch/loader/gc.patch"
patch --batch -p1 < "$root/switch/loader/pages.patch"
patch --batch -p1 < "$root/switch/loader/cmdmem.patch"
patch --batch -p1 < "$root/switch/loader/zcull.patch"
patch --batch -p1 < "$root/switch/loader/passtimes.patch"
patch --batch -p1 < "$root/switch/loader/defaults.patch"
patch --batch -p1 < "$root/switch/loader/sampler.patch"
patch --batch -p1 < "$root/switch/loader/anim.patch"
patch --batch -p1 < "$root/switch/loader/shim_fast.patch"
patch --batch -p1 < "$root/switch/loader/config.patch"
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
