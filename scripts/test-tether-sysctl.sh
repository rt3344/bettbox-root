#!/usr/bin/env bash
# Host regression for the tether route_localnet re-arm.
#
# Compiles helper/tests/tether-sysctl-test.c (which includes root-tun.c so the
# real /proc/net/dev scan and sysctl writer are visible) and runs it against a
# temporary tree. Reproduces the hotspot/USB link being deleted and re-created
# under the same name: the per-device sysctl is gone, so the next scan must
# write route_localnet again instead of trusting the old name.
set -euo pipefail

REPO_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

command -v cc >/dev/null || {
  echo "test-tether-sysctl: cc is required" >&2
  exit 1
}
cc -O0 -o "$TMP/tether-sysctl-test" \
  "$REPO_DIR/helper/tests/tether-sysctl-test.c" \
  2> "$TMP/cc.log" || {
  cat "$TMP/cc.log" >&2
  echo "test-tether-sysctl: compile failed" >&2
  exit 1
}

"$TMP/tether-sysctl-test" 2>/dev/null
