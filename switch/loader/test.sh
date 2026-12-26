#!/usr/bin/env bash
# Linux checks, independent of the Unity Editor and game files.
set -euo pipefail
cd "$(dirname "$0")"
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
bash prepare.sh "$tmp/loader"
for mode in Release Debug Profile; do
    flags=$(make --no-print-directory -C "$tmp/loader" MODE="$mode" \
        --eval='print-flags: ; @echo $(CFLAGS)' print-flags)
    expected=on
    if [[ $mode == Release ]]; then expected=off; fi
    actual=off
    if [[ " $flags " == *' -DSD_LOG '* ]]; then actual=on; fi
    if [[ $actual != "$expected" ]]; then
        echo "Unexpected SD logging setting for $mode" >&2
        exit 1
    fi
done
python3 -B test_apk_directory.py "$tmp/loader/source" "$tmp"
python3 -B -m unittest discover
bash test_crowd.sh
for name in dispatch particles particle_fields visibility wake stock_quads wall; do
    cc -O2 -I"$tmp/loader/source" "test_$name.c" -pthread -lm -o "$tmp/$name"
    timeout 90 "$tmp/$name"
done
cc -O2 -DSD_LOG -DWALL_COMPARE test_wall.c -lm -o "$tmp/wall_compare"
"$tmp/wall_compare"
c++ -std=c++20 -O2 -I"$DEVKITPRO/libnx/include" test_bindings.cpp -o "$tmp/bindings"
"$tmp/bindings"
bash test_vkdk_stats.sh "$tmp/loader"
