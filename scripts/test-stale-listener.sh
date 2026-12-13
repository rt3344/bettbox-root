#!/usr/bin/env bash
# Host regression for the stale TPROXY listener recovery.
#
# Compiles the real helper source against a child process whose argv[0] is
# the installed listener path. Verifies both cleanup paths: the pid-file
# marker check and the /proc sweep used when no pid file survived.
#
# No root, device or network is needed.
set -euo pipefail

REPO_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
CC=${CC:-cc}
BINARY=$(mktemp "${TMPDIR:-/tmp}/bettbox-stale-listener.XXXXXX")
trap 'rm -f "$BINARY"' EXIT

if ! command -v "$CC" >/dev/null 2>&1; then
  echo "test-stale-listener: $CC is required" >&2
  exit 1
fi

"$CC" -O2 -Wall -Wextra -o "$BINARY" \
  "$REPO_DIR/helper/tests/stale-listener-test.c"
"$BINARY"
