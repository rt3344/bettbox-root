#!/usr/bin/env bash
# slim-apk.sh — prepare the Telegram copy of the full arm64 release APK.
#
# root.34 (patch 0033) makes Gradle package only arm64-v8a, so a current full
# APK has no v7a/x86_64 libraries left to strip. The script still removes them
# when an older or differently configured build carries them (they cannot run
# without an arm64 Flutter engine, so dropping them is safe), then re-aligns
# (16 KB pages) and re-signs with the same key, so it still updates over
# previous root builds and stays under the Bot API 50 MiB limit. The result
# is then checked with the same release gate as the full APK
# (verify-apk.sh --slim), so a bad strip/resign cannot reach Telegram.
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

REPO_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)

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
# zip -d exits 12 when nothing matches ("Nothing to do!"), which is the normal
# case for a root.34+ build. Only invoke it when a foreign ABI is present; the
# native-code assertion below still rejects any leftover ABI.
if unzip -l "$IN" | awk '{print $4}' \
    | grep -E '^lib/(armeabi-v7a|x86|x86_64)/' >/dev/null; then
  zip -q -d "$work/stripped.apk" 'lib/armeabi-v7a/*' 'lib/x86/*' 'lib/x86_64/*' \
    || die "zip -d failed"
fi

"$ZIPALIGN" -P 16 -f 4 "$work/stripped.apk" "$work/aligned.apk" \
  || die "zipalign failed"

"$APKSIGNER" sign \
  --ks "$KS" \
  --ks-pass "pass:${ANDROID_KEYSTORE_PASSWORD:-android}" \
  --ks-key-alias "${ANDROID_KEY_ALIAS:-androiddebugkey}" \
  --key-pass "pass:${ANDROID_KEY_PASSWORD:-${ANDROID_KEYSTORE_PASSWORD:-android}}" \
  --out "$work/signed.apk" "$work/aligned.apk" \
  || die "apksigner sign failed"

# Run the same release checklist as build.sh on the re-signed file. The strip
# and re-sign steps must not be able to drop the root helper, break 16 KB ELF
# alignment or change the package identity without failing here.
ANDROID_BUILD_TOOLS=$BT \
  "$REPO_DIR/scripts/verify-apk.sh" --slim "$work/signed.apk" \
  || die "release checklist failed"

size=$(stat -c %s "$work/signed.apk")
mkdir -p "$(dirname "$OUT")"
cp "$work/signed.apk" "$OUT"

# Write the checksum next to the APK in the same shape as build.sh does for
# the full build (relative file name), so a re-run cannot leave a stale
# sidecar from the previous output.
out_dir=$(cd "$(dirname "$OUT")" && pwd)
out_name=$(basename "$OUT")
(cd "$out_dir" && sha256sum "$out_name" > "$out_name.sha256")

echo "wrote $OUT ($size bytes)"
"$APKSIGNER" verify --print-certs "$OUT" 2>/dev/null | sed -n 's/.*certificate SHA-256 digest: /cert sha256: /p'
cat "$OUT.sha256"
