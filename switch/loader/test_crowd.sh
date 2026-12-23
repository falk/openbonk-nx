#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
flags=(-O2 -Wall -Werror -fno-math-errno -ffp-contract=off)
for target in host arm; do
  compiler=(clang "${flags[@]}")
  if [[ $target == arm ]];then
    compiler+=(--target=aarch64-linux-gnu -ffreestanding -DFREESTANDING_TEST)
  fi
  "${compiler[@]}" -DCROWD_SCALAR -Dcrowd_step=scalar_step -Dcrowd_sphere_query=scalar_sphere_query -c crowd_solver.c -o "$tmp/ref.o"
  compiler+=(crowd_solver.c test_crowd.c "$tmp/ref.o" -o "$tmp/test")
  if [[ $target == arm ]];then
    "${compiler[@]}" -static -nostdlib -fuse-ld=lld
    qemu-aarch64 "$tmp/test"
  else
    "${compiler[@]}" -lm
    "$tmp/test"
  fi
  echo "$target passed"
done
