#!/usr/bin/env bash
# Host regression for the IPv6 fail-closed policy of both TUN backends.
#
# The TUN helper and tun2socks.sh used to chain
#   route replace default && install capture rules
# so a failed IPv6 default route skipped the capture rules entirely and left
# IPv6 on netd's physical path. Both must instead always attempt the rules and
# install an `unreachable default` into the capture table when the route is
# unavailable.
#
# The helper half compiles the real root-tun.c against a stub `ip`; the script
# half extracts the real tun2socks.sh functions and runs do_up with stubs.
# The script half needs the patched WORK tree, so CI runs this test after
# scripts/build.sh; the helper half does not depend on it.
# Neither root nor a device is needed.
set -euo pipefail

REPO_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
CC=${CC:-cc}
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

if ! command -v "$CC" >/dev/null 2>&1; then
  echo "test-root-ipv6-failclose: $CC is required" >&2
  exit 1
fi

"$CC" -O2 -Wall -Wextra -DIP_PATH='"ip"' \
  -o "$TMP/ipv6-failclose-test" \
  "$REPO_DIR/helper/tests/ipv6-failclose-test.c"
"$TMP/ipv6-failclose-test" fail
"$TMP/ipv6-failclose-test" route
"$TMP/ipv6-failclose-test" rules
"$TMP/ipv6-failclose-test" blockfail
"$TMP/ipv6-failclose-test" rulesilent

SCRIPT=${TUN2SOCKS_SH:-}
if [ -z "$SCRIPT" ]; then
  for candidate in \
    "$REPO_DIR"/work/Bettbox-*/android/app/src/main/assets/root/tun2socks.sh \
    "$REPO_DIR"/work/*/Bettbox-*/android/app/src/main/assets/root/tun2socks.sh; do
    if [ -f "$candidate" ]; then
      SCRIPT=$candidate
      break
    fi
  done
fi
[ -n "$SCRIPT" ] && [ -f "$SCRIPT" ] || {
  echo "cannot find tun2socks.sh; set TUN2SOCKS_SH or prepare a WORK tree" >&2
  exit 1
}

mkdir -p "$TMP/bin" "$TMP/work"
awk '/^case "\$\{1:-\}" in/{exit} {print}' "$SCRIPT" > "$TMP/functions.sh"

cat > "$TMP/bin/ip" <<'EOF'
#!/bin/sh
printf 'IP %s\n' "$*" >> "$T2S_LOG"
case " $* " in
  *" link show "*) echo "2: bbtun0: <UP> mtu 9000"; exit 0 ;;
  *" -6 route show default table 100 "*)
    if [ "${T2S_NO_V6_DEFAULT:-0}" != 1 ]; then
      if [ "${T2S_FAIL_V6:-0}" = 1 ]; then
        echo "unreachable default table 100"
      else
        echo "default dev bbtun0 table 100"
      fi
    fi
    exit 0
    ;;
  *" route show default table 100 "*)
    # IPv4 probe; T2S_NO_V4_DEFAULT simulates a silently dropped replace.
    if [ "${T2S_NO_V4_DEFAULT:-0}" != 1 ]; then
      echo "default dev bbtun0 table 100"
    fi
    exit 0
    ;;
  *" -6 rule show "*)
    n=$(grep -cE '^(BATCH6|IP -6) rule add .*uidrange .*lookup 100$' "$T2S_LOG" 2>/dev/null || true)
    [ "${T2S_NO_RULES6:-0}" = 1 ] && n=0
    i=0
    while [ "$i" -lt "$n" ]; do
      # HyperOS `ip rule show` appends a trailing space after the table id;
      # the counter must accept that instead of anchoring on the last byte.
      echo "890$i: from all iif lo uidrange 1-$i lookup 100 "
      i=$((i + 1))
    done
    exit 0
    ;;
  *" rule show "*)
    n=$(grep -cE '^(BATCH4|IP) rule add .*uidrange .*lookup 100$' "$T2S_LOG" 2>/dev/null || true)
    [ "${T2S_NO_RULES4:-0}" = 1 ] && n=0
    i=0
    while [ "$i" -lt "$n" ]; do
      # HyperOS `ip rule show` appends a trailing space after the table id;
      # the counter must accept that instead of anchoring on the last byte.
      echo "890$i: from all iif lo uidrange 1-$i lookup 100 "
      i=$((i + 1))
    done
    exit 0
    ;;
esac
if [ "${T2S_FAIL_V6:-0}" = 1 ]; then
  case " $* " in
    *" -6 route replace default dev bbtun0 table 100 "*) exit 1 ;;
  esac
fi
if [ "${T2S_FAIL_V6_RULES:-0}" = 1 ]; then
  case " $* " in
    *" -6 -batch "*) exit 1 ;;
    *" -6 rule add "*) exit 1 ;;
  esac
fi
case " $* " in
  *" -batch "*)
    family=4
    case " $* " in *" -6 "*) family=6 ;; esac
    for last; do :; done
    while IFS= read -r line; do
      [ -n "$line" ] || continue
      printf 'BATCH%s %s\n' "$family" "$line" >> "$T2S_LOG"
    done < "$last"
    ;;
esac
exit 0
EOF

for cmd in iptables ip6tables; do
  cat > "$TMP/bin/$cmd" <<'EOF'
#!/bin/sh
printf '%s %s\n' "$(basename "$0")" "$*" >> "$T2S_LOG"
exit 0
EOF
done
chmod +x "$TMP/bin/"*

cat > "$TMP/work/access-ranges" <<'EOF'
10101-10101
10102-10102
EOF

run_up() {
  local fail=$1 no_default=${2:-0} no_v4_default=${3:-0} \
    no_rules4=${4:-0} no_rules6=${5:-0}
  : > "$TMP/log"
  : > "$TMP/work/root.log"
  rm -f "$TMP/work/root-t2s.ready"
  {
    echo ". '$TMP/functions.sh'"
    echo "BB_WORK='$TMP/work'"
    echo "BB_UID=10403"
    echo "BB_V6='fdfe:dcba:9876::1/126'"
    echo "BB_DNS=''"
    echo "BB_DNS6=''"
    echo "do_up bbtun0"
  } > "$TMP/case.sh"
  T2S_LOG="$TMP/log" T2S_FAIL_V6="$fail" T2S_NO_V6_DEFAULT="$no_default" \
    T2S_NO_V4_DEFAULT="$no_v4_default" T2S_NO_RULES4="$no_rules4" \
    T2S_NO_RULES6="$no_rules6" PATH="$TMP/bin:$PATH" sh "$TMP/case.sh"
}

has() {
  local name=$1 pattern=$2 file=${3:-$TMP/log}
  if ! grep -Eq -- "$pattern" "$file"; then
    echo "FAIL [$name]: missing /$pattern/ in $file" >&2
    cat "$TMP/log" >&2
    [ -f "$TMP/work/root.log" ] && cat "$TMP/work/root.log" >&2
    exit 1
  fi
}

has_not() {
  local name=$1 pattern=$2 file=${3:-$TMP/log}
  if grep -Eq -- "$pattern" "$file"; then
    echo "FAIL [$name]: unexpected /$pattern/ in $file" >&2
    cat "$TMP/log" >&2
    [ -f "$TMP/work/root.log" ] && cat "$TMP/work/root.log" >&2
    exit 1
  fi
}

# Route failure: capture rules must still be installed and the table must
# black-hole the captured UIDs.
run_up 1
has fail '^IP -6 route replace default dev bbtun0 table 100$'
has fail '^IP -6 route replace unreachable default table 100$'
has fail '^BATCH6 rule add pref 8900 iif lo uidrange 10101-10101'
has fail 'IPv6 black-holed' "$TMP/work/root.log"
[ -f "$TMP/work/root-t2s.ready" ] || {
  echo "FAIL [fail]: do_up did not complete" >&2
  exit 1
}

# Route present: no unreachable fallback, rules still installed.
run_up 0
has route '^IP -6 route replace default dev bbtun0 table 100$'
has route '^BATCH6 rule add pref 8900 iif lo uidrange 10101-10101'
has route 'IPv6 routing installed' "$TMP/work/root.log"
has_not route '^IP -6 route replace unreachable default table 100$'

# IPv6 policy rules rejected by both the batch and the per-line fallback:
# the capture table is never selected, so captured UIDs would use netd's
# physical IPv6 path. do_up must fail, leave no ready file, and record the
# error instead of starting with unprotected IPv6.
run_up_rules_fail() {
  : > "$TMP/log"
  : > "$TMP/work/root.log"
  rm -f "$TMP/work/root-t2s.ready" "$TMP/work/root.status"
  {
    echo ". '$TMP/functions.sh'"
    echo "BB_WORK='$TMP/work'"
    echo "BB_UID=10403"
    echo "BB_V6='fdfe:dcba:9876::1/126'"
    echo "BB_DNS=''"
    echo "BB_DNS6=''"
    echo "do_up bbtun0"
  } > "$TMP/case.sh"
  T2S_LOG="$TMP/log" T2S_FAIL_V6_RULES=1 PATH="$TMP/bin:$PATH" \
    sh "$TMP/case.sh"
}

if run_up_rules_fail; then
  echo "FAIL [rules]: do_up accepted missing IPv6 policy rules" >&2
  cat "$TMP/log" >&2
  cat "$TMP/work/root.log" >&2
  exit 1
fi
[ ! -e "$TMP/work/root-t2s.ready" ] || {
  echo "FAIL [rules]: ready file written after IPv6 rule failure" >&2
  exit 1
}
has rules '^IP -6 rule add pref 8900 iif lo uidrange 10101-10101' "$TMP/log"
grep -q 'cannot install IPv6 policy rules (uidrange)' "$TMP/work/root.status" || {
  echo "FAIL [rules]: missing root.status error" >&2
  cat "$TMP/work/root.status" 2>/dev/null >&2
  exit 1
}

# Tunnel default rejected and the unreachable fallback accepted with exit 0
# but absent: table TABLE has no default, so the policy lookup continues to
# netd's physical IPv6 default. do_up must fail before writing ready.
if run_up 1 1; then
  echo "FAIL [blockfail]: do_up accepted a missing IPv6 default route" >&2
  cat "$TMP/log" >&2
  exit 1
fi
[ ! -e "$TMP/work/root-t2s.ready" ] || {
  echo "FAIL [blockfail]: ready file written after missing IPv6 default" >&2
  exit 1
}
has blockfail '^IP -6 route replace unreachable default table 100$'
has blockfail '^IP -6 route show default table 100$'
grep -q 'cannot verify IPv6 black-hole route' "$TMP/work/root.status" || {
  echo "FAIL [blockfail]: missing root.status error" >&2
  cat "$TMP/work/root.status" 2>/dev/null >&2
  exit 1
}

# The IPv4 default was accepted with exit 0 but never reached the kernel:
# table TABLE has no IPv4 default, so captured UIDs would fall through to
# netd's physical default. do_up must fail before writing ready.
if run_up 0 0 1; then
  echo "FAIL [block4fail]: do_up accepted a missing IPv4 default route" >&2
  cat "$TMP/log" >&2
  exit 1
fi
[ ! -e "$TMP/work/root-t2s.ready" ] || {
  echo "FAIL [block4fail]: ready file written after missing IPv4 default" >&2
  exit 1
}
has block4fail '^IP route replace default dev bbtun0 table 100$'
has block4fail '^IP route show default table 100$'
grep -q 'cannot verify IPv4 default route' "$TMP/work/root.status" || {
  echo "FAIL [block4fail]: missing root.status error" >&2
  cat "$TMP/work/root.status" 2>/dev/null >&2
  exit 1
}

# IPv4 policy rules accepted with exit 0 but absent from the kernel: table
# TABLE is never selected, so captured UIDs keep using netd's physical
# default. do_up must fail before writing ready.
if run_up 0 0 0 1 0; then
  echo "FAIL [blockrules4]: do_up accepted missing IPv4 policy rules" >&2
  cat "$TMP/log" >&2
  exit 1
fi
[ ! -e "$TMP/work/root-t2s.ready" ] || {
  echo "FAIL [blockrules4]: ready file written after missing IPv4 rules" >&2
  exit 1
}
has blockrules4 '^IP rule show$'
grep -q 'cannot verify IPv4 policy rules' "$TMP/work/root.status" || {
  echo "FAIL [blockrules4]: missing root.status error" >&2
  cat "$TMP/work/root.status" 2>/dev/null >&2
  exit 1
}

# Same for IPv6: both policy commands returned 0, but ip -6 rule show has no
# uidrange rule selecting table TABLE, so captured IPv6 traffic leaks around
# the tunnel through netd's physical default.
if run_up 0 0 0 0 1; then
  echo "FAIL [blockrules6]: do_up accepted missing IPv6 policy rules" >&2
  cat "$TMP/log" >&2
  exit 1
fi
[ ! -e "$TMP/work/root-t2s.ready" ] || {
  echo "FAIL [blockrules6]: ready file written after missing IPv6 rules" >&2
  exit 1
}
has blockrules6 '^IP -6 rule show$'
grep -q 'cannot verify IPv6 policy rules' "$TMP/work/root.status" || {
  echo "FAIL [blockrules6]: missing root.status error" >&2
  cat "$TMP/work/root.status" 2>/dev/null >&2
  exit 1
}

echo "test-root-ipv6-failclose: all checks passed"
