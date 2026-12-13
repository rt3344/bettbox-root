#!/usr/bin/env bash
# Host regression for the rich foreground-service notification added in
# root.49 (upstream #743).
#
# The notification is built in Kotlin and reads a native traffic split, so a
# pure unit test cannot cover it. This gate inspects a built APK instead:
# the non-exported action receiver must be declared, both action broadcasts
# and the profile-switch action must survive R8, and libcore/libmeta must
# export the new JNI/native entry points.
#
# Usage:
#   scripts/test-notification.sh [apk]
#
# Without an argument the newest dist/Bettbox-*-arm64-v8a.apk is used.
set -euo pipefail

REPO_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
APK=${1:-}
if [[ -z "$APK" ]]; then
  APK=$(ls -t "$REPO_DIR"/dist/Bettbox-*-arm64-v8a.apk 2>/dev/null | head -1 || true)
fi
if [[ -z "$APK" || ! -f "$APK" ]]; then
  echo "test-notification: APK not found (build first or pass a path)" >&2
  exit 2
fi

ANDROID_HOME=${ANDROID_HOME:-${ANDROID_SDK_ROOT:-/usr/local/lib/android/sdk}}
AAPT2=$(ls "$ANDROID_HOME"/build-tools/*/aapt2 2>/dev/null | sort -V | tail -1 || true)
[[ -n "$AAPT2" ]] || { echo "test-notification: aapt2 not found" >&2; exit 2; }

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

unzip -q "$APK" 'AndroidManifest.xml' 'classes*.dex' \
  'lib/arm64-v8a/libcore.so' 'lib/arm64-v8a/libmeta.so' -d "$TMP"

"$AAPT2" dump xmltree --file AndroidManifest.xml "$APK" >"$TMP/manifest.txt"

FAIL=0
check() {
  local name=$1
  shift
  if "$@"; then
    echo "ok   $name"
  else
    echo "FAIL $name"
    FAIL=1
  fi
}

check 'notification receiver declared' \
  grep -q 'com.appshub.bettbox.receivers.NotificationActionReceiver' "$TMP/manifest.txt"
check 'notification receiver not exported' \
  bash -c "grep -A2 'NotificationActionReceiver' '$TMP/manifest.txt' | grep -q 'exported(0x01010010)=false'"

# Dex string pools are UTF-8; methods/classes are kept by the release build
# because the receiver is named in the manifest and the action strings are
# used by BaseServiceInterface.
cat "$TMP"/classes*.dex | strings >"$TMP/dex.txt"
check 'stop action string' \
  grep -q 'com.appshub.bettbox.notification.action.STOP' "$TMP/dex.txt"
check 'close-connections action string' \
  grep -q 'com.appshub.bettbox.notification.action.CLOSE_CONNECTIONS' "$TMP/dex.txt"
check 'profile switch action string' \
  grep -q 'switch-profile' "$TMP/dex.txt"
check 'notification helper kept' \
  grep -q 'NotificationActionReceiver' "$TMP/dex.txt"

check 'libmeta exports traffic split' \
  bash -c "nm -D --defined-only '$TMP/lib/arm64-v8a/libmeta.so' | grep -q 'getTrafficSplitPair$'"
check 'libmeta exports connection reset' \
  bash -c "nm -D --defined-only '$TMP/lib/arm64-v8a/libmeta.so' | grep -q 'closeCoreConnections$'"
check 'libcore exports JNI traffic split' \
  bash -c "nm -D --defined-only '$TMP/lib/arm64-v8a/libcore.so' | grep -q 'Java_com_appshub_bettbox_core_Core_fillTrafficSplit$'"
check 'libcore exports JNI connection reset' \
  bash -c "nm -D --defined-only '$TMP/lib/arm64-v8a/libcore.so' | grep -q 'Java_com_appshub_bettbox_core_Core_closeConnections$'"

if [[ $FAIL -ne 0 ]]; then
  echo "test-notification: FAILED ($APK)"
  exit 1
fi
echo "test-notification: all checks passed ($(basename "$APK"))"
