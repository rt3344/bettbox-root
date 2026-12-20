#!/usr/bin/env bash
# check-apk-align.sh — fail when a 64-bit native library in an APK is linked
# for 4 KB pages.
#
# Android 15 devices can run with 16 KB pages. Every 64-bit native library
# loaded by the app (dlopen) and every executable the root helper runs must
# declare a matching maximum page size, otherwise the linker/kernel rejects
# it. The root helper is exec'd as root, so a 4 KB-aligned helper silently
# breaks TUN(ROOT) even though the app itself installs fine. 32-bit
# armeabi-v7a libraries only run on 4 KB-page devices and are not checked.
#
# Usage: scripts/check-apk-align.sh <apk>
set -euo pipefail

[ $# -eq 1 ] || { echo "usage: $0 <apk>" >&2; exit 2; }
APK=$1
[ -f "$APK" ] || { echo "check-apk-align: not found: $APK" >&2; exit 2; }

READELF=
if [ -n "${ANDROID_NDK:-}" ]; then
  READELF=$(find "$ANDROID_NDK/toolchains/llvm/prebuilt" -maxdepth 3 \
    \( -type f -o -type l \) -name llvm-readelf 2>/dev/null | head -1 || true)
fi
[ -n "$READELF" ] || READELF=$(command -v readelf || true)
[ -n "$READELF" ] || {
  echo "check-apk-align: no readelf found (set ANDROID_NDK)" >&2
  exit 2
}

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

PRESENT=$(unzip -Z1 "$APK" 'lib/*/*.so' 2>/dev/null \
  | sed -n 's#^lib/\([^/]*\)/.*#\1#p' | sort -u || true)

fail=0
checked=0
for abi in arm64-v8a x86_64; do
  printf '%s\n' "$PRESENT" | grep -qx "$abi" || continue
  checked=$((checked + 1))
  unzip -q "$APK" "lib/$abi/*" -d "$TMP" || {
    echo "check-apk-align: cannot extract lib/$abi from $APK" >&2
    exit 1
  }
  for f in "$TMP/lib/$abi/"*.so; do
    [ -f "$f" ] || continue
    min=0
    while read -r align; do
      [ -n "$align" ] || continue
      n=$((align))
      if [ "$min" -eq 0 ] || [ "$n" -lt "$min" ]; then min=$n; fi
    done < <("$READELF" -lW "$f" | awk '/^  LOAD/{print $NF}')
    name=${f#"$TMP/lib/$abi/"}
    if [ "$min" -lt 16384 ]; then
      echo "FAIL $abi/$name: minimum LOAD alignment $min < 16384 (16 KB)" >&2
      fail=1
    else
      echo "ok   $abi/$name: $min"
    fi
  done
done

if [ "$checked" -eq 0 ]; then
  echo "check-apk-align: no 64-bit libraries (arm64-v8a/x86_64) in $APK; nothing to check"
  exit 0
fi
[ "$fail" -eq 0 ] || {
  echo "check-apk-align: $APK contains 4 KB-aligned 64-bit native libraries" >&2
  exit 1
}
echo "check-apk-align: all 64-bit libraries are 16 KB aligned"
