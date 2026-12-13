#!/usr/bin/env bash
# Host regression for RootUidResolver's /proc/net parser.
#
# RootUidProc.kt is part of the upstream patch stack, so this runs after
# scripts/build.sh (CI) or with BETTBOX_SRC pointing at a patched checkout.
# It compiles the real parser with kotlinc and checks tuple matching,
# TIME_WAIT filtering and the UDP wildcard fallback. No device or root needed.
set -euo pipefail

REPO_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
TEST_SRC=$REPO_DIR/scripts/tests/RootUidProcTest.kt
PARSER_REL=android/app/src/main/kotlin/com/appshub/bettbox/plugins/RootUidProc.kt

if ! command -v kotlinc >/dev/null 2>&1; then
  echo "test-root-uid: kotlinc not found; skipping parser regression" >&2
  exit 0
fi

SRC=${BETTBOX_SRC:-}
if [ -z "$SRC" ]; then
  for candidate in "$REPO_DIR"/work/Bettbox-* "$REPO_DIR"/work/*/Bettbox-*; do
    if [ -f "$candidate/$PARSER_REL" ]; then
      SRC=$candidate
      break
    fi
  done
fi
if [ -z "$SRC" ] || [ ! -f "$SRC/$PARSER_REL" ]; then
  echo "test-root-uid: patched source tree not found (run scripts/build.sh or set BETTBOX_SRC)" >&2
  exit 1
fi

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

kotlinc -include-runtime -d "$TMP/root-uid-test.jar" \
  "$SRC/$PARSER_REL" "$TEST_SRC"
java -jar "$TMP/root-uid-test.jar"
