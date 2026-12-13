#!/usr/bin/env bash
# Host regression for ROOT capture fallback order, effective-backend tracking
# and live access-control reload gating.
#
# Compiles the real RootCapturePolicy.kt against a patched checkout
# (BETTBOX_SRC, work/Bettbox-*, or the CI build tree). No device, root or
# network is needed.
set -euo pipefail

REPO_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
POLICY_REL=android/app/src/main/kotlin/com/appshub/bettbox/plugins/RootCapturePolicy.kt
KOTLIN_TEST=$REPO_DIR/scripts/tests/RootCapturePolicyTest.kt
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

if ! command -v kotlinc >/dev/null 2>&1; then
  echo "test-root-capture-policy: kotlinc not found; skipping" >&2
  exit 0
fi

SRC=${BETTBOX_SRC:-}
if [ -z "$SRC" ]; then
  for candidate in "$REPO_DIR"/work/Bettbox-* "$REPO_DIR"/work/*/Bettbox-*; do
    if [ -f "$candidate/$POLICY_REL" ]; then
      SRC=$candidate
      break
    fi
  done
fi
if [ -z "$SRC" ] || [ ! -f "$SRC/$POLICY_REL" ]; then
  echo "test-root-capture-policy: patched source tree not found (run scripts/build.sh or set BETTBOX_SRC)" >&2
  exit 1
fi

kotlinc -include-runtime -d "$TMP/policy-test.jar" \
  "$SRC/$POLICY_REL" "$KOTLIN_TEST"
java -jar "$TMP/policy-test.jar"
