#!/usr/bin/env bash
# Build everything the Switch needs from your own Steam copy of Megabonk.
set -euo pipefail

usage() {
  cat <<'EOF'
Usage: switch/build.sh [--game DIR] [--unity [EDITOR]] [--work DIR] [--check]

  --game DIR       Megabonk's Steam folder (contains Megabonk_Data).
                   Default: look in your Steam libraries.
  --unity [EDITOR] Also compile this repo's Switch game code. Needs Unity
                   2023.2.22f1 with Android Build Support and an activated
                   licence. Default EDITOR: Unity Hub's usual folder.
  --work DIR       Large temporary files for --unity (about 12 GB, outside this
                   repo). Default: ../openbonk-nx-work
  --check          Check that everything needed is there, then stop.

Without --unity only Docker is needed. Result: dist/openbonk-unity/
EOF
}
die() { printf 'Error: %s\n' "$*" >&2; exit 1; }
step() { printf '\n==> %s\n' "$*"; }

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
version=2023.2.22f1
image=openbonk-nx-builder
game='' unity='' work="$(dirname "$root")/openbonk-nx-work" with_unity=0 check=0
while [ $# -gt 0 ]; do
  case "$1" in
    --game) game=${2:?--game needs a folder}; shift 2 ;;
    --work) work=${2:?--work needs a folder}; shift 2 ;;
    --unity)
      with_unity=1; shift
      if [ $# -gt 0 ] && [ "${1#--}" = "$1" ]; then unity=$1; shift; fi ;;
    --check) check=1; shift ;;
    -h|--help) usage; exit 0 ;;
    *) usage >&2; exit 2 ;;
  esac
done

find_game() {
  local steam library
  for steam in "$HOME/.local/share/Steam" "$HOME/.steam/steam" \
      "$HOME/.var/app/com.valvesoftware.Steam/.local/share/Steam"; do
    [ -f "$steam/steamapps/libraryfolders.vdf" ] || continue
    while IFS= read -r library; do
      if [ -d "$library/steamapps/common/Megabonk/Megabonk_Data" ]; then
        printf '%s\n' "$library/steamapps/common/Megabonk"
        return
      fi
    done < <(sed -n 's/^[[:space:]]*"path"[[:space:]]*"\(.*\)"$/\1/p' "$steam/steamapps/libraryfolders.vdf")
  done
}

[ -n "$game" ] || game=$(find_game)
[ -n "$game" ] || die 'Megabonk was not found in your Steam libraries; pass --game /path/to/Megabonk'
[ -d "$game" ] || die "no such folder: $game"
game=$(cd "$game" && pwd)
[ "$(basename "$game")" != Megabonk_Data ] || game=$(dirname "$game")
[ -f "$game/Megabonk_Data/globalgamemanagers.assets" ] ||
  die "$game does not contain Megabonk_Data/globalgamemanagers.assets"
command -v docker >/dev/null || die 'Docker is not installed'
docker info >/dev/null 2>&1 || die 'Docker is not running, or you may not use it (try: docker info)'
echo "Game:  $game"

if [ "$with_unity" = 1 ]; then
  [ "$(uname -s)-$(uname -m)" = Linux-x86_64 ] || die '--unity needs 64-bit x86 Linux'
  [ -n "$unity" ] || unity="$HOME/Unity/Hub/Editor/$version/Editor/Unity"
  [ ! -d "$unity" ] || unity="$unity/Editor/Unity"
  [ -x "$unity" ] || die "no Unity editor at $unity; install $version with Unity Hub or pass --unity /path/to/Editor/Unity"
  for tool in python3 curl tar xz; do
    command -v "$tool" >/dev/null || die "$tool is not installed"
  done
  missing=$(ldd "$unity" | sed -n 's/^[[:space:]]*\(.*\) => not found$/\1/p')
  [ -z "$missing" ] || die "Unity needs system libraries that are missing: $missing
  (libxml2.so.2 is libxml2-legacy on Arch; or point LD_LIBRARY_PATH at a copy)"
  found=$("$unity" -version 2>/dev/null | tail -n 1)
  [ "$found" = "$version" ] || die "Unity $version is required, but $unity is '$found'"
  ndk="$(dirname "$unity")/Data/PlaybackEngines/AndroidPlayer/NDK"
  [ -d "$ndk" ] || die "Unity's Android Build Support (with SDK & NDK Tools and OpenJDK) is missing; add it in Unity Hub"
  mkdir -p "$work"
  work=$(cd "$work" && pwd -P)
  case "$work/" in "$root"/*|"$game"/*) die '--work must be outside this repo and the game folder' ;; esac
  echo "Unity: $unity"
  echo "Work:  $work"
  free=$(df -Pk "$work" | awk 'NR == 2 { print int($4 / 1048576) }')
  [ "$free" -ge 15 ] || echo "Warning: only $free GB free in $work; the Unity build needs about 12 GB" >&2
  echo 'Checking the Unity licence...'
  rm -rf "$work/licence-check" "$work/licence-check.log"
  if ! "$unity" -batchmode -nographics -quit -createProject "$work/licence-check" \
      -logFile "$work/licence-check.log" >/dev/null 2>&1; then
    die "Unity did not start. If it is not activated yet, sign in to Unity Hub and add a licence
  (Settings > Licenses). Details: $work/licence-check.log"
  fi
  rm -rf "$work/licence-check" "$work/licence-check.log"
fi
if [ "$check" = 1 ]; then echo 'Everything needed is there.'; exit 0; fi

step 'Preparing the Docker image'
# The Dockerfile copies nothing, so do not send the repo to Docker.
docker build -t "$image" - < "$root/Dockerfile"
in_docker() {
  docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp \
    -v "$root:/workspace" -v "$game:/megabonk:ro" "$image" "$@"
}
dist="$root/dist/openbonk-unity"

if [ "$with_unity" = 0 ]; then
  in_docker bash switch/docker-build.sh /megabonk
else
  step 'Building openbonk-unity.nro'
  in_docker bash switch/loader/build.sh Release

  ripper="$work/assetripper/AssetRipper.GUI.Free"
  if [ ! -x "$ripper" ]; then
    step 'Downloading AssetRipper 2.0.0'
    curl -fL https://github.com/AssetRipper/AssetRipper/releases/download/2.0.0/AssetRipper_linux_x64.tar.xz \
      -o "$work/assetripper.tar.xz"
    echo "6f5d4352d36795b944243eb3ec790ec37dbca6d6756e52605bc8616e042d384e  $work/assetripper.tar.xz" |
      sha256sum -c - || die 'wrong checksum for AssetRipper'
    mkdir -p "$work/assetripper"
    tar -xJf "$work/assetripper.tar.xz" -C "$work/assetripper"
    rm "$work/assetripper.tar.xz"
    chmod +x "$ripper"
  fi

  step 'Building the Lua library'
  rm -rf "$work/lua"
  ANDROID_NDK_HOME="$ndk" OPENBONK_LUA_OUTPUT="$work/lua" bash "$root/native/lua/build.sh"

  # The export only depends on the game, so later builds reuse it.
  stamp=$(sha256sum "$game/Megabonk_Data/globalgamemanagers.assets" | cut -d ' ' -f 1)
  if [ "$(cat "$work/steam-export.done" 2>/dev/null)" != "$stamp" ]; then
    step 'Exporting a Unity project from your game'
    rm -rf "$work/steam-export" "$work/steam-export.assetripper.log" "$work/steam-export.done"
    python3 "$root/tools/export-steam-unity-project.py" --game "$game" --assetripper "$ripper" \
      --output "$work/steam-export"
    echo "$stamp" > "$work/steam-export.done"
  fi

  step 'Building the game with Unity (this is the long part)'
  rm -rf "$work/switch-build"
  OPENBONK_SWITCH=1 python3 "$root/tools/build-local-unity-apk.py" \
    --base-project "$work/steam-export/ExportedProject" --unity "$unity" \
    --lua-library "$work/lua/libmegabonk_lua.so" --output "$work/switch-build" \
    --application-id com.openbonk.nx

  step 'Packing'
  mkdir -p "$dist"
  rm -f "$dist/OpenBonk.apk"
  python3 "$root/switch/loader/pack.py" \
    "$work/switch-build/runtime/android/Megabonk-arm64-launcher-test.apk" "$dist/OpenBonk.apk"
  cp "$root/build/unity-loader/Release/openbonk-unity.nro" "$dist/"
  rm -rf "$work/switch-build"
fi

step "Done. Copy $dist to /switch/ on your SD card."
echo 'OpenBonk.apk contains your game files: keep it private.'
