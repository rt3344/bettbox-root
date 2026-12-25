#!/usr/bin/env bash
# Host regression for the TUN/TPROXY/hybrid IPv6 DNS DNAT chains.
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
name=$(basename "$0")
printf '%s %s\n' "$name" "$*" >> "$T2S_LOG"
# Replay accepted rules for -S so the all-ranges DNS verification sees them.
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
# Ordinary -C probes are "not present" so the builder adds its hook. DNS DNAT
# probes are answered from the -A lines that were actually accepted, so the
# kernel-verification path in install_dns_chain() can be exercised here too.
case " $* " in
  *" -C OUTPUT -j "*)
    # The chain hook is verified after it is installed; answer from the
    # accepted -A OUTPUT line so the normal path still reaches the DNAT rules.
    probe=$(printf '%s' "$*" | sed 's/ -C / -A /')
    if grep -Fqx -- "$name $probe" "$T2S_LOG"; then exit 0; fi
    exit 1
    ;;
  *" -C "*)
    case " $* " in
      *" --dport 53 "*" -j DNAT "*)
        probe=$(printf '%s' "$*" | sed 's/ -C / -A /')
        if grep -Fqx -- "$name $probe" "$T2S_LOG"; then exit 0; fi
        ;;
    esac
    exit 1
    ;;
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
# Capture-all also hijacks root-UID DNS; root UID 0 queries must not RETURN to
# the physical resolver in rule/global mode.
has_not tproxy "iptables -w 2 -t nat -A BETTBOX_TUN -m owner --uid-owner 0 -j RETURN"
has tproxy "iptables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 0 -j DNAT --to-destination 127.0.0.1:15353"
has tproxy "iptables -w 2 -t nat -A BETTBOX_TUN -p tcp --dport 53 -m owner --uid-owner 0 -j DNAT --to-destination 127.0.0.1:15353"
has tproxy "iptables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 1-10122 -j DNAT --to-destination 127.0.0.1:15353"
has tproxy "iptables -w 2 -t nat -A BETTBOX_TUN -p tcp --dport 53 -m owner --uid-owner 1-10122 -j DNAT --to-destination 127.0.0.1:15353"
has tproxy "iptables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 10124-4294967294 -j DNAT --to-destination 127.0.0.1:15353"
has tproxy "iptables -w 2 -t nat -A BETTBOX_TUN -p tcp --dport 53 -m owner --uid-owner 10124-4294967294 -j DNAT --to-destination 127.0.0.1:15353"
has_not tproxy "iptables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -j DNAT --to-destination 127.0.0.1:15353"
has_not tproxy "iptables -w 2 -t nat -A BETTBOX_TUN -d ::1/128 -j RETURN"
has tproxy "ip6tables -w 2 -t nat -N BETTBOX_TUN"
has tproxy "ip6tables -w 2 -t nat -A OUTPUT -j BETTBOX_TUN"
has tproxy "ip6tables -w 2 -t nat -A BETTBOX_TUN -m owner --uid-owner 10123 -j RETURN"
has_not tproxy "ip6tables -w 2 -t nat -A BETTBOX_TUN -m owner --uid-owner 0 -j RETURN"
has tproxy "ip6tables -w 2 -t nat -A BETTBOX_TUN -d ::1/128 -j RETURN"
has tproxy "ip6tables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 0 -j DNAT --to-destination [::1]:15353"
has tproxy "ip6tables -w 2 -t nat -A BETTBOX_TUN -p tcp --dport 53 -m owner --uid-owner 0 -j DNAT --to-destination [::1]:15353"
has tproxy "ip6tables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 1-10122 -j DNAT --to-destination [::1]:15353"
has tproxy "ip6tables -w 2 -t nat -A BETTBOX_TUN -p tcp --dport 53 -m owner --uid-owner 1-10122 -j DNAT --to-destination [::1]:15353"
has tproxy "ip6tables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 10124-4294967294 -j DNAT --to-destination [::1]:15353"
has tproxy "ip6tables -w 2 -t nat -A BETTBOX_TUN -p tcp --dport 53 -m owner --uid-owner 10124-4294967294 -j DNAT --to-destination [::1]:15353"

# Allow/deny modes keep the historical root exemption so only the selected
# apps' DNS queries enter the hijack.
run_mode allow
has allow "iptables -w 2 -t nat -A BETTBOX_TUN -m owner --uid-owner 0 -j RETURN"
has allow "ip6tables -w 2 -t nat -A BETTBOX_TUN -m owner --uid-owner 0 -j RETURN"
has_not allow "iptables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 0 -j DNAT"
has_not allow "ip6tables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 0 -j DNAT"
run_mode deny
has deny "iptables -w 2 -t nat -A BETTBOX_TUN -m owner --uid-owner 0 -j RETURN"
has deny "ip6tables -w 2 -t nat -A BETTBOX_TUN -m owner --uid-owner 0 -j RETURN"
has_not deny "iptables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 0 -j DNAT"
has_not deny "ip6tables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 0 -j DNAT"

# Hybrid already installs IPv4 DNS in the REDIRECT chain; it must only add the
# IPv6 chain here, and the ::1 guard must stay ahead of the DNAT rules.
run_mode hybrid
has_not hybrid "iptables -w 2 -t nat -N BETTBOX_TUN"
has hybrid "ip6tables -w 2 -t nat -N BETTBOX_TUN"
has hybrid "ip6tables -w 2 -t nat -A OUTPUT -j BETTBOX_TUN"
has_not hybrid "ip6tables -w 2 -t nat -A BETTBOX_TUN -m owner --uid-owner 0 -j RETURN"
has hybrid "ip6tables -w 2 -t nat -A BETTBOX_TUN -d ::1/128 -j RETURN"
has hybrid "ip6tables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 0 -j DNAT --to-destination [::1]:15353"
has hybrid "ip6tables -w 2 -t nat -A BETTBOX_TUN -p tcp --dport 53 -m owner --uid-owner 0 -j DNAT --to-destination [::1]:15353"
has hybrid "ip6tables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 1-10122 -j DNAT --to-destination [::1]:15353"
has hybrid "ip6tables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 10124-4294967294 -j DNAT --to-destination [::1]:15353"

# No relay address means no IPv6 chain at all.
run_mode nov6
has tproxy-nov6 "iptables -w 2 -t nat -N BETTBOX_TUN"
has_not tproxy-nov6 "ip6tables "

# The core may report only a dual-stack wildcard listener ("[::]:15353").
# Each chain must normalize it to its own family instead of passing the IPv6
# literal to IPv4 iptables, which fails with "Invalid address format" and
# silently black-holes DNS.
run_mode wildcard
has wildcard "iptables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 1-10122 -j DNAT --to-destination 127.0.0.1:15353"
has wildcard "iptables -w 2 -t nat -A BETTBOX_TUN -p tcp --dport 53 -m owner --uid-owner 10124-4294967294 -j DNAT --to-destination 127.0.0.1:15353"
has wildcard "ip6tables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 1-10122 -j DNAT --to-destination [::1]:15353"
has wildcard "ip6tables -w 2 -t nat -A BETTBOX_TUN -p tcp --dport 53 -m owner --uid-owner 10124-4294967294 -j DNAT --to-destination [::1]:15353"

# A v4-only listener must not produce an IPv6 chain pointing at a dead port.
run_mode v4only
has v4only "iptables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 1-10122 -j DNAT --to-destination 127.0.0.1:15353"
has_not v4only "ip6tables "

# root.41 device failure: the core reported a dual-stack wildcard and the
# IPv4 REDIRECT chain received the IPv6 literal, so every v4 DNAT failed with
# "Invalid address format" while the helper still logged dns=on.
run_mode redirwild
has redirwild "iptables -w 2 -t nat -A BETTBOX_REDIR -p udp --dport 53 -m owner --uid-owner 0 -j DNAT --to-destination 127.0.0.1:15353"
has redirwild "iptables -w 2 -t nat -A BETTBOX_REDIR -p tcp --dport 53 -m owner --uid-owner 0 -j DNAT --to-destination 127.0.0.1:15353"
has_not redirwild "iptables -w 2 -t nat -A BETTBOX_REDIR -m owner --uid-owner 0 -j RETURN"
has redirwild "iptables -w 2 -t nat -A BETTBOX_REDIR -p udp --dport 53 -m owner --uid-owner 1-10122 -j DNAT --to-destination 127.0.0.1:15353"
has redirwild "iptables -w 2 -t nat -A BETTBOX_REDIR -p tcp --dport 53 -m owner --uid-owner 10124-4294967294 -j DNAT --to-destination 127.0.0.1:15353"
has_not redirwild "iptables -w 2 -t nat -A BETTBOX_REDIR -p udp --dport 53 -m owner --uid-owner 1-10122 -j DNAT --to-destination [::]"

# TUN (ROOT) passes the in-tunnel fake DNS addresses from the core options
# without a port. root.42's strict host:port parser rejected both, so the TUN
# DNS chain was never installed and fake-IP / IPv6 DNS silently bypassed the
# proxy. The DNAT must keep the matched :53.
run_mode tun
has tun "iptables -w 2 -t nat -N BETTBOX_TUN"
has_not tun "iptables -w 2 -t nat -A BETTBOX_TUN -m owner --uid-owner 0 -j RETURN"
has tun "iptables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 0 -j DNAT --to-destination 198.51.100.2:53"
has tun "iptables -w 2 -t nat -A BETTBOX_TUN -p tcp --dport 53 -m owner --uid-owner 0 -j DNAT --to-destination 198.51.100.2:53"
has tun "iptables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 1-10122 -j DNAT --to-destination 198.51.100.2:53"
has tun "iptables -w 2 -t nat -A BETTBOX_TUN -p tcp --dport 53 -m owner --uid-owner 10124-4294967294 -j DNAT --to-destination 198.51.100.2:53"
has tun "ip6tables -w 2 -t nat -N BETTBOX_TUN"
has_not tun "ip6tables -w 2 -t nat -A BETTBOX_TUN -m owner --uid-owner 0 -j RETURN"
has tun "ip6tables -w 2 -t nat -A BETTBOX_TUN -d ::1/128 -j RETURN"
has tun "ip6tables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 0 -j DNAT --to-destination [fdfe:dcba:9876::2]:53"
has tun "ip6tables -w 2 -t nat -A BETTBOX_TUN -p tcp --dport 53 -m owner --uid-owner 0 -j DNAT --to-destination [fdfe:dcba:9876::2]:53"
has tun "ip6tables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 1-10122 -j DNAT --to-destination [fdfe:dcba:9876::2]:53"
has tun "ip6tables -w 2 -t nat -A BETTBOX_TUN -p tcp --dport 53 -m owner --uid-owner 10124-4294967294 -j DNAT --to-destination [fdfe:dcba:9876::2]:53"

# Bare/portless, bracketed, wildcard and cross-family forms.
T2S_LOG="$TMP/log" "$TMP/dns6-test" dest || fail dest "dns_destination checks failed"

echo "test-root-dns6: all checks passed"
