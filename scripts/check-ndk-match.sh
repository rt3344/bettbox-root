#!/usr/bin/env bash
# check-ndk-match.sh — require ANDROID_NDK to be the NDK Gradle pins.
#
# The root helper (libbettbox-root-tunfd.so) is compiled by this script's
# caller with $ANDROID_NDK, while every other native library in the APK is
# built by Gradle with ndkVersion. If the two disagree, the helper is built by
# a different toolchain than the rest of the app. root.32 shipped exactly that:
# the ambient NDK was 27.3, which still links for 4 KB pages, so the helper was
# rejected by 16 KB-page devices and TUN(ROOT) fell back to TUN2SOCKS.
#
# Usage: scripts/check-ndk-match.sh <android-dir>   (e.g. <tree>/android)
#
# Environment:
#   ANDROID_NDK          required; the NDK the helper is compiled with
#   ALLOW_NDK_MISMATCH   set to 1 to warn instead of failing
#
# Exit codes: 0 match (or no ndkVersion to compare), 2 mismatch, 1 bad usage.
set -euo pipefail

[ $# -eq 1 ] || { echo "usage: $0 <android-dir>" >&2; exit 1; }
ANDROID_DIR=$1

GRADLE_FILE=
for candidate in "$ANDROID_DIR/app/build.gradle.kts" "$ANDROID_DIR/app/build.gradle"; do
  if [ -f "$candidate" ]; then
    GRADLE_FILE=$candidate
    break
  fi
done
[ -n "$GRADLE_FILE" ] || {
  echo "check-ndk-match: no app Gradle file under $ANDROID_DIR" >&2
  exit 1
}

EXPECTED=$(sed -n \
  's/.*ndkVersion[[:space:]]*=[[:space:]]*"\([^"]*\)".*/\1/p' \
  "$GRADLE_FILE" | head -1)
[ -n "$EXPECTED" ] || {
  echo "check-ndk-match: $GRADLE_FILE does not pin ndkVersion; skipping"
  exit 0
}

: "${ANDROID_NDK:?ANDROID_NDK is required}"

# Compare the NDK's own revision, not the directory name: a checkout may be
# symlinked or unpacked under a generic path.
ACTUAL=
if [ -f "$ANDROID_NDK/source.properties" ]; then
  ACTUAL=$(sed -n 's/^Pkg\.Revision[[:space:]]*=[[:space:]]*//p' \
    "$ANDROID_NDK/source.properties" | head -1 | tr -d '\r[:space:]')
fi
[ -n "$ACTUAL" ] || ACTUAL=$(basename "${ANDROID_NDK%/}")

if [ "$ACTUAL" = "$EXPECTED" ]; then
  echo "check-ndk-match: NDK $ACTUAL matches $GRADLE_FILE"
  exit 0
fi

{
  echo "check-ndk-match: ANDROID_NDK is NDK $ACTUAL but $GRADLE_FILE pins $EXPECTED."
  echo "  The root helper must be compiled by the same NDK as the rest of the"
  echo "  APK. NDK 27 links the helper for 4 KB pages and 16 KB-page devices"
  echo "  reject it (root.32 regression)."
  echo "  export ANDROID_NDK=\$ANDROID_SDK_ROOT/ndk/$EXPECTED"
  echo "  Set ALLOW_NDK_MISMATCH=1 to build anyway (check-apk-align.sh still runs)."
} >&2

if [ -n "${ALLOW_NDK_MISMATCH:-}" ] && [ "${ALLOW_NDK_MISMATCH}" != 0 ]; then
  echo "check-ndk-match: WARNING: continuing with mismatched NDK" >&2
  exit 0
fi
exit 2
