#!/usr/bin/env bash
# Host regression for the TPROXY/hybrid IPv6 DNS DNAT chain.
#
# Compiles helper/tests/dns6-rules-test.c (which includes root-tun.c so the
# static rule builder is visible) and runs the real install_backend_dns()
# against stub iptables/ip6tables. No root, device or network is needed.
set -euo pipefail

REPO_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$TMP/bin"

cat > "$TMP/bin/stub-iptables" <<'EOF'
#!/bin/sh
printf '%s %s\n' "$(basename "$0")" "$*" >> "$T2S_LOG"
# Report every -C probe as "not present" so the builder adds its hook.
case " $* " in
  *" -C "*) exit 1 ;;
esac
exit 0
EOF
chmod +x "$TMP/bin/stub-iptables"
ln -s stub-iptables "$TMP/bin/iptables"
ln -s stub-iptables "$TMP/bin/ip6tables"

command -v cc >/dev/null || {
  echo "test-root-dns6: cc is required" >&2
  exit 1
}
cc -O0 -o "$TMP/dns6-test" "$REPO_DIR/helper/tests/dns6-rules-test.c" \
  2> "$TMP/cc.log" || {
  cat "$TMP/cc.log" >&2
  echo "test-root-dns6: compile failed" >&2
  exit 1
}

fail() {
  echo "FAIL [$1]: $2" >&2
  echo "--- stub log ---" >&2
  cat "$TMP/log" >&2
  exit 1
}

has() {
  grep -Fqx -- "$2" "$TMP/log" || fail "$1" "missing: $2"
}

has_not() {
  if grep -Fq -- "$2" "$TMP/log"; then
    fail "$1" "unexpected: $2"
  fi
}

run_mode() {
  : > "$TMP/log"
  T2S_LOG="$TMP/log" PATH="$TMP/bin:$PATH" "$TMP/dns6-test" "$1" 2>/dev/null
}

run_mode tproxy
has tproxy "iptables -w 2 -t nat -N BETTBOX_TUN"
has tproxy "iptables -w 2 -t nat -A OUTPUT -j BETTBOX_TUN"
has tproxy "iptables -w 2 -t nat -A BETTBOX_TUN -m owner --uid-owner 10123 -j RETURN"
has tproxy "iptables -w 2 -t nat -A BETTBOX_TUN -m owner --uid-owner 0 -j RETURN"
has tproxy "iptables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 1-10122 -j DNAT --to-destination 127.0.0.1:15353"
has tproxy "iptables -w 2 -t nat -A BETTBOX_TUN -p tcp --dport 53 -m owner --uid-owner 1-10122 -j DNAT --to-destination 127.0.0.1:15353"
has tproxy "iptables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 10124-4294967294 -j DNAT --to-destination 127.0.0.1:15353"
has tproxy "iptables -w 2 -t nat -A BETTBOX_TUN -p tcp --dport 53 -m owner --uid-owner 10124-4294967294 -j DNAT --to-destination 127.0.0.1:15353"
has_not tproxy "iptables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -j DNAT --to-destination 127.0.0.1:15353"
has_not tproxy "iptables -w 2 -t nat -A BETTBOX_TUN -d ::1/128 -j RETURN"
has tproxy "ip6tables -w 2 -t nat -N BETTBOX_TUN"
has tproxy "ip6tables -w 2 -t nat -A OUTPUT -j BETTBOX_TUN"
has tproxy "ip6tables -w 2 -t nat -A BETTBOX_TUN -m owner --uid-owner 10123 -j RETURN"
has tproxy "ip6tables -w 2 -t nat -A BETTBOX_TUN -m owner --uid-owner 0 -j RETURN"
has tproxy "ip6tables -w 2 -t nat -A BETTBOX_TUN -d ::1/128 -j RETURN"
has tproxy "ip6tables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 1-10122 -j DNAT --to-destination [::1]:15353"
has tproxy "ip6tables -w 2 -t nat -A BETTBOX_TUN -p tcp --dport 53 -m owner --uid-owner 1-10122 -j DNAT --to-destination [::1]:15353"
has tproxy "ip6tables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 10124-4294967294 -j DNAT --to-destination [::1]:15353"
has tproxy "ip6tables -w 2 -t nat -A BETTBOX_TUN -p tcp --dport 53 -m owner --uid-owner 10124-4294967294 -j DNAT --to-destination [::1]:15353"

# Hybrid already installs IPv4 DNS in the REDIRECT chain; it must only add the
# IPv6 chain here, and the ::1 guard must stay ahead of the DNAT rules.
run_mode hybrid
has_not hybrid "iptables -w 2 -t nat -N BETTBOX_TUN"
has hybrid "ip6tables -w 2 -t nat -N BETTBOX_TUN"
has hybrid "ip6tables -w 2 -t nat -A OUTPUT -j BETTBOX_TUN"
has hybrid "ip6tables -w 2 -t nat -A BETTBOX_TUN -d ::1/128 -j RETURN"
has hybrid "ip6tables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 1-10122 -j DNAT --to-destination [::1]:15353"
has hybrid "ip6tables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 10124-4294967294 -j DNAT --to-destination [::1]:15353"

# No relay address means no IPv6 chain at all.
run_mode nov6
has tproxy-nov6 "iptables -w 2 -t nat -N BETTBOX_TUN"
has_not tproxy-nov6 "ip6tables "

echo "test-root-dns6: all checks passed"
