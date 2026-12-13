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
printf '%s %s\n' "$(basename "$0")" "$*" >> "$T2S_LOG"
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
for last; do :; done
while IFS= read -r line; do
  case "$line" in ''|'*'*|COMMIT) continue ;; esac
  printf '%s %s\n' "$prefix" "$line" >> "$T2S_LOG"
done < "$last"
exit 0
EOF
  chmod +x "$TMP/bin/$cmd"
done

# Keep every helper definition and drop the command dispatch at the bottom.
awk '/^case "\$\{1:-\}" in/{exit} {print}' "$SCRIPT" > "$TMP/functions.sh"

run_case() {
  local name=$1 dns=$2 dns6=$3 action=${4:-install_dns_rules}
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
  T2S_LOG="$TMP/log" PATH="$TMP/bin:$PATH" sh "$TMP/case.sh"
  printf '%s\n' "$name"
}

set_ranges() {
  rm -f "$TMP/work/access-ranges" "$TMP/work/access-ranges.default"
  printf '%s\n' "$1" > "$TMP/work/access-ranges"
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

# No access-ranges file: the script falls back to "everything except the app
# UID" and still applies it per range.
rm -f "$TMP/work/access-ranges" "$TMP/work/access-ranges.default"
run_case "default ranges" "127.0.0.1:15353" "[::1]:15353"
assert_has "default ranges" '^iptables .* -p udp --dport 53 -m owner --uid-owner 1-10122 -j DNAT --to-destination 127\.0\.0\.1:15353$'
assert_has "default ranges" '^iptables .* -p tcp --dport 53 -m owner --uid-owner 10124-4294967294 -j DNAT --to-destination 127\.0\.0\.1:15353$'
assert_not "default ranges" '^iptables .* -p udp --dport 53 -j DNAT'
assert_has "default ranges" '^ip6tables .* -m owner --uid-owner 1-10122 -j DNAT --to-destination \[::1\]:15353$'
assert_has "default ranges" '^ip6tables .* -m owner --uid-owner 10124-4294967294 -j DNAT --to-destination \[::1\]:15353$'
assert_has "default ranges" '^ip6tables .* -m owner --uid-owner 10123 -j RETURN$'
assert_has "default ranges" '^ip6tables .* -m owner --uid-owner 0 -j RETURN$'
assert_has "default ranges" '^RESTORE iptables$'
assert_has "default ranges" '^RESTORE ip6tables$'
grep -q 'IPv6 DNS :53 redirected to \[::1\]:15353' "$TMP/work/root.log"

# Explicit allow list: only those ranges may be hijacked.
set_ranges "10101-10101
10103-10103"
run_case "allow list" "127.0.0.1:15353" "[::1]:15353"
assert_has "allow list" '^iptables .* -p udp --dport 53 -m owner --uid-owner 10101-10101 -j DNAT --to-destination 127\.0\.0\.1:15353$'
assert_has "allow list" '^iptables .* -p tcp --dport 53 -m owner --uid-owner 10103-10103 -j DNAT --to-destination 127\.0\.0\.1:15353$'
assert_not "allow list" '--uid-owner 1-10122'
assert_has "allow list" '^ip6tables .* -p udp --dport 53 -m owner --uid-owner 10101-10101 -j DNAT --to-destination \[::1\]:15353$'

# An existing but empty ranges file is an allow list with no apps: nothing is
# captured, and the script must not fall back to the default ranges.
set_ranges ""
run_case "empty allow list" "127.0.0.1:15353" "[::1]:15353"
assert_not "empty allow list" ' -j DNAT'
assert_not "empty allow list" '^RESTORE '
grep -q 'access list empty' "$TMP/work/root.log"

# IPv4-only and IPv6-address sanity checks.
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

echo "test-tun2socks-dns: all checks passed"
