#!/usr/bin/env bash
# Build openbonk-unity.nro and pack a local Steam copy of Megabonk for Switch.
# switch/build.sh runs this in Docker. Usage: bash switch/docker-build.sh /path/to/Megabonk [base.apk]
set -euo pipefail

STEAM_DIR=${1:?Usage: bash switch/docker-build.sh /path/to/Megabonk [base.apk]}
BASE_APK=${2:-build/convert/OpenBonk-base.apk}
OUT_DIR="dist/openbonk-unity"
# Accept the game's Steam folder or the Megabonk_Data folder inside it.
if [ -d "$STEAM_DIR/Megabonk_Data" ]; then STEAM_DIR="$STEAM_DIR/Megabonk_Data"; fi

mkdir -p build/convert "$OUT_DIR"

# Keep a download only once it is complete and has the expected SHA-256.
fetch() {
  curl -fL "$1" -o "$2.part"
  if ! echo "$3  $2.part" | sha256sum -c -; then
    rm -f "$2.part"
    echo "Wrong checksum for $1" >&2
    exit 1
  fi
  mv "$2.part" "$2"
}

echo "==> Building openbonk-unity.nro (Release)"
bash switch/loader/build.sh Release
cp build/unity-loader/Release/openbonk-unity.nro "$OUT_DIR/openbonk-unity.nro"

if [ ! -f "$BASE_APK" ]; then
  echo "==> Downloading base asset-free OpenBonk APK"
  fetch https://github.com/martin2844/OpenBonk/releases/download/v0.1.45-beta/OpenBonk.apk "$BASE_APK" \
    5395fe7692e4f2b4e3cd7072b1dc557bf802af41835f5a5c4e35edbc9968a99a
fi

if [ ! -f build/convert/json.jar ]; then
  echo "==> Downloading org.json helper JAR"
  fetch https://repo.maven.apache.org/maven2/org/json/json/20180813/json-20180813.jar build/convert/json.jar \
    518080049ba83181914419d11a25d9bc9833a2d729b6a6e7469fa52851356da8
fi

echo "==> Creating private Steam data ZIP"
rm -f build/convert/Megabonk-Steam.zip build/convert/main.obb "$OUT_DIR/OpenBonk.apk"
python3 tools/create-launcher-steam-zip.py "$STEAM_DIR" build/convert/Megabonk-Steam.zip

echo "==> Converting and packing Switch runtime archive"
python3 switch/loader/prepare.py "$BASE_APK" build/convert/Megabonk-Steam.zip build/convert/json.jar build/convert/main.obb
python3 switch/loader/pack.py "$BASE_APK" build/convert/main.obb "$OUT_DIR/OpenBonk.apk"

echo "==> Done! Copy $OUT_DIR/ to sdmc:/switch/openbonk-unity/ on your Switch."
