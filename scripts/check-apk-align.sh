#!/usr/bin/env bash
# check-apk-align.sh — fail when an arm64 native library in an APK is linked
# for 4 KB pages.
#
# Android 15 devices can run with 16 KB pages. Every native library loaded by
# the app (dlopen) and every executable the root helper runs must declare a
# matching maximum page size, otherwise the linker/kernel rejects it. The root
# helper is exec'd as root, so a 4 KB-aligned helper silently breaks TUN(ROOT)
# even though the app itself installs fine.
#
# Usage: scripts/check-apk-align.sh <apk>
set -euo pipefail

[ $# -eq 1 ] || { echo "usage: $0 <apk>" >&2; exit 2; }
APK=$1
[ -f "$APK" ] || { echo "check-apk-align: not found: $APK" >&2; exit 2; }

READELF=
if [ -n "${ANDROID_NDK:-}" ]; then
  READELF=$(find "$ANDROID_NDK/toolchains/llvm/prebuilt" -maxdepth 3 \
    -name llvm-readelf -type f 2>/dev/null | head -1 || true)
fi
[ -n "$READELF" ] || READELF=$(command -v readelf || true)
[ -n "$READELF" ] || {
  echo "check-apk-align: no readelf found (set ANDROID_NDK)" >&2
  exit 2
}

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
unzip -q "$APK" 'lib/arm64-v8a/*' -d "$TMP" || {
  echo "check-apk-align: no arm64 libraries in $APK" >&2
  exit 1
}

fail=0
found=0
for f in "$TMP"/lib/arm64-v8a/*.so; do
  [ -f "$f" ] || continue
  found=1
  min=0
  while read -r align; do
    [ -n "$align" ] || continue
    n=$((align))
    if [ "$min" -eq 0 ] || [ "$n" -lt "$min" ]; then min=$n; fi
  done < <("$READELF" -lW "$f" | awk '/^  LOAD/{print $NF}')
  name=${f#"$TMP/lib/arm64-v8a/"}
  if [ "$min" -lt 16384 ]; then
    echo "FAIL $name: minimum LOAD alignment $min < 16384 (16 KB)" >&2
    fail=1
  else
    echo "ok   $name: $min"
  fi
done

[ "$found" -eq 1 ] || {
  echo "check-apk-align: no .so files under lib/arm64-v8a in $APK" >&2
  exit 1
}
[ "$fail" -eq 0 ] || {
  echo "check-apk-align: $APK contains 4 KB-aligned native libraries" >&2
  exit 1
}
echo "check-apk-align: all arm64 libraries are 16 KB aligned"
