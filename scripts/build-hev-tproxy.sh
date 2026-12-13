#!/usr/bin/env bash
# Rebuild the patched hev-socks5-tproxy helper shipped in
# vendor/arm64-v8a/libhev-socks5-tproxy-cli.so.
#
# The helper is a patched upstream tree, not a fork: clone heiher's repo at
# the pinned commit, apply vendor/patches/hev-tproxy-uid-auth.patch (parent
# tree) and vendor/patches/hev-tproxy-uid-auth-core.patch (src/core
# submodule), then build with the pinned NDK. Both patches are MIT, like
# upstream; see vendor/NOTICE.md.
#
# The build is reproducible: a fresh clone produces a binary that is
# byte-identical to the vendored one after removing the 20-byte GNU
# build-id note (the note varies with the build directory). The script
# verifies that normalized hash and, by default, leaves the vendored
# binary untouched so it keeps matching the shipped APK.
#
# Usage:
#   scripts/build-hev-tproxy.sh            # build in a temp tree, verify only
#   scripts/build-hev-tproxy.sh --prepare  # prepare the patched tree in WORK, no build
#   scripts/build-hev-tproxy.sh --install  # rebuild in WORK and replace vendor/
#   scripts/build-hev-tproxy.sh --force    # with --install: replace on mismatch
#
# Environment:
#   HEV_NDK       NDK r29 root (default /usr/local/lib/android/sdk/ndk/29.0.14206865);
#                 must stay 29.0.14206865 for the vendored hash to reproduce
#   WORK          scratch root (default <repo>/work)
set -euo pipefail

REPO_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
WORK=${WORK:-$REPO_DIR/work}
NDK=${HEV_NDK:-/usr/local/lib/android/sdk/ndk/29.0.14206865}
HEV_URL=https://github.com/heiher/hev-socks5-tproxy.git
HEV_COMMIT=6533b3dc216c0e751e7bad336834bb93de04a182
CORE_COMMIT=d9c3901151692cd890f4a441f84d7c9cdb84540a
TASK_COMMIT=9d9ecaeda89b063111def23cce37c4737a5c177d
YAML_COMMIT=0c82efd10dc67b9e7f159d2c7f5d1dc3c1b5bc11
NDK_VERSION=29.0.14206865
API=26
ABI=arm64-v8a
# sha256 of the vendored binary with .note.gnu.build-id removed.
# root.23: UDP wildcard/IPv4-mapped attribution fix.
EXPECTED_NORMALIZED=d92fe0e2a09fcb1a4d48d2563c0b368b0d93ded23194fea269d94d545eea4ddb

PATCH_PARENT=$REPO_DIR/vendor/patches/hev-tproxy-uid-auth.patch
PATCH_CORE=$REPO_DIR/vendor/patches/hev-tproxy-uid-auth-core.patch
VENDORED=$REPO_DIR/vendor/arm64-v8a/libhev-socks5-tproxy-cli.so

die() { echo "build-hev: $*" >&2; exit 1; }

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

[ -f "$PATCH_PARENT" ] || die "missing $PATCH_PARENT"
[ -f "$PATCH_CORE" ] || die "missing $PATCH_CORE"
if [ "$MODE" != prepare ]; then
  [ -x "$NDK/ndk-build" ] || die "ndk-build not found under $NDK (need NDK $NDK_VERSION)"
  NDK_BUILD=$NDK/ndk-build
  NDK_REV=$(sed -n 's/^Pkg.Revision *= *//p' "$NDK/source.properties" 2>/dev/null | head -1)
  [ "$NDK_REV" = "$NDK_VERSION" ] \
    || die "$NDK is NDK ${NDK_REV:-unknown}, need $NDK_VERSION (set HEV_NDK to override)"
  # llvm-objcopy is used to drop the build-id note for the normalized hash.
  OBJCOPY=$(find "$NDK/toolchains/llvm/prebuilt" -maxdepth 3 -name llvm-objcopy -type f 2>/dev/null | head -1)
  [ -n "$OBJCOPY" ] || die "llvm-objcopy not found under $NDK"
fi

if [ "$MODE" = verify ]; then
  TMPROOT=$(mktemp -d "${TMPDIR:-/tmp}/hev-verify.XXXXXX")
  trap 'rm -rf "$TMPROOT"' EXIT
  TREE=$TMPROOT/hev-tproxy
else
  TREE=$WORK/hev-tproxy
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
[ "$(git -C "$TREE/third-part/yaml" rev-parse HEAD)" = "$YAML_COMMIT" ] || die "yaml commit mismatch"
echo "hev $HEV_COMMIT, core $CORE_COMMIT"

echo "== patches =="
git -C "$TREE" apply --check "$PATCH_PARENT"
git -C "$TREE" apply "$PATCH_PARENT"
git -C "$TREE/src/core" apply --check "$PATCH_CORE"
git -C "$TREE/src/core" apply "$PATCH_CORE"

if [ "$MODE" = prepare ]; then
  echo "prepared $TREE"
  exit 0
fi

echo "== build (NDK $NDK_VERSION, API $API, $ABI) =="
(cd "$TREE" && "$NDK_BUILD" clean >/dev/null 2>&1 || true)
(cd "$TREE" && "$NDK_BUILD" \
  APP_ABI="$ABI" APP_PLATFORM="android-$API" \
  NDK_PROJECT_PATH=. APP_BUILD_SCRIPT=./Android.mk \
  NDK_APPLICATION_MK=./Application.mk -j"$(nproc)" >/dev/null)

BUILT=$TREE/libs/$ABI/libhev-socks5-tproxy.so
[ -f "$BUILT" ] || die "build produced no $BUILT"

echo "== verify =="
strings "$BUILT" | grep 'uid-token-file' >/dev/null || die "built binary lacks uid-token-file"
strings "$BUILT" | grep 'uid:%d:%s' >/dev/null || die "built binary lacks uid:%d:%s"

norm_hash() {
  local tmp
  tmp=$(mktemp "${TMPDIR:-/tmp}/hev-norm.XXXXXX")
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
