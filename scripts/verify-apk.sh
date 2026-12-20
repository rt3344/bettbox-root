#!/usr/bin/env bash
# verify-apk.sh — release gate for a built Bettbox ROOT APK.
#
# Every release is checked before it is published: package identity, exact ABI
# set, v2 signature, 16 KB zip alignment, 16 KB ELF alignment for 64-bit ABIs
# and the presence of the Flutter/core libraries and root helpers for every
# packaged ABI. This script makes that checklist executable so a packaging
# regression fails here instead of on a device.
#
# Usage:
#   scripts/verify-apk.sh [--slim] [--abis CSV] [--max-bytes N] <apk>
#
#   --slim         Telegram slim build: additionally require the size cap and
#                  only the arm64-v8a ABI.
#   --abis CSV     expected native-code ABIs (default: arm64-v8a), e.g.
#                  arm64-v8a,armeabi-v7a,x86_64 for the universal APK.
#   --max-bytes N  hard size limit in bytes (--slim implies 52428800, the
#                  Telegram Bot API 50 MiB upload cap).
#
# Environment:
#   ANDROID_BUILD_TOOLS  build-tools directory (default: newest under
#                        $ANDROID_SDK_ROOT/build-tools)
#   ANDROID_NDK          passed through to check-apk-align.sh for llvm-readelf
#
# Exit codes: 0 pass, 1 check failed, 2 usage/tooling problem.
set -euo pipefail

REPO_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
PACKAGE=com.appshub.bettbox.root
TELEGRAM_MAX=52428800

MAX_BYTES=
SLIM=0
EXPECTED_ABIS=arm64-v8a
APK=
while [ $# -gt 0 ]; do
  case "$1" in
    --slim) SLIM=1; shift ;;
    --abis) EXPECTED_ABIS=${2:?--abis needs a value}; shift 2 ;;
    --max-bytes) MAX_BYTES=${2:?--max-bytes needs a value}; shift 2 ;;
    -h|--help) sed -n '2,/^$/p' "$0"; exit 0 ;;
    --*) echo "unknown option: $1" >&2; exit 2 ;;
    *) APK=$1; shift ;;
  esac
done
[ -n "$APK" ] || { echo "usage: $0 [--slim] [--abis CSV] [--max-bytes N] <apk>" >&2; exit 2; }
[ -f "$APK" ] || { echo "verify-apk: not found: $APK" >&2; exit 2; }
if [ "$SLIM" -eq 1 ] && [ -z "$MAX_BYTES" ]; then
  MAX_BYTES=$TELEGRAM_MAX
fi

expected_sorted=$(printf '%s\n' "$EXPECTED_ABIS" | tr ',' '\n' | sed '/^$/d' | sort -u \
  | tr '\n' ',' | sed 's/,$//')
[ -n "$expected_sorted" ] || { echo "verify-apk: empty --abis" >&2; exit 2; }
for abi in ${expected_sorted//,/ }; do
  case "$abi" in
    arm64-v8a|armeabi-v7a|x86_64) ;;
    *) echo "verify-apk: unsupported ABI '$abi'" >&2; exit 2 ;;
  esac
done
if [ "$SLIM" -eq 1 ] && [ "$expected_sorted" != arm64-v8a ]; then
  echo "verify-apk: --slim only supports arm64-v8a" >&2
  exit 2
fi

SDK=${ANDROID_SDK_ROOT:-${ANDROID_HOME:-/usr/local/lib/android/sdk}}
BT=${ANDROID_BUILD_TOOLS:-}
if [ -z "$BT" ]; then
  BT=$(find "$SDK/build-tools" -mindepth 1 -maxdepth 1 -type d 2>/dev/null \
    | sort -V | tail -1)
fi
AAPT2=$BT/aapt2
APKSIGNER=$BT/apksigner
ZIPALIGN=$BT/zipalign
for tool in "$AAPT2" "$APKSIGNER" "$ZIPALIGN"; do
  [ -x "$tool" ] || { echo "verify-apk: missing $tool (set ANDROID_BUILD_TOOLS)" >&2; exit 2; }
done

# readelf proves that the exec'd helpers are PIE executables. Android
# rejects exec() of a shared library at runtime (entry 0 -> SIGILL), so a
# DSO-shaped helper must fail here instead of on a device.
READELF=
if [ -n "${ANDROID_NDK:-}" ]; then
  READELF=$(find "$ANDROID_NDK/toolchains/llvm/prebuilt" -maxdepth 3 \
    \( -type f -o -type l \) -name llvm-readelf 2>/dev/null | head -1 || true)
fi
[ -n "$READELF" ] || READELF=$(command -v readelf || true)
[ -n "$READELF" ] || { echo "verify-apk: no readelf found (set ANDROID_NDK)" >&2; exit 2; }

fail=0
ok() { printf 'ok   %s\n' "$*"; }
bad() { printf 'FAIL %s\n' "$*" >&2; fail=1; }

SIZE=$(stat -c %s "$APK")
echo "apk  $APK"
echo "size $SIZE bytes"

# Identity and ABI set.
BADGING=$("$AAPT2" dump badging "$APK")
name=$(printf '%s\n' "$BADGING" | sed -n "s/^package: name='\([^']*\)'.*/\1/p")
code=$(printf '%s\n' "$BADGING" | sed -n "s/^package: .*versionCode='\([^']*\)'.*/\1/p")
ver=$(printf '%s\n' "$BADGING" | sed -n "s/^package: .*versionName='\([^']*\)'.*/\1/p")
abis=$(printf '%s\n' "$BADGING" | sed -n "s/^native-code: \(.*\)/\1/p")
actual_sorted=$(printf '%s\n' "$abis" | grep -o "'[^']*'" | tr -d "'" | sort -u \
  | tr '\n' ',' | sed 's/,$//' || true)
[ "$name" = "$PACKAGE" ] && ok "package $name" \
  || bad "package is '$name', want '$PACKAGE'"
case "$ver" in
  *-root.[0-9]*) ok "versionName $ver" ;;
  *) bad "versionName '$ver' is not <upstream>-root.<n>" ;;
esac
case "$code" in
  ''|*[!0-9]*) bad "versionCode '$code' is not numeric" ;;
  *) ok "versionCode $code" ;;
esac
[ "$actual_sorted" = "$expected_sorted" ] && ok "native-code $actual_sorted" \
  || bad "native-code is '${actual_sorted:-none}', want '$expected_sorted'"

# Signature: a v2 scheme is mandatory for installs on Android 7+ and for
# apksigner-based upgrades. Print the certificate so releases can be compared.
SIG=$("$APKSIGNER" verify --verbose --print-certs "$APK" 2>&1) || {
  bad "apksigner verify failed"
  printf '%s\n' "$SIG" >&2
  SIG=
}
if [ -n "$SIG" ]; then
  if printf '%s\n' "$SIG" | grep -q 'v2 scheme (APK Signature Scheme v2): true'; then
    ok "v2 signature"
  else
    bad "no v2 signature"
  fi
  cert=$(printf '%s\n' "$SIG" | sed -n 's/^.*certificate SHA-256 digest: //p' | head -1)
  [ -n "$cert" ] && echo "cert $cert"
  if printf '%s\n' "$SIG" | grep -q 'v3 scheme (APK Signature Scheme v3): true'; then
    echo "note v3 signature present"
  fi
fi

# Zip alignment: uncompressed .so entries must start on a 16 KB boundary so a
# 16 KB-page device can map them directly from the APK.
if "$ZIPALIGN" -c -P 16 4 "$APK" >/dev/null 2>&1; then
  ok "zipalign -P 16 4"
else
  bad "zipalign -P 16 4 (uncompressed libs are not 16 KB aligned)"
fi

# ELF alignment: 64-bit libraries' LOAD segments must allow 16 KB pages.
if ALIGN_OUT=$("$REPO_DIR/scripts/check-apk-align.sh" "$APK" 2>&1); then
  ok "ELF page alignment ($(printf '%s\n' "$ALIGN_OUT" | grep -c '^ok ') libraries)"
else
  bad "ELF page alignment"
  printf '%s\n' "$ALIGN_OUT" >&2
fi

helper_tmp=$(mktemp -d)
trap 'rm -rf "$helper_tmp"' EXIT

# Every packaged ABI must carry the Flutter engine, the Go core library and all
# root helpers. Checking only the aapt2 ABI list would accept an APK whose ABI
# directories come from plugin AARs without an engine (the root.29-root.33
# crash).
check_required_lib() {
  local abi=$1 lib=$2
  if unzip -l "$APK" "lib/$abi/$lib" 2>/dev/null \
      | grep -F "lib/$abi/$lib" >/dev/null; then
    return 0
  fi
  bad "missing lib/$abi/$lib"
}

# The helpers are exec'd as root; a slim build that drops one silently
# disables its backend. They must also be PIE executables, not DSOs:
# root.23-root.39 shipped the TPROXY helper as a shared library and every
# TPROXY start died with SIGILL (status 4) after execv().
check_helper() {
  local abi=$1 name=$2 tmp entry machine
  # grep without -q: with pipefail, -q exits at the first match while unzip is
  # still writing, and the resulting SIGPIPE makes the pipeline look like a
  # missing helper. This gate is run on release APKs only, but a random
  # failure there would still block a good build.
  if ! unzip -l "$APK" "lib/$abi/$name" 2>/dev/null \
      | grep -F "lib/$abi/$name" >/dev/null; then
    bad "helper missing from lib/$abi: $name"
    return
  fi
  tmp=$helper_tmp/$abi-$name
  unzip -p "$APK" "lib/$abi/$name" > "$tmp"
  entry=$("$READELF" -h "$tmp" | sed -n 's/^ *Entry point address: *//p')
  case "$entry" in
    ''|0|0x0)
      bad "helper $abi/$name has entry '${entry:-missing}' (shared library, cannot exec)"
      return ;;
  esac
  if ! "$READELF" -lW "$tmp" | grep 'INTERP' >/dev/null; then
    bad "helper $abi/$name has no PT_INTERP (cannot exec)"
    return
  fi
  machine=$("$READELF" -h "$tmp" | sed -n 's/^ *Machine: *//p')
  case "$abi|$machine" in
    "arm64-v8a|"*AArch64*) ;;
    "armeabi-v7a|"*ARM*) ;;
    "x86_64|"*X86-64*) ;;
    *) bad "helper $abi/$name machine '$machine' does not match ABI"; return ;;
  esac
  ok "helper $abi/$name is a PIE executable (entry $entry)"
}

for abi in ${expected_sorted//,/ }; do
  check_required_lib "$abi" libflutter.so
  check_required_lib "$abi" libmeta.so
  for helper in \
    libhev-socks5-tunnel-cli.so \
    libhev-socks5-tproxy-cli.so \
    libbpf2socks.so \
    libbettbox-root-tunfd.so; do
    check_helper "$abi" "$helper"
  done
  if unzip -l "$APK" "lib/$abi/libbettbox-root-tunfd.so" 2>/dev/null \
      | grep -F "lib/$abi/libbettbox-root-tunfd.so" >/dev/null; then
    helper_sha=$(unzip -p "$APK" "lib/$abi/libbettbox-root-tunfd.so" | sha256sum | cut -d' ' -f1)
    ok "root helper $abi present ($helper_sha)"
  fi
done

if [ -n "$MAX_BYTES" ]; then
  if [ "$SIZE" -le "$MAX_BYTES" ]; then
    ok "size cap $SIZE <= $MAX_BYTES"
  else
    bad "size $SIZE exceeds cap $MAX_BYTES"
  fi
fi
[ "$SLIM" -eq 1 ] && echo "mode slim"

[ "$fail" -eq 0 ] || { echo "verify-apk: FAILED" >&2; exit 1; }
echo "verify-apk: ok"
