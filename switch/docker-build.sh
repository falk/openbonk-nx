#!/usr/bin/env bash
# Build openbonk-unity.nro and pack a local Steam copy of Megabonk for Switch.
# Usage (inside Docker): bash switch/docker-build.sh /path/to/Megabonk [base.apk]
set -euo pipefail

STEAM_DIR=${1:?Usage: bash switch/docker-build.sh /path/to/Megabonk [base.apk]}
BASE_APK=${2:-build/convert/OpenBonk-base.apk}
OUT_DIR="dist/openbonk-unity"

mkdir -p build/convert "$OUT_DIR"

echo "==> Building openbonk-unity.nro (Release)"
bash switch/loader/build.sh Release
cp build/unity-loader/Release/openbonk-unity.nro "$OUT_DIR/openbonk-unity.nro"

if [ ! -f "$BASE_APK" ]; then
  echo "==> Downloading base asset-free OpenBonk APK"
  curl -fL https://github.com/martin2844/OpenBonk/releases/download/v0.1.45-beta/OpenBonk.apk -o "$BASE_APK"
fi

if [ ! -f build/convert/json.jar ]; then
  echo "==> Downloading org.json helper JAR"
  curl -fL https://repo.maven.apache.org/maven2/org/json/json/20180813/json-20180813.jar -o build/convert/json.jar
fi

echo "==> Creating private Steam data ZIP"
rm -f build/convert/Megabonk-Steam.zip build/convert/main.obb "$OUT_DIR/OpenBonk.apk"
python3 tools/create-launcher-steam-zip.py "$STEAM_DIR" build/convert/Megabonk-Steam.zip

echo "==> Converting and packing Switch runtime archive"
python3 switch/loader/prepare.py "$BASE_APK" build/convert/Megabonk-Steam.zip build/convert/json.jar build/convert/main.obb
python3 switch/loader/pack.py "$BASE_APK" build/convert/main.obb "$OUT_DIR/OpenBonk.apk"

echo "==> Done! Copy $OUT_DIR/ to sdmc:/switch/openbonk-unity/ on your Switch."
