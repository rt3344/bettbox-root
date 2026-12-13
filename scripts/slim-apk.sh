#!/usr/bin/env bash
# slim-apk.sh — turn the full arm64 release APK into the version that fits
# Telegram's 50 MB document limit.
#
# The Flutter build only ships libflutter.so for arm64-v8a, but several plugin
# dependencies bundle prebuilt libraries for armeabi-v7a and x86_64 too. They
# cannot run without an arm64 Flutter engine, so dropping them is safe and
# saves ~9 MB compressed. The APK is re-aligned (16 KB page size) and re-signed
# with the same key, so it still updates over previous root builds.
#
# Usage:
#   scripts/slim-apk.sh <full.apk> [out.apk]
#
# Environment (defaults match the debug key used by the root line):
#   ANDROID_HOME / ANDROID_SDK_ROOT   SDK location (build-tools discovery)
#   ANDROID_KEYSTORE_FILE             default ~/.config/.android/debug.keystore
#   ANDROID_KEYSTORE_PASSWORD         default "android"
#   ANDROID_KEY_ALIAS                 default "androiddebugkey"
#   ANDROID_KEY_PASSWORD              default "android"
set -euo pipefail

die() { echo "slim-apk: $*" >&2; exit 1; }

[ $# -ge 1 ] || die "usage: $0 <full.apk> [out.apk]"
IN=$1
[ -f "$IN" ] || die "input not found: $IN"
OUT=${2:-"${IN%.apk}-slim.apk"}
[ "$OUT" != "$IN" ] || die "output must differ from input"

SDK=${ANDROID_HOME:-${ANDROID_SDK_ROOT:-/usr/local/lib/android/sdk}}
BT=$(find "$SDK/build-tools" -mindepth 1 -maxdepth 1 -type d 2>/dev/null | sort -V | tail -1 || true)
[ -n "$BT" ] || die "no build-tools under $SDK/build-tools"
ZIPALIGN="$BT/zipalign"
APKSIGNER="$BT/apksigner"
AAPT2="$BT/aapt2"
for t in "$ZIPALIGN" "$APKSIGNER" "$AAPT2"; do [ -x "$t" ] || die "missing tool: $t"; done

KS=${ANDROID_KEYSTORE_FILE:-$HOME/.config/.android/debug.keystore}
[ -f "$KS" ] || die "keystore not found: $KS (set ANDROID_KEYSTORE_FILE)"

command -v unzip >/dev/null || die "unzip not installed"
command -v zip >/dev/null || die "zip not installed"

work=$(mktemp -d "${TMPDIR:-/tmp}/slim-apk.XXXXXX")
trap 'rm -rf "$work"' EXIT

# Refuse to strip anything unless the arm64 engine is present: that is what
# makes the other ABIs unusable rather than merely redundant.
# Note: grep without -q. With `pipefail`, -q lets grep exit at the first match
# and unzip dies from SIGPIPE, which would look like a missing library.
unzip -l "$IN" 'lib/arm64-v8a/libflutter.so' \
  | grep 'lib/arm64-v8a/libflutter.so' >/dev/null \
  || die "input has no lib/arm64-v8a/libflutter.so; refusing to strip other ABIs"

cp "$IN" "$work/stripped.apk"
zip -q -d "$work/stripped.apk" 'lib/armeabi-v7a/*' 'lib/x86/*' 'lib/x86_64/*' \
  || die "zip -d failed"

"$ZIPALIGN" -P 16 -f 4 "$work/stripped.apk" "$work/aligned.apk" \
  || die "zipalign failed"

"$APKSIGNER" sign \
  --ks "$KS" \
  --ks-pass "pass:${ANDROID_KEYSTORE_PASSWORD:-android}" \
  --ks-key-alias "${ANDROID_KEY_ALIAS:-androiddebugkey}" \
  --key-pass "pass:${ANDROID_KEY_PASSWORD:-${ANDROID_KEYSTORE_PASSWORD:-android}}" \
  --out "$work/signed.apk" "$work/aligned.apk" \
  || die "apksigner sign failed"

# Verify before publishing the file.
"$APKSIGNER" verify "$work/signed.apk" >/dev/null 2>&1 \
  || die "apksigner verify failed"
"$ZIPALIGN" -c -P 16 4 "$work/signed.apk" >/dev/null 2>&1 \
  || die "zipalign verification failed"

badging=$("$AAPT2" dump badging "$work/signed.apk" 2>/dev/null)
native=$(printf '%s\n' "$badging" | sed -n "s/^native-code: //p")
[ "$native" = "'arm64-v8a'" ] \
  || die "unexpected native-code after strip: ${native:-<none>}"

size=$(stat -c %s "$work/signed.apk")
limit=52428800
[ "$size" -le "$limit" ] \
  || die "signed APK is $size bytes, over the ${limit}-byte Telegram limit"

mkdir -p "$(dirname "$OUT")"
cp "$work/signed.apk" "$OUT"

echo "wrote $OUT ($size bytes)"
echo "native-code: $native"
"$APKSIGNER" verify --print-certs "$OUT" 2>/dev/null | sed -n 's/.*certificate SHA-256 digest: /cert sha256: /p'
sha256sum "$OUT"
