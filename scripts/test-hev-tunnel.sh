#!/usr/bin/env bash
# Host regression tests for the patched hev-socks5-tunnel UID helpers.
#
# Prepares the pinned upstream tree with scripts/build-hev-tunnel.sh
# --prepare, then compiles the pure helpers against their host tests:
#
#   - vendor/tests/hev-uid-test.c: NETLINK_SOCK_DIAG UID lookups and token
#     file parsing (shared with the hev-socks5-tproxy helper).
#   - vendor/tests/hev-tunnel-auth-test.c: formatting of the
#     "uid:<n>:<token>" SOCKS5 username and token password.
#
# No device or root is required: the UID lookup targets sockets owned by the
# current user.
#
# Environment:
#   WORK   scratch root (default <repo>/work)
#   CC     host C compiler (default cc)
set -euo pipefail

REPO_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
WORK=${WORK:-$REPO_DIR/work}
CC=${CC:-cc}
TREE=$WORK/hev-socks5-tunnel

bash "$REPO_DIR/scripts/build-hev-tunnel.sh" --prepare

# The upstream netlink macro compares an unsigned message length with the
# remaining int length; clang reports that under -Wsign-compare. Compile the
# helper with that warning silenced (gcc does not emit it), but keep the test
# sources themselves under -Werror so new test code stays warning-clean.
HELPER_OBJ=$WORK/hev-tunnel-uid.o
AUTH_OBJ=$WORK/hev-tunnel-uid-auth.o
UID_OUT=$WORK/hev-uid-test
AUTH_OUT=$WORK/hev-tunnel-auth-test

"$CC" -O1 -Wall -Wextra -Wno-sign-compare -I"$TREE/src" \
  -c "$TREE/src/hev-uid.c" -o "$HELPER_OBJ"
"$CC" -O1 -Wall -Wextra -Werror -I"$TREE/src" \
  "$REPO_DIR/vendor/tests/hev-uid-test.c" "$HELPER_OBJ" -o "$UID_OUT"
"$UID_OUT"

"$CC" -O1 -Wall -Wextra -Werror -I"$TREE/src" \
  -c "$TREE/src/hev-uid-auth.c" -o "$AUTH_OBJ"
"$CC" -O1 -Wall -Wextra -Werror -I"$TREE/src" \
  "$REPO_DIR/vendor/tests/hev-tunnel-auth-test.c" "$AUTH_OBJ" -o "$AUTH_OUT"
"$AUTH_OUT"
