#!/usr/bin/env bash
# Host regression for batched iptables / ip rule installation.
#
# Compiles the real helper source against stub `ip`, `iptables` and
# `iptables-restore` programs. With 24 access ranges the pre-batch code
# spawned roughly 170 processes; this checks that per-range rules go into
# one restore/batch file instead, and that the direct calls stay bounded.
#
# No root, device or network is needed.
set -euo pipefail

REPO_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
CC=${CC:-cc}
BINARY=$(mktemp "${TMPDIR:-/tmp}/bettbox-rule-batch.XXXXXX")
trap 'rm -f "$BINARY"' EXIT

if ! command -v "$CC" >/dev/null 2>&1; then
  echo "test-rule-batching: $CC is required" >&2
  exit 1
fi

"$CC" -O2 -Wall -Wextra -DIP_PATH='"ip"' -o "$BINARY" \
  "$REPO_DIR/helper/tests/rule-batch-test.c"
"$BINARY"
