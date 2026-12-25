#!/usr/bin/env bash
# Host regression for the TUN2SOCKS rule batching added in root.39.
#
# Extracts the real shell functions and drives install_access_rules,
# delete_access_rules and install_dns_ranges against stub `ip`, `iptables`
# and `iptables-restore` programs. With 24 access ranges the old code spawned
# ~100 processes per switch; batching must use one `ip -batch` or one
# `iptables-restore` per address family. The fallback paths must still install
# every rule when the platform rejects the batch helper.
#
# No root, device or network is needed.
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

awk '/^case "\$\{1:-\}" in/{exit} {print}' "$SCRIPT" > "$TMP/functions.sh"

cat > "$TMP/bin/ip" <<'EOF'
#!/bin/sh
printf 'IP %s\n' "$*" >> "$T2S_LOG"
case " $* " in
  *" -batch "*)
    [ "${T2S_FAIL_BATCH:-0}" = 1 ] && exit 1
    family=4
    case " $* " in *" -6 "*) family=6 ;; esac
    printf 'BATCH%s\n' "$family" >> "$T2S_LOG"
    for last; do :; done
    while IFS= read -r line; do
      [ -n "$line" ] || continue
      printf 'RULE%s %s\n' "$family" "$line" >> "$T2S_LOG"
    done < "$last"
    ;;
esac
exit 0
EOF

cat > "$TMP/bin/iptables" <<'EOF'
#!/bin/sh
printf 'IPT4 %s\n' "$*" >> "$T2S_LOG"
case " $* " in
  *" -S "*)
    chain=""
    prev=""
    for arg; do
      [ "$prev" = "-S" ] && chain=$arg
      prev=$arg
    done
    [ -n "$chain" ] || exit 1
    grep -F -- "IRULE4 -A $chain " "$T2S_LOG" 2>/dev/null | sed 's/^IRULE4 //'
    grep -F -- "IPT4 -w 2 -t nat -A $chain " "$T2S_LOG" 2>/dev/null |
      sed 's/^IPT4 -w 2 -t nat //'
    ;;
esac
exit 0
EOF

cat > "$TMP/bin/ip6tables" <<'EOF'
#!/bin/sh
printf 'IPT6 %s\n' "$*" >> "$T2S_LOG"
case " $* " in
  *" -S "*)
    chain=""
    prev=""
    for arg; do
      [ "$prev" = "-S" ] && chain=$arg
      prev=$arg
    done
    [ -n "$chain" ] || exit 1
    grep -F -- "IRULE6 -A $chain " "$T2S_LOG" 2>/dev/null | sed 's/^IRULE6 //'
    grep -F -- "IPT6 -w 2 -t nat -A $chain " "$T2S_LOG" 2>/dev/null |
      sed 's/^IPT6 -w 2 -t nat //'
    ;;
esac
exit 0
EOF

for cmd in iptables-restore ip6tables-restore; do
  cat > "$TMP/bin/$cmd" <<'EOF'
#!/bin/sh
family=4
case "$(basename "$0")" in ip6tables-restore) family=6 ;; esac
printf 'RESTORE%s %s\n' "$family" "$*" >> "$T2S_LOG"
[ "${T2S_FAIL_RESTORE:-0}" = 1 ] && exit 1
for last; do :; done
while IFS= read -r line; do
  case "$line" in ''|'*'*|COMMIT) continue ;; esac
  printf 'IRULE%s %s\n' "$family" "$line" >> "$T2S_LOG"
done < "$last"
exit 0
EOF
done
chmod +x "$TMP/bin/"*

RANGES_COUNT=24
write_ranges() {
  rm -f "$TMP/work/access-ranges" "$TMP/work/access-ranges.default"
  : > "$TMP/work/access-ranges"
  i=0
  while [ "$i" -lt "$RANGES_COUNT" ]; do
    printf '%s-%s\n' "$((1000 + i))" "$((1000 + i))" >> "$TMP/work/access-ranges"
    i=$((i + 1))
  done
}

fail() {
  echo "FAIL [$1]: $2" >&2
  [ -f "$TMP/log" ] && { echo "--- stub log ---" >&2; cat "$TMP/log" >&2; }
  exit 1
}

count() {
  grep -c -- "$1" "$TMP/log" 2>/dev/null || true
}

has() {
  grep -Fqx -- "$2" "$TMP/log" || fail "$1" "missing: $2"
}

has_re() {
  grep -Eq -- "$2" "$TMP/log" || fail "$1" "missing /$2/"
}

not_re() {
  if grep -Eq -- "$2" "$TMP/log"; then
    fail "$1" "unexpected /$2/"
  fi
}

run_action() {
  action=$1
  : > "$TMP/log"
  cat > "$TMP/case.sh" <<EOF
. '$TMP/functions.sh'
BB_WORK='$TMP/work'
BB_UID=10123
ACCESS_RANGES='$TMP/work/access-ranges'
TABLE=100
MAX_ACCESS_RANGES=1024
PREF_ACCESS_BASE=8900
$action
EOF
  T2S_LOG="$TMP/log" PATH="$TMP/bin:$PATH" \
    T2S_FAIL_BATCH="${T2S_FAIL_BATCH:-0}" \
    T2S_FAIL_RESTORE="${T2S_FAIL_RESTORE:-0}" \
    sh "$TMP/case.sh"
}

write_ranges

# --- IPv4 capture rules: one ip -batch, all 24 ranges in the file. ---------
run_action "install_access_rules 4"
[ "$(count '^IP ')" -eq 1 ] || fail "access v4" "expected 1 ip call, got $(count '^IP ')"
has_re "access v4" '^IP -batch '
has "access v4" "RULE4 rule add pref 8900 iif lo uidrange 1000-1000 lookup 100"
has "access v4" "RULE4 rule add pref 8923 iif lo uidrange 1023-1023 lookup 100"
[ "$(cat "$TMP/work/access-prefs")" = "$RANGES_COUNT" ] ||
  fail "access v4" "access-prefs does not record $RANGES_COUNT"
not_re "access v4" '^IP rule add '

# --- IPv6 capture rules: one forced family-specific batch. -----------------
run_action "install_access_rules 6"
[ "$(count '^IP ')" -eq 1 ] || fail "access v6" "expected 1 ip call, got $(count '^IP ')"
has_re "access v6" '^IP -6 -batch '
has "access v6" "RULE6 rule add pref 8923 iif lo uidrange 1023-1023 lookup 100"

# --- Cleanup: one forced batch per family, not 2*N separate deletes. -------
write_ranges
printf '%s\n' "$RANGES_COUNT" > "$TMP/work/access-prefs"
run_action "delete_access_rules"
[ "$(count '^IP ')" -eq 2 ] || fail "access cleanup" "expected 2 ip calls, got $(count '^IP ')"
[ "$(count '^IP .*-force -batch ')" -eq 2 ] ||
  fail "access cleanup" "cleanup is not forced"
has "access cleanup" "RULE4 rule del pref 8900"
has "access cleanup" "RULE4 rule del pref 8923"
has "access cleanup" "RULE6 rule del pref 8923"
[ ! -e "$TMP/work/access-prefs" ] || fail "access cleanup" "access-prefs not removed"

# --- DNS IPv4: one restore file for all per-UID DNAT rules. ----------------
write_ranges
run_action "install_dns_ranges 4 BETTBOX_T2S_DNS 127.0.0.1:15353"
[ "$(count '^RESTORE4 ')" -eq 1 ] || fail "dns v4" "expected 1 restore4 call"
[ "$(count '^IPT4 .* -j DNAT$')" -eq 0 ] || fail "dns v4" "used direct iptables -A calls"
[ "$(count '^IPT4 .* -S BETTBOX_T2S_DNS$')" -eq 1 ] ||
  fail "dns v4" "expected 1 kernel -S listing, got $(count '^IPT4 .* -S BETTBOX_T2S_DNS$')"
[ "$(count '^IRULE4 ')" -eq $(((RANGES_COUNT + 1) * 2)) ] ||
  fail "dns v4" "expected $(((RANGES_COUNT + 1) * 2)) rules, got $(count '^IRULE4 ')"
has "dns v4" "IRULE4 -A BETTBOX_T2S_DNS -p udp --dport 53 -m owner --uid-owner 0 -j DNAT --to-destination 127.0.0.1:15353"
has "dns v4" "IRULE4 -A BETTBOX_T2S_DNS -p tcp --dport 53 -m owner --uid-owner 0 -j DNAT --to-destination 127.0.0.1:15353"
has "dns v4" "IRULE4 -A BETTBOX_T2S_DNS -p udp --dport 53 -m owner --uid-owner 1023-1023 -j DNAT --to-destination 127.0.0.1:15353"

# --- DNS IPv6: one restore file, same contents on the IPv6 chain. ----------
run_action "install_dns_ranges 6 BETTBOX_T2S_DNS6 [::1]:15353"
[ "$(count '^RESTORE6 ')" -eq 1 ] || fail "dns v6" "expected 1 restore6 call"
[ "$(count '^IPT6 .* -j DNAT$')" -eq 0 ] || fail "dns v6" "used direct ip6tables -A calls"
[ "$(count '^IPT6 .* -S BETTBOX_T2S_DNS6$')" -eq 1 ] ||
  fail "dns v6" "expected 1 kernel -S listing, got $(count '^IPT6 .* -S BETTBOX_T2S_DNS6$')"
[ "$(count '^IRULE6 ')" -eq $(((RANGES_COUNT + 1) * 2)) ] ||
  fail "dns v6" "expected $(((RANGES_COUNT + 1) * 2)) rules, got $(count '^IRULE6 ')"
has "dns v6" "IRULE6 -A BETTBOX_T2S_DNS6 -p udp --dport 53 -m owner --uid-owner 0 -j DNAT --to-destination [::1]:15353"
has "dns v6" "IRULE6 -A BETTBOX_T2S_DNS6 -p tcp --dport 53 -m owner --uid-owner 1000-1000 -j DNAT --to-destination [::1]:15353"

# --- Fallback 1: `ip -batch` rejected; every range is still installed. -----
T2S_FAIL_BATCH=1 run_action "install_access_rules 4"
[ "$(count '^IP rule add pref ')" -eq "$RANGES_COUNT" ] ||
  fail "ip fallback" "expected $RANGES_COUNT per-rule calls, got $(count '^IP rule add pref ')"
[ "$(count '^BATCH4$')" -eq 0 ] || fail "ip fallback" "batch unexpectedly succeeded"

# --- Fallback 2: restore helper rejected; direct iptables replay applies. --
T2S_FAIL_RESTORE=1 run_action "install_dns_ranges 4 BETTBOX_T2S_DNS 127.0.0.1:15353"
[ "$(count '^RESTORE4 ')" -eq 1 ] || fail "restore fallback" "restore was not attempted"
[ "$(count '^IPT4 .* -A .* -j DNAT')" -eq $(((RANGES_COUNT + 1) * 2)) ] ||
  fail "restore fallback" "fallback did not replay every rule"

echo "test-tun2socks-batch: all checks passed"
