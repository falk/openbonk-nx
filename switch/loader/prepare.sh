#!/usr/bin/env bash
# Apply the same pinned loader patch series for builds and host tests.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
revision=53a1f9ddaba8a145fb9386c8054b172a3b41deda
base="$root/build/unity-loader"
src=$1
mkdir -p "$src"
if [ ! -d "$base/upstream.git" ]; then
    git init --bare "$base/upstream.git"
fi
if ! git -C "$base/upstream.git" cat-file -e "$revision^{commit}" 2>/dev/null; then
    git -C "$base/upstream.git" fetch --depth 1 https://github.com/aks796/projectdream_nx.git "$revision"
fi
cd "$src"
git -C "$base/upstream.git" archive "$revision" | tar -xf -
patch --batch --fuzz=0 -p1 < "$root/switch/loader/openbonk.patch"
patch --batch --fuzz=0 -p1 < "$root/switch/loader/crowd.patch"
patch --batch --fuzz=0 -p1 < "$root/switch/loader/particles.patch"
patch --batch --fuzz=0 -p1 < "$root/switch/loader/lean.patch"
patch --batch --fuzz=0 -p1 < "$root/switch/loader/dispatch.patch"
patch --batch --fuzz=0 -p1 < "$root/switch/loader/wake.patch"
patch --batch --fuzz=0 -p1 < "$root/switch/loader/gc.patch"
patch --batch --fuzz=0 -p1 < "$root/switch/loader/pages.patch"
patch --batch --fuzz=0 -p1 < "$root/switch/loader/cmdmem.patch"
patch --batch --fuzz=0 -p1 < "$root/switch/loader/zcull.patch"
patch --batch --fuzz=0 -p1 < "$root/switch/loader/passtimes.patch"
patch --batch --fuzz=0 -p1 < "$root/switch/loader/defaults.patch"
patch --batch --fuzz=0 -p1 < "$root/switch/loader/sampler.patch"
patch --batch --fuzz=0 -p1 < "$root/switch/loader/anim.patch"
patch --batch --fuzz=0 -p1 < "$root/switch/loader/shim_fast.patch"
patch --batch --fuzz=0 -p1 < "$root/switch/loader/config.patch"
patch --batch --fuzz=0 -p1 < "$root/switch/loader/apk_directory.patch"
patch --batch --fuzz=0 -p1 < "$root/switch/loader/vkdk_stats.patch"
