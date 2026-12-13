#!/usr/bin/env bash
# Host regression tests for the patched hev UID/token helpers.
#
# Prepares the pinned upstream tree with scripts/build-hev-tproxy.sh
# --prepare, then compiles vendor/tests/hev-uid-test.c against the patched
# src/hev-uid.c and runs it. No device or root is required: the UID lookup
# targets sockets owned by the current user.
#
# Environment:
#   WORK   scratch root (default <repo>/work)
#   CC     host C compiler (default cc)
set -euo pipefail

REPO_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
WORK=${WORK:-$REPO_DIR/work}
CC=${CC:-cc}
TREE=$WORK/hev-tproxy

bash "$REPO_DIR/scripts/build-hev-tproxy.sh" --prepare

# The upstream netlink macro compares an unsigned message length with the
# remaining int length; clang reports that under -Wsign-compare. Compile the
# helper with that warning silenced (gcc does not emit it), but keep the test
# source itself under -Werror so new test code stays warning-clean.
HELPER_OBJ=$WORK/hev-uid.o
OUT=$WORK/hev-uid-test
"$CC" -O1 -Wall -Wextra -Wno-sign-compare -I"$TREE/src" \
  -c "$TREE/src/hev-uid.c" -o "$HELPER_OBJ"
"$CC" -O1 -Wall -Wextra -Werror -I"$TREE/src" \
  "$REPO_DIR/vendor/tests/hev-uid-test.c" "$HELPER_OBJ" -o "$OUT"
"$OUT"
