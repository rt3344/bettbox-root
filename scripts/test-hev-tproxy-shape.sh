#!/usr/bin/env bash
# Host regression test: the vendored TPROXY helper must be executable.
#
# helper/root-tun.c starts the helper with execv(). When root.23 shipped the
# upstream shared-library build under libhev-socks5-tproxy-cli.so, execv()
# loaded the DSO, jumped to entry 0 and the child died with SIGILL; root-tun
# logs that as "child ... exited during startup (status 4)" and TPROXY never
# starts. Nothing in the app checks the ELF type at runtime, so this test
# guards the artifact itself: PIE with a nonzero entry and PT_INTERP.
#
# It also requires 16 KB LOAD alignment, because the helper is exec'd as root
# on Android 15+ devices that may run with 16 KB pages.
#
# Usage: scripts/test-hev-tproxy-shape.sh [path]
#   path defaults to vendor/arm64-v8a/libhev-socks5-tproxy-cli.so
set -euo pipefail

REPO_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
BIN=${1:-$REPO_DIR/vendor/arm64-v8a/libhev-socks5-tproxy-cli.so}

die() { echo "test-hev-tproxy-shape: $*" >&2; exit 1; }

[ -f "$BIN" ] || die "not found: $BIN"

READELF=
if [ -n "${ANDROID_NDK:-}" ]; then
  READELF=$(find "$ANDROID_NDK/toolchains/llvm/prebuilt" -maxdepth 3 \
    \( -type f -o -type l \) -name llvm-readelf 2>/dev/null | head -1 || true)
fi
[ -n "$READELF" ] || READELF=$(command -v readelf || true)
[ -n "$READELF" ] || die "no readelf found (set ANDROID_NDK)"

HDR=$("$READELF" -h "$BIN")
TYPE=$(printf '%s\n' "$HDR" | sed -n 's/^ *Type: *//p')
ENTRY=$(printf '%s\n' "$HDR" | sed -n 's/^ *Entry point address: *//p')

case "$TYPE" in
  DYN*) ;;
  *) die "$BIN is ELF type '$TYPE', want a PIE executable (DYN)" ;;
esac
case "$ENTRY" in
  ''|0|0x0) die "$BIN has no entry point; it is a shared library, not an executable" ;;
esac
"$READELF" -lW "$BIN" | grep 'INTERP' >/dev/null \
  || die "$BIN has no PT_INTERP; execv() cannot start it"

min=0
while read -r align; do
  [ -n "$align" ] || continue
  n=$((align))
  if [ "$min" -eq 0 ] || [ "$n" -lt "$min" ]; then min=$n; fi
done < <("$READELF" -lW "$BIN" | awk '/^  LOAD/{print $NF}')
[ "$min" -ge 16384 ] \
  || die "$BIN minimum LOAD alignment $min < 16384 (16 KB pages)"

strings "$BIN" | grep 'uid-token-file' >/dev/null \
  || die "$BIN lacks uid-token-file"
strings "$BIN" | grep 'uid:%d:%s' >/dev/null \
  || die "$BIN lacks uid:%d:%s"

echo "test-hev-tproxy-shape: OK (entry $ENTRY, min LOAD align $min)"
