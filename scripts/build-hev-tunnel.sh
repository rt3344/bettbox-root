#!/usr/bin/env bash
# Rebuild the patched hev-socks5-tunnel helper shipped in
# vendor/<abi>/libhev-socks5-tunnel-cli.so (arm64-v8a, armeabi-v7a, x86_64).
#
# The helper is a patched upstream tree, not a fork: clone heiher's repo at
# the pinned release tag, apply vendor/patches/hev-socks5-tunnel-uid-auth.patch,
# then build the standalone executable with the pinned NDK. Upstream is MIT
# licensed; see vendor/NOTICE.md.
#
# The build is reproducible: a fresh clone produces a binary that is
# byte-identical to the vendored one after removing the 20-byte GNU
# build-id note (the note varies with the build directory). The script
# verifies that normalized hash and, by default, leaves the vendored
# binary untouched so it keeps matching the shipped APK.
#
# Usage:
#   scripts/build-hev-tunnel.sh            # build in a temp tree, verify only
#   scripts/build-hev-tunnel.sh --prepare  # prepare the patched tree in WORK, no build
#   scripts/build-hev-tunnel.sh --install  # rebuild in WORK and replace vendor/
#   scripts/build-hev-tunnel.sh --force    # with --install: replace on mismatch
#
# Environment:
#   HEV_NDK       NDK root (default /usr/local/lib/android/sdk/ndk/30.0.16248370);
#                 must stay 30.0.16248370 for the vendored hashes to reproduce
#   HEV_ABI       ABI to build: arm64-v8a (default), armeabi-v7a, x86_64
#   WORK          scratch root (default <repo>/work)
set -euo pipefail

REPO_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
WORK=${WORK:-$REPO_DIR/work}
NDK=${HEV_NDK:-/usr/local/lib/android/sdk/ndk/30.0.16248370}
HEV_URL=https://github.com/heiher/hev-socks5-tunnel.git
HEV_COMMIT=74a76b9eca60f34b72f333f8664d353a0c9adf20
CORE_COMMIT=d9c3901151692cd890f4a441f84d7c9cdb84540a
TASK_COMMIT=9d9ecaeda89b063111def23cce37c4737a5c177d
LWIP_COMMIT=8115cd6150ab32500db3d4d8bd8ad7ec6648534c
YAML_COMMIT=0c82efd10dc67b9e7f159d2c7f5d1dc3c1b5bc11
NDK_VERSION=30.0.16248370
API=26
ABI=${HEV_ABI:-arm64-v8a}

PATCH=$REPO_DIR/vendor/patches/hev-socks5-tunnel-uid-auth.patch

die() { echo "build-hev-tunnel: $*" >&2; exit 1; }

# sha256 of each vendored binary with .note.gnu.build-id removed.
# root.24: TUN2SOCKS UID/token attribution.
# root.101: build every Android ABI shipped by the root line.
case "$ABI" in
  arm64-v8a)
    EXPECTED_NORMALIZED=caec8c60143bd9947549a26c14a4fb472aa34c4f571b2757c44b8f46d6a5df7f
    ;;
  armeabi-v7a)
    EXPECTED_NORMALIZED=d2134c19e38272e06ca6cdc2f9adbfc862b97dd3186baaa563a89329bb14e890
    ;;
  x86_64)
    EXPECTED_NORMALIZED=587c3e4ed4735ab1f51d6ea149add90756a421d1d2f99f08e9bcaeff9de4876a
    ;;
  *)
    die "unsupported ABI: $ABI (want arm64-v8a, armeabi-v7a, or x86_64)"
    ;;
esac
VENDORED=$REPO_DIR/vendor/$ABI/libhev-socks5-tunnel-cli.so

MODE=verify
for arg in "$@"; do
  case "$arg" in
    --verify) MODE=verify ;;
    --prepare) MODE=prepare ;;
    --install) MODE=install ;;
    --force) MODE=force ;;
    -h|--help) sed -n '2,30p' "$0"; exit 0 ;;
    *) die "unknown argument: $arg" ;;
  esac
done

[ -f "$PATCH" ] || die "missing $PATCH"
if [ "$MODE" != prepare ]; then
  [ -x "$NDK/ndk-build" ] || die "ndk-build not found under $NDK (need NDK $NDK_VERSION)"
  NDK_BUILD=$NDK/ndk-build
  NDK_REV=$(sed -n 's/^Pkg.Revision *= *//p' "$NDK/source.properties" 2>/dev/null | head -1)
  [ "$NDK_REV" = "$NDK_VERSION" ] \
    || die "$NDK is NDK ${NDK_REV:-unknown}, need $NDK_VERSION (set HEV_NDK to override)"
  # llvm-strip removes the symbol table, llvm-objcopy drops the build-id note
  # for the normalized hash.
  STRIP=$(find "$NDK/toolchains/llvm/prebuilt" -maxdepth 4 \( -type f -o -type l \) -name llvm-strip 2>/dev/null | head -1)
  OBJCOPY=$(find "$NDK/toolchains/llvm/prebuilt" -maxdepth 4 \( -type f -o -type l \) -name llvm-objcopy 2>/dev/null | head -1)
  [ -n "$STRIP" ] || die "llvm-strip not found under $NDK"
  [ -n "$OBJCOPY" ] || die "llvm-objcopy not found under $NDK"
fi

if [ "$MODE" = verify ]; then
  TMPROOT=$(mktemp -d "${TMPDIR:-/tmp}/hev-tunnel-verify.XXXXXX")
  trap 'rm -rf "$TMPROOT"' EXIT
  TREE=$TMPROOT/hev-socks5-tunnel
else
  TREE=$WORK/hev-socks5-tunnel
  mkdir -p "$WORK"
fi

echo "== source =="
if [ -d "$TREE/.git" ]; then
  git -C "$TREE" fetch -q origin
else
  [ -e "$TREE" ] && die "$TREE exists but is not a git checkout"
  git clone -q "$HEV_URL" "$TREE"
fi
git -C "$TREE" checkout -q -f "$HEV_COMMIT"
git -C "$TREE" reset -q --hard "$HEV_COMMIT"
git -C "$TREE" clean -q -fdx
git -C "$TREE" submodule -q sync
git -C "$TREE" submodule -q update --init --recursive -f
git -C "$TREE" submodule -q foreach --recursive 'git reset -q --hard && git clean -q -fd'

[ "$(git -C "$TREE" rev-parse HEAD)" = "$HEV_COMMIT" ] || die "parent commit mismatch"
[ "$(git -C "$TREE/src/core" rev-parse HEAD)" = "$CORE_COMMIT" ] || die "src/core commit mismatch"
[ "$(git -C "$TREE/third-part/hev-task-system" rev-parse HEAD)" = "$TASK_COMMIT" ] || die "hev-task-system commit mismatch"
[ "$(git -C "$TREE/third-part/lwip" rev-parse HEAD)" = "$LWIP_COMMIT" ] || die "lwip commit mismatch"
[ "$(git -C "$TREE/third-part/yaml" rev-parse HEAD)" = "$YAML_COMMIT" ] || die "yaml commit mismatch"
echo "hev $HEV_COMMIT, core $CORE_COMMIT"

echo "== patch =="
git -C "$TREE" apply --check "$PATCH"
git -C "$TREE" apply "$PATCH"

if [ "$MODE" = prepare ]; then
  echo "prepared $TREE"
  exit 0
fi

echo "== build (NDK $NDK_VERSION, API $API, $ABI) =="
(cd "$TREE" && "$NDK_BUILD" clean >/dev/null 2>&1 || true)
(cd "$TREE" && "$NDK_BUILD" \
  APP_ABI="$ABI" APP_PLATFORM="android-$API" \
  NDK_PROJECT_PATH=. APP_BUILD_SCRIPT=./Android.mk \
  NDK_APPLICATION_MK=./Application.mk hev-socks5-tunnel-bin -j"$(nproc)" >/dev/null)

BUILT=$TREE/obj/local/$ABI/hev-socks5-tunnel-bin
[ -f "$BUILT" ] || die "build produced no $BUILT"

echo "== verify =="
"$STRIP" "$BUILT"
strings "$BUILT" | grep 'uid-token-file' >/dev/null || die "built binary lacks uid-token-file"
strings "$BUILT" | grep 'uid:%u:%s' >/dev/null || die "built binary lacks uid:%u:%s"

norm_hash() {
  local tmp
  tmp=$(mktemp "${TMPDIR:-/tmp}/hev-tunnel-norm.XXXXXX")
  cp "$1" "$tmp"
  "$OBJCOPY" --remove-section .note.gnu.build-id "$tmp"
  sha256sum "$tmp" | cut -d' ' -f1
  rm -f "$tmp"
}

NORM=$(norm_hash "$BUILT")
echo "built sha256:      $(sha256sum "$BUILT" | cut -d' ' -f1)"
echo "normalized sha256: $NORM"
echo "expected:          $EXPECTED_NORMALIZED"

if [ "$NORM" != "$EXPECTED_NORMALIZED" ]; then
  if [ "$MODE" = force ]; then
    echo "--force: replacing vendored binary despite mismatch" >&2
  else
    die "normalized hash mismatch; refusing to replace $VENDORED (use --force to override)"
  fi
fi

if [ "$MODE" = verify ]; then
  [ "$NORM" = "$EXPECTED_NORMALIZED" ] || die "verify failed"
  echo "verify: OK"
  exit 0
fi

install -m 755 "$BUILT" "$VENDORED"
echo "installed $VENDORED"
sha256sum "$VENDORED"
