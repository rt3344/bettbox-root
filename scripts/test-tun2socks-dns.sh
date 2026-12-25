#!/usr/bin/env bash
# Host regression for the TUN2SOCKS DNS NAT rules, including the IPv6 relay
# introduced in root.25 and the per-UID access-control rules of root.28.
# Runs the real script functions with stubbed iptables/ip6tables, so it needs
# neither root nor an Android device.
set -euo pipefail

REPO_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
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

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$TMP/bin" "$TMP/work"
for cmd in iptables ip6tables; do
  cat > "$TMP/bin/$cmd" <<'EOF'
#!/bin/sh
name=$(basename "$0")
# A chain hook accepted with exit 0 but never written leaves every DNS rule
# in the chain unreachable; the root.80 -C verification must catch it.
case " $* " in
  *" -A OUTPUT -j BETTBOX_T2S_DNS "*) hook=1 ;;
  *" -A OUTPUT -j BETTBOX_T2S_DNS6 "*) hook=1 ;;
  *) hook=0 ;;
esac
if [ "$hook" = 1 ] && [ "${T2S_SILENT_HOOK:-0}" = 1 ]; then
  exit 0
fi
# Drop only one captured range, leaving the others in the kernel. A probe that
# only checks the first range still passes and the dropped apps leak :53.
if [ -n "${T2S_SILENT_DNAT_RANGE:-}" ]; then
  case " $* " in
    *" -A "*" --uid-owner $T2S_SILENT_DNAT_RANGE -j DNAT "*) exit 0 ;;
  esac
fi
printf '%s %s\n' "$name" "$*" >> "$T2S_LOG"
# Replay the chain's accepted rules for -S so the all-ranges verification sees
# exactly what reached this fake kernel.
case " $* " in
  *" -S "*)
    chain=""
    prev=""
    for arg; do
      [ "$prev" = "-S" ] && chain=$arg
      prev=$arg
    done
    [ -n "$chain" ] || exit 1
    grep -F -- "$name -w 2 -t nat -A $chain " "$T2S_LOG" 2>/dev/null |
      sed "s/^$name -w 2 -t nat //"
    exit 0
    ;;
esac
# Answer -C probes from the rules the stubs actually accepted. A DNAT that
# returned 0 but was never written (T2S_SILENT_DNAT) is reported absent,
# which is what the kernel verification added in root.79 must catch.
case " $* " in
  *" -C "*)
    probe=$(printf '%s' "$*" | sed 's/ -C / -A /')
    if grep -Fqx -- "$name $probe" "$T2S_LOG"; then exit 0; fi
    exit 1
    ;;
esac
exit 0
EOF
  chmod +x "$TMP/bin/$cmd"
done

# The per-UID DNS ranges are written with iptables-restore since root.39.
# Replay each restore line as a normal iptables invocation so the assertions
# below still see every rule; the RESTORE marker proves the batch path ran.
for cmd in iptables-restore ip6tables-restore; do
  cat > "$TMP/bin/$cmd" <<'EOF'
#!/bin/sh
prefix=iptables
case "$(basename "$0")" in ip6tables-restore) prefix=ip6tables ;; esac
printf 'RESTORE %s\n' "$prefix" >> "$T2S_LOG"
table=""
for last; do :; done
while IFS= read -r line; do
  case "$line" in
    \**) table=${line#\*} ;;
    ''|COMMIT) ;;
    *)
      if [ "${T2S_SILENT_DNAT:-0}" = 1 ]; then
        case "$line" in *" -j DNAT "*) continue ;; esac
      fi
      if [ -n "${T2S_SILENT_DNAT_RANGE:-}" ]; then
        case "$line" in
          *" --uid-owner $T2S_SILENT_DNAT_RANGE -j DNAT "*) continue ;;
        esac
      fi
      printf '%s -w 2 -t %s %s\n' "$prefix" "$table" "$line" >> "$T2S_LOG"
      ;;
  esac
done < "$last"
exit 0
EOF
  chmod +x "$TMP/bin/$cmd"
done

# do_up() installs the policy routes through the same script; keep an `ip`
# stub so the new kernel-verification failure can be driven end to end.
cat > "$TMP/bin/ip" <<'EOF'
#!/bin/sh
printf 'ip %s\n' "$*" >> "$T2S_LOG"
case " $* " in
  *" link show "*) echo "2: bbtun0: <UP> mtu 9000"; exit 0 ;;
  *" -6 route show default table 100 "*)
    echo "default dev bbtun0 table 100"
    exit 0
    ;;
  *" route show default table 100 "*)
    echo "default dev bbtun0 table 100"
    exit 0
    ;;
  *" -6 rule show "*)
    n=$(grep -c '^ip -6 rule add .*uidrange .*lookup 100$' "$T2S_LOG" 2>/dev/null || true)
    i=0
    while [ "$i" -lt "$n" ]; do
      echo "890$i: from all iif lo uidrange 1-$i lookup 100"
      i=$((i + 1))
    done
    exit 0
    ;;
  *" rule show "*)
    n=$(grep -c '^ip rule add .*uidrange .*lookup 100$' "$T2S_LOG" 2>/dev/null || true)
    i=0
    while [ "$i" -lt "$n" ]; do
      echo "890$i: from all iif lo uidrange 1-$i lookup 100"
      i=$((i + 1))
    done
    exit 0
    ;;
  *" -batch "*)
    family=""
    case " $* " in *" -6 "*) family="-6 " ;; esac
    for last; do :; done
    while IFS= read -r line; do
      [ -n "$line" ] && printf 'ip %s%s\n' "$family" "$line" >> "$T2S_LOG"
    done < "$last"
    ;;
esac
exit 0
EOF
chmod +x "$TMP/bin/ip"

# Keep every helper definition and drop the command dispatch at the bottom.
awk '/^case "\$\{1:-\}" in/{exit} {print}' "$SCRIPT" > "$TMP/functions.sh"

run_case() {
  local name=$1 dns=$2 dns6=$3 action=${4:-install_dns_rules} silent=${5:-0} \
    hook=${6:-0} rc=0
  : > "$TMP/log"
  : > "$TMP/work/root.log"
  {
    echo ". '$TMP/functions.sh'"
    echo "BB_WORK='$TMP/work'"
    echo "BB_UID=10123"
    printf "BB_DNS='%s'\n" "$dns"
    printf "BB_DNS6='%s'\n" "$dns6"
    echo "$action"
  } > "$TMP/case.sh"
  T2S_LOG="$TMP/log" T2S_SILENT_DNAT="$silent" T2S_SILENT_HOOK="$hook" \
    PATH="$TMP/bin:$PATH" sh "$TMP/case.sh" || rc=$?
  printf '%s\n' "$name"
  return "$rc"
}

set_ranges() {
  rm -f "$TMP/work/access-ranges" "$TMP/work/access-ranges.default"
  printf '%s\n' "$1" > "$TMP/work/access-ranges"
}

set_mode() {
  rm -f "$TMP/work/access-mode"
  if [ "$1" != "missing" ]; then
    printf '%s\n' "$1" > "$TMP/work/access-mode"
  fi
}

assert_has() {
  local name=$1 pattern=$2
  if ! grep -Eq -- "$pattern" "$TMP/log"; then
    echo "FAIL [$name]: missing /$pattern/" >&2
    cat "$TMP/log" >&2
    exit 1
  fi
}

assert_not() {
  local name=$1 pattern=$2
  if grep -Eq -- "$pattern" "$TMP/log"; then
    echo "FAIL [$name]: unexpected /$pattern/" >&2
    cat "$TMP/log" >&2
    exit 1
  fi
}

# No access-ranges or access-mode file: the script falls back to capture-all
# ("everything except the app UID") and must also hijack UID 0's resolver
# queries, matching RootAccessRanges.capture(ALL). Allow/deny keep UID 0
# RETURN; capture-all must not, or Google Play's root-UID DNS bypasses fake-IP.
set_mode missing
rm -f "$TMP/work/access-ranges" "$TMP/work/access-ranges.default"
run_case "default ranges" "127.0.0.1:15353" "[::1]:15353"
assert_has "default ranges" '^iptables .* -p udp --dport 53 -m owner --uid-owner 0 -j DNAT --to-destination 127\.0\.0\.1:15353$'
assert_has "default ranges" '^iptables .* -p tcp --dport 53 -m owner --uid-owner 0 -j DNAT --to-destination 127\.0\.0\.1:15353$'
assert_has "default ranges" '^iptables .* -p udp --dport 53 -m owner --uid-owner 1-10122 -j DNAT --to-destination 127\.0\.0\.1:15353$'
assert_has "default ranges" '^iptables .* -p tcp --dport 53 -m owner --uid-owner 10124-4294967294 -j DNAT --to-destination 127\.0\.0\.1:15353$'
assert_not "default ranges" '^iptables .* -p udp --dport 53 -j DNAT'
assert_not "default ranges" '^iptables .* --uid-owner 0 -j RETURN$'
assert_has "default ranges" '^ip6tables .* -p udp --dport 53 -m owner --uid-owner 0 -j DNAT --to-destination \[::1\]:15353$'
assert_has "default ranges" '^ip6tables .* -p tcp --dport 53 -m owner --uid-owner 0 -j DNAT --to-destination \[::1\]:15353$'
assert_has "default ranges" '^ip6tables .* -m owner --uid-owner 1-10122 -j DNAT --to-destination \[::1\]:15353$'
assert_has "default ranges" '^ip6tables .* -m owner --uid-owner 10124-4294967294 -j DNAT --to-destination \[::1\]:15353$'
assert_has "default ranges" '^ip6tables .* -m owner --uid-owner 10123 -j RETURN$'
assert_not "default ranges" '^ip6tables .* --uid-owner 0 -j RETURN$'
assert_has "default ranges" '^RESTORE iptables$'
assert_has "default ranges" '^RESTORE ip6tables$'
grep -q 'IPv6 DNS :53 redirected to \[::1\]:15353' "$TMP/work/root.log"

# Explicit allow list: only those ranges may be hijacked, and root stays
# exempt as in every pre-root.103 build.
set_mode allow
set_ranges "10101-10101
10103-10103"
run_case "allow list" "127.0.0.1:15353" "[::1]:15353"
assert_has "allow list" '^iptables .* -p udp --dport 53 -m owner --uid-owner 10101-10101 -j DNAT --to-destination 127\.0\.0\.1:15353$'
assert_has "allow list" '^iptables .* -p tcp --dport 53 -m owner --uid-owner 10103-10103 -j DNAT --to-destination 127\.0\.0\.1:15353$'
assert_not "allow list" '--uid-owner 1-10122'
assert_not "allow list" '--uid-owner 0 -j DNAT'
assert_has "allow list" '^iptables .* --uid-owner 0 -j RETURN$'
assert_has "allow list" '^ip6tables .* -p udp --dport 53 -m owner --uid-owner 10101-10101 -j DNAT --to-destination \[::1\]:15353$'
assert_has "allow list" '^ip6tables .* --uid-owner 0 -j RETURN$'

# Deny mode also keeps the root exemption.
set_mode deny
set_ranges "10101-10101"
run_case "deny list" "127.0.0.1:15353" "[::1]:15353"
assert_has "deny list" '^iptables .* -p udp --dport 53 -m owner --uid-owner 10101-10101 -j DNAT --to-destination 127\.0\.0\.1:15353$'
assert_not "deny list" '--uid-owner 0 -j DNAT'
assert_has "deny list" '^iptables .* --uid-owner 0 -j RETURN$'
assert_has "deny list" '^ip6tables .* --uid-owner 0 -j RETURN$'

# An existing but empty allow ranges file captures nothing, and the script
# must not fall back to the default ranges or install the root DNAT.
set_mode allow
set_ranges ""
run_case "empty allow list" "127.0.0.1:15353" "[::1]:15353"
assert_not "empty allow list" ' -j DNAT'
assert_not "empty allow list" '^RESTORE '
grep -q 'access list empty' "$TMP/work/root.log"

# IPv4-only and IPv6-address sanity checks.
set_mode allow
set_ranges "10101-10101"
run_case "v4 only" "127.0.0.1:15353" ""
assert_has "v4 only" '^iptables .* -p udp --dport 53 -m owner --uid-owner 10101-10101 -j DNAT'
assert_not "v4 only" '^ip6tables '
assert_not "v4 only" '^RESTORE ip6tables$'

run_case "v6 not loopback" "127.0.0.1:15353" "[fd00::1]:15353"
assert_not "v6 not loopback" '^ip6tables .* -p udp --dport 53 -j DNAT'
grep -q 'unexpected IPv6 DNS relay address' "$TMP/work/root.log"

run_case "v4 listen is v6" "[::1]:15353" "[::1]:15353"
assert_not "v4 listen is v6" '^iptables .* -p udp --dport 53 -j DNAT'
assert_has "v4 listen is v6" '^ip6tables .* -p udp --dport 53 -m owner --uid-owner 10101-10101 -j DNAT --to-destination \[::1\]:15353$'

run_case "down removes both" "127.0.0.1:15353" "[::1]:15353" remove_dns_rules
assert_has "down removes both" '^iptables .* -D OUTPUT -j BETTBOX_T2S_DNS$'
assert_has "down removes both" '^ip6tables .* -D OUTPUT -j BETTBOX_T2S_DNS6$'
assert_has "down removes both" '^ip6tables .* -X BETTBOX_T2S_DNS6$'

# Only the second captured range's DNAT is missing. The old first-range probe
# found 10101-10101 and reported fake-IP enabled; 10103-10103 then resolved
# through the LAN throw route in plaintext. Every requested range must be
# verified in the kernel.
set_ranges "10101-10101
10103-10103"
if T2S_SILENT_DNAT_RANGE=10103-10103 \
    run_case "partial silent dnats" "127.0.0.1:15353" "[::1]:15353"; then
  echo "FAIL [partial silent dnats]: install_dns_rules accepted a range missing from the kernel" >&2
  cat "$TMP/log" >&2
  exit 1
fi
assert_has "partial silent dnats" '^iptables .* -S BETTBOX_T2S_DNS$'
assert_has "partial silent dnats" '^ip6tables .* -S BETTBOX_T2S_DNS6$'
grep -q 'cannot verify DNS :53 redirect' "$TMP/work/root.log" || {
  echo "FAIL [partial silent dnats]: missing IPv4 verification error" >&2
  cat "$TMP/work/root.log" >&2
  exit 1
}
grep -q 'cannot verify IPv6 DNS :53 redirect' "$TMP/work/root.log" || {
  echo "FAIL [partial silent dnats]: missing IPv6 verification error" >&2
  cat "$TMP/work/root.log" >&2
  exit 1
}

# A DNAT accepted with exit 0 but never written must fail install_dns_rules.
set_ranges "10101-10101"
if run_case "silent dnats" "127.0.0.1:15353" "[::1]:15353" install_dns_rules 1; then
  echo "FAIL [silent dnats]: install_dns_rules accepted a silently missing DNAT" >&2
  cat "$TMP/log" >&2
  exit 1
fi
assert_has "silent dnats" '^iptables .* -S BETTBOX_T2S_DNS$'
assert_has "silent dnats" '^ip6tables .* -S BETTBOX_T2S_DNS6$'
grep -q 'cannot verify DNS :53 redirect' "$TMP/work/root.log" || {
  echo "FAIL [silent dnats]: missing IPv4 verification error" >&2
  cat "$TMP/work/root.log" >&2
  exit 1
}
grep -q 'cannot verify IPv6 DNS :53 redirect' "$TMP/work/root.log" || {
  echo "FAIL [silent dnats]: missing IPv6 verification error" >&2
  cat "$TMP/work/root.log" >&2
  exit 1
}

# The chain can be created and the DNAT rules accepted, but the OUTPUT jump
# silently dropped: nothing ever reaches the chain. install_dns_rules must
# fail instead of reporting fake-IP enabled.
if run_case "silent hooks" "127.0.0.1:15353" "[::1]:15353" install_dns_rules 0 1; then
  echo "FAIL [silent hooks]: install_dns_rules accepted an unhooked DNS chain" >&2
  cat "$TMP/log" >&2
  exit 1
fi
assert_has "silent hooks" '^iptables .* -C OUTPUT -j BETTBOX_T2S_DNS$'
assert_has "silent hooks" '^ip6tables .* -C OUTPUT -j BETTBOX_T2S_DNS6$'
assert_not "silent hooks" '^RESTORE '
grep -q 'DNS chain is not hooked into OUTPUT' "$TMP/work/root.log" || {
  echo "FAIL [silent hooks]: missing chain-hook error" >&2
  cat "$TMP/work/root.log" >&2
  exit 1
}

# do_up() must propagate that failure: no ready file, an error status for
# the app, and the half-installed rules removed before it exits.
set_mode allow
run_dns_up() {
  local name=$1 silent=$2 hook=${3:-0} rc=0
  : > "$TMP/log"
  : > "$TMP/work/root.log"
  rm -f "$TMP/work/root-t2s.ready" "$TMP/work/root.status"
  {
    echo ". '$TMP/functions.sh'"
    echo "BB_WORK='$TMP/work'"
    echo "BB_UID=10123"
    echo "BB_V6='fdfe:dcba:9876::1/126'"
    echo "BB_DNS='127.0.0.1:15353'"
    echo "BB_DNS6='[::1]:15353'"
    echo "do_up bbtun0"
  } > "$TMP/case.sh"
  T2S_LOG="$TMP/log" T2S_SILENT_DNAT="$silent" T2S_SILENT_HOOK="$hook" \
    PATH="$TMP/bin:$PATH" sh "$TMP/case.sh" || rc=$?
  printf '%s\n' "$name"
  return "$rc"
}

if run_dns_up "up silent dnats" 1; then
  echo "FAIL [up silent dnats]: do_up accepted a silently missing DNAT" >&2
  cat "$TMP/log" >&2
  exit 1
fi
[ ! -e "$TMP/work/root-t2s.ready" ] || {
  echo "FAIL [up silent dnats]: ready file written after DNS failure" >&2
  exit 1
}
grep -q 'ERROR: cannot verify DNS :53 redirect; refusing to start TUN2SOCKS' \
  "$TMP/work/root.status" || {
  echo "FAIL [up silent dnats]: missing root.status error" >&2
  cat "$TMP/work/root.status" 2>/dev/null >&2
  exit 1
}

if run_dns_up "up silent hooks" 0 1; then
  echo "FAIL [up silent hooks]: do_up accepted an unhooked DNS chain" >&2
  cat "$TMP/log" >&2
  exit 1
fi
[ ! -e "$TMP/work/root-t2s.ready" ] || {
  echo "FAIL [up silent hooks]: ready file written after hook failure" >&2
  exit 1
}
grep -q 'ERROR: cannot verify DNS :53 redirect; refusing to start TUN2SOCKS' \
  "$TMP/work/root.status" || {
  echo "FAIL [up silent hooks]: missing root.status error" >&2
  cat "$TMP/work/root.status" 2>/dev/null >&2
  exit 1
}

if ! run_dns_up "up complete dnats" 0; then
  echo "FAIL [up complete dnats]: do_up rejected a complete DNS DNAT" >&2
  cat "$TMP/log" >&2
  cat "$TMP/work/root.log" >&2
  exit 1
fi
[ -f "$TMP/work/root-t2s.ready" ] || {
  echo "FAIL [up complete dnats]: do_up did not write the ready file" >&2
  cat "$TMP/work/root.log" >&2
  exit 1
}
grep -q 'DNS :53 redirected to 127.0.0.1:15353' "$TMP/work/root.log" || {
  echo "FAIL [up complete dnats]: missing IPv4 redirect log" >&2
  cat "$TMP/work/root.log" >&2
  exit 1
}

echo "test-tun2socks-dns: all checks passed"
