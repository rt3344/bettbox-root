#!/usr/bin/env bash
# Host regression for the `ip neigh show` parser behind the tether client
# picker (TetherClients.kt). Compiles the real parser against a patched
# checkout, so run it after scripts/build.sh or set BETTBOX_SRC.
#
# No device, root or network is needed.
set -euo pipefail

REPO_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
CLIENTS_REL=android/app/src/main/kotlin/com/appshub/bettbox/plugins/TetherClients.kt
KOTLIN_TEST=$REPO_DIR/scripts/tests/TetherClientsTest.kt
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

if ! command -v kotlinc >/dev/null 2>&1; then
  echo "test-tether-clients: kotlinc not found; skipping parser regression" >&2
  exit 0
fi

SRC=${BETTBOX_SRC:-}
if [ -z "$SRC" ]; then
  for candidate in "$REPO_DIR"/work/Bettbox-* "$REPO_DIR"/work/*/Bettbox-*; do
    if [ -f "$candidate/$CLIENTS_REL" ]; then
      SRC=$candidate
      break
    fi
  done
fi
if [ -z "$SRC" ] || [ ! -f "$SRC/$CLIENTS_REL" ]; then
  echo "test-tether-clients: patched source tree not found (run scripts/build.sh or set BETTBOX_SRC)" >&2
  exit 1
fi

kotlinc -include-runtime -d "$TMP/tether-clients-test.jar" \
  "$SRC/$CLIENTS_REL" "$KOTLIN_TEST"
java -jar "$TMP/tether-clients-test.jar"
