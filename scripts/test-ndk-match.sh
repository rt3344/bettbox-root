#!/usr/bin/env bash
# Host regression tests for scripts/check-ndk-match.sh.
#
# The guard exists because root.32's helper was compiled by NDK 27 while the
# app used NDK 28.2; NDK 27 links for 4 KB pages and 16 KB-page devices reject
# such an executable. These tests build fake Gradle/NDK trees and assert the
# guard accepts the pinned NDK, rejects other NDKs, and honours its escape
# hatch and skip paths.
#
# Environment:
#   ANDROID_SDK_ROOT   used for the optional real-tree check (default
#                      /usr/local/lib/android/sdk); skipped when absent.
set -euo pipefail

REPO_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
GUARD=$REPO_DIR/scripts/check-ndk-match.sh
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

passed=0
failed=0

check() {
  local name=$1 rc=$2 want=$3
  if [ "$rc" -eq "$want" ]; then
    passed=$((passed + 1))
  else
    failed=$((failed + 1))
    echo "FAIL $name: exit=$rc want=$want" >&2
  fi
}

# expect <name> <want-rc> <grep-text> <file> <command...>
expect() {
  local name=$1 want=$2 text=$3 file=$4
  shift 4
  local rc=0
  "$@" >"$TMP/out" 2>"$TMP/err" || rc=$?
  check "$name (exit)" "$rc" "$want"
  if ! grep -q -- "$text" "$file"; then
    failed=$((failed + 1))
    echo "FAIL $name: '$text' not in $file" >&2
    sed 's/^/  /' "$file" >&2 || true
  else
    passed=$((passed + 1))
  fi
}

PINNED=28.2.13676358
OTHER=27.3.13750724

mk_ndk() { # mk_ndk <dir> <revision>
  mkdir -p "$1"
  printf 'Pkg.Desc = Android NDK\nPkg.Revision = %s\n' "$2" >"$1/source.properties"
}

mk_tree() { # mk_tree <dir> <ndkVersion-line>
  mkdir -p "$1/app"
  cat >"$1/app/build.gradle.kts" <<EOF
android {
    namespace = "com.appshub.bettbox.root"
    $2
}
EOF
}

# 1. Matching NDK.
mk_ndk "$TMP/ndk/$PINNED" "$PINNED"
mk_tree "$TMP/tree" "ndkVersion = \"$PINNED\""
expect "match" 0 "matches" "$TMP/out" \
  env ANDROID_NDK="$TMP/ndk/$PINNED" "$GUARD" "$TMP/tree"

# 2. The root.32 regression: ambient NDK 27 against a Gradle tree pinned to 28.2.
mk_ndk "$TMP/ndk/$OTHER" "$OTHER"
expect "mismatch" 2 "pins $PINNED" "$TMP/err" \
  env ANDROID_NDK="$TMP/ndk/$OTHER" "$GUARD" "$TMP/tree"
expect "mismatch explains page size" 2 "4 KB" "$TMP/err" \
  env ANDROID_NDK="$TMP/ndk/$OTHER" "$GUARD" "$TMP/tree"

# 3. Escape hatch.
expect "mismatch allowed" 0 "WARNING" "$TMP/err" \
  env ANDROID_NDK="$TMP/ndk/$OTHER" ALLOW_NDK_MISMATCH=1 "$GUARD" "$TMP/tree"
expect "escape hatch 0 still fails" 2 "pins $PINNED" "$TMP/err" \
  env ANDROID_NDK="$TMP/ndk/$OTHER" ALLOW_NDK_MISMATCH=0 "$GUARD" "$TMP/tree"

# 4. No ndkVersion pin: nothing to compare, the guard must not block.
mk_tree "$TMP/unpinned" "compileSdk = 36"
expect "unpinned skips" 0 "does not pin ndkVersion" "$TMP/out" \
  env ANDROID_NDK="$TMP/ndk/$OTHER" "$GUARD" "$TMP/unpinned"

# 5. NDK without source.properties falls back to the directory name.
mkdir -p "$TMP/plain/$PINNED"
expect "basename fallback" 0 "matches" "$TMP/out" \
  env ANDROID_NDK="$TMP/plain/$PINNED" "$GUARD" "$TMP/tree"

# 6. Missing Gradle file is a usage error, not a silent pass.
mkdir -p "$TMP/empty/app"
expect "missing gradle file" 1 "no app Gradle file" "$TMP/err" \
  env ANDROID_NDK="$TMP/ndk/$PINNED" "$GUARD" "$TMP/empty"

# 7. Missing ANDROID_NDK must fail (never default to whatever is on PATH).
rc=0
ANDROID_NDK= "$GUARD" "$TMP/tree" >"$TMP/out" 2>"$TMP/err" || rc=$?
check "missing ANDROID_NDK" "$rc" 1

# 8. Optional: the real pinned tree and the installed NDKs.
SDK=${ANDROID_SDK_ROOT:-/usr/local/lib/android/sdk}
REAL_TREE=$REPO_DIR/work/Bettbox-v1.20.4/android
if [ -d "$REAL_TREE" ] && [ -d "$SDK/ndk/$PINNED" ]; then
  expect "real tree accepts pinned NDK" 0 "matches" "$TMP/out" \
    env ANDROID_NDK="$SDK/ndk/$PINNED" "$GUARD" "$REAL_TREE"
  if [ -d "$SDK/ndk/$OTHER" ]; then
    expect "real tree rejects 27.3" 2 "pins $PINNED" "$TMP/err" \
      env ANDROID_NDK="$SDK/ndk/$OTHER" "$GUARD" "$REAL_TREE"
  fi
else
  echo "skip: real tree or NDK $PINNED not installed"
fi

echo "NdkMatchTest: $passed passed, $failed failed"
[ "$failed" -eq 0 ]
