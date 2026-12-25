#!/usr/bin/env bash
# Host regression for ROOT-mode per-app access control.
#
# Two halves:
#   1. RootAccessRanges.kt (pure Kotlin) is compiled with kotlinc and checked
#      for allow/deny/all range arithmetic.
#   2. helper/tests/access-rules-test.c includes helper/root-tun.c and drives
#      the real rule builders against stub ip/iptables binaries.
#
# No device, root or network is needed. The Kotlin half runs against a
# patched checkout (BETTBOX_SRC, work/Bettbox-*, or the CI build tree).
set -euo pipefail

REPO_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
RANGES_REL=android/app/src/main/kotlin/com/appshub/bettbox/plugins/RootAccessRanges.kt
KOTLIN_TEST=$REPO_DIR/scripts/tests/RootAccessRangesTest.kt
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

fail() {
  echo "FAIL [$1]: $2" >&2
  [ -f "$TMP/log" ] && { echo "--- stub log ---" >&2; cat "$TMP/log" >&2; }
  exit 1
}

has() {
  grep -Fqx -- "$2" "$TMP/log" || fail "$1" "missing: $2"
}

has_fragment() {
  grep -Fq -- "$2" "$TMP/log" || fail "$1" "missing fragment: $2"
}

has_not_fragment() {
  if grep -Fq -- "$2" "$TMP/log"; then
    fail "$1" "unexpected fragment: $2"
  fi
}

err_has() {
  grep -Fq -- "$2" "$TMP/err" || fail "$1" "missing stderr: $2"
}

err_not_has() {
  if grep -Fq -- "$2" "$TMP/err"; then
    fail "$1" "unexpected stderr: $2"
  fi
}

# Assert the first occurrence of $2 appears before the first occurrence of $3.
# This distinguishes cleanup done by the failing guard itself from the final
# backend teardown, which would otherwise satisfy a plain "has" assertion.
before() {
  local first second
  first=$(grep -m1 -nF -- "$2" "$TMP/log" | cut -d: -f1)
  second=$(grep -m1 -nF -- "$3" "$TMP/log" | cut -d: -f1)
  if [ -z "$first" ] || [ -z "$second" ] || [ "$first" -ge "$second" ]; then
    fail "$1" "expected '$2' before '$3'"
  fi
}

json_has() {
  grep -Fq -- "$2" "$BPF_JSON" || fail "$1" "missing in bpf config: $2"
}

# ---------------------------------------------------------------- Kotlin half
if command -v kotlinc >/dev/null 2>&1; then
  SRC=${BETTBOX_SRC:-}
  if [ -z "$SRC" ]; then
    for candidate in "$REPO_DIR"/work/Bettbox-* "$REPO_DIR"/work/*/Bettbox-*; do
      if [ -f "$candidate/$RANGES_REL" ]; then
        SRC=$candidate
        break
      fi
    done
  fi
  if [ -z "$SRC" ] || [ ! -f "$SRC/$RANGES_REL" ]; then
    echo "test-root-access: patched source tree not found (run scripts/build.sh or set BETTBOX_SRC)" >&2
    exit 1
  fi
  kotlinc -include-runtime -d "$TMP/access-ranges-test.jar" \
    "$SRC/$RANGES_REL" "$KOTLIN_TEST"
  java -jar "$TMP/access-ranges-test.jar"
else
  echo "test-root-access: kotlinc not found; skipping Kotlin range regression" >&2
fi

# ------------------------------------------------------------------ C half
mkdir -p "$TMP/bin"
cat > "$TMP/bin/ip" <<'EOF'
#!/bin/sh
printf 'ip %s\n' "$*" >> "$T2S_LOG"
# Emulate the capture table's IPv6 default route so the fail-closed route
# probe sees the same state the real helper just installed.
case " $* " in
  *" -6 route show default table 100 "*)
    echo "default dev bbtun0 table 100"
    exit 0
    ;;
  *" route show default table 100 "*)
    # IPv4 probe; T2S_NO_V4_DEFAULT simulates a silently dropped replace.
    if [ "${T2S_NO_V4_DEFAULT:-0}" != 1 ]; then
      echo "default dev bbtun0 table 100"
    fi
    exit 0
    ;;
  *" -6 route show default table 1088 "*)
    # TPROXY policy route; a silently dropped add leaves it out of the table.
    if [ "${T2S_SILENT_TPROXY_ROUTE:-}" != 6 ]; then
      echo "local default dev lo table 1088"
    fi
    exit 0
    ;;
  *" route show default table 1088 "*)
    if [ "${T2S_SILENT_TPROXY_ROUTE:-}" != 4 ]; then
      echo "local default dev lo table 1088"
    fi
    exit 0
    ;;
  *" -6 rule show "*)
    # Answer policy probes from the rules this stub actually accepted.
    n=$(grep -c '^ip -6 rule add .*uidrange .*lookup 100$' "$T2S_LOG" 2>/dev/null || true)
    if [ "${T2S_NO_RULES:-0}" = 1 ]; then
      n=0
    fi
    i=0
    while [ "$i" -lt "$n" ]; do
      echo "890$i: from all iif lo uidrange 1-$i lookup 100"
      i=$((i + 1))
    done
    if [ "${T2S_SILENT_TPROXY_RULE:-}" != 6 ] &&
       grep -q '^ip -6 rule add pref 8831 fwmark 0x4b42/0xffff lookup 1088$' "$T2S_LOG" 2>/dev/null; then
      echo "8831: from all fwmark 0x4b42/0xffff lookup 1088"
    fi
    exit 0
    ;;
  *" rule show "*)
    n=$(grep -c '^ip rule add .*uidrange .*lookup 100$' "$T2S_LOG" 2>/dev/null || true)
    if [ "${T2S_NO_RULES:-0}" = 1 ]; then
      n=0
    fi
    i=0
    while [ "$i" -lt "$n" ]; do
      echo "890$i: from all iif lo uidrange 1-$i lookup 100"
      i=$((i + 1))
    done
    if [ "${T2S_SILENT_TPROXY_RULE:-}" != 4 ] &&
       grep -q '^ip rule add pref 8830 fwmark 0x4b42/0xffff lookup 1088$' "$T2S_LOG" 2>/dev/null; then
      echo "8830: from all fwmark 0x4b42/0xffff lookup 1088"
    fi
    exit 0
    ;;
esac
# Expand -batch so assertions keep seeing the individual rule lines.
case " $* " in
  *" -batch "*)
    family=""
    case " $* " in
      *" -6 "*) family="-6 " ;;
    esac
    for last; do :; done
    while IFS= read -r line; do
      [ -n "$line" ] && printf 'ip %s%s\n' "$family" "$line" >> "$T2S_LOG"
    done < "$last"
    ;;
esac
exit 0
EOF
cat > "$TMP/bin/iptables" <<'EOF'
#!/bin/sh
name=$(basename "$0")
# Simulate an iptables build that accepts a DNS DNAT rule without installing
# it: do not record the -A line, so the kernel -C probe cannot find it.
if [ -n "$T2S_SILENT_DNAT" ]; then
  case " $* " in
    *" -A "*" -j DNAT "*) exit 0 ;;
  esac
fi
# Drop only one captured range: a first-range-only probe still succeeds and
# leaves the rest of the access list sending :53 to the physical network.
if [ -n "${T2S_SILENT_DNAT_RANGE:-}" ]; then
  case " $* " in
    *" -A "*" --uid-owner $T2S_SILENT_DNAT_RANGE -j DNAT "*) exit 0 ;;
  esac
fi
# Simulate the DNS chain being created and filled, but the OUTPUT hook being
# accepted with exit 0 and never installed: the chain is unreachable.
if [ -n "$T2S_SILENT_HOOK" ]; then
  case " $* " in
    *" -A OUTPUT -j BETTBOX_TUN "*) exit 0 ;;
  esac
fi
# Simulate a filter chain that cannot be created or hooked. The commands are
# not recorded, so the builder's -C probes keep reporting the chain absent.
if [ -n "$T2S_NO_QUIC" ]; then
  case " $* " in
    *" BETTBOX_QUIC "*) exit 1 ;;
  esac
fi
if [ -n "$T2S_NO_V6_GUARD" ] && [ "$name" = "ip6tables" ]; then
  case " $* " in
    *" BETTBOX_TPROXY6 "*) exit 1 ;;
  esac
fi
if [ -n "$T2S_NO_REDIR6_GUARD" ] && [ "$name" = "ip6tables" ]; then
  case " $* " in
    *" BETTBOX_REDIR6 "*) exit 1 ;;
  esac
fi
# Accept a REDIRECT6 REJECT rule with exit 0 but do not record it: the
# kernel -C probe then reports it absent, after the hook and exemptions are up.
if [ -n "$T2S_SILENT_REDIR6_REJECT" ] && [ "$name" = "ip6tables" ]; then
  case " $* " in
    *" -A BETTBOX_REDIR6 "*" -j REJECT "*) exit 0 ;;
  esac
fi
if [ -n "$T2S_SILENT_REDIR6_DNS_TCP" ] && [ "$name" = "ip6tables" ]; then
  case " $* " in
    *" -A BETTBOX_REDIR6 -p tcp --dport 53 "*" -j REJECT "*) exit 0 ;;
  esac
fi
# Drop only one captured range's filter REJECT rules: the first-range probe
# still succeeds while that range keeps leaking QUIC / IPv6 outside the proxy.
if [ "$name" = "iptables" ] && [ -n "${T2S_SILENT_REJECT_RANGE:-}" ]; then
  case " $* " in
    *" -A "*" --uid-owner $T2S_SILENT_REJECT_RANGE -j REJECT "*) exit 0 ;;
  esac
fi
if [ "$name" = "ip6tables" ] && [ -n "${T2S_SILENT_REJECT_RANGE6:-}" ]; then
  case " $* " in
    *" -A "*" --uid-owner $T2S_SILENT_REJECT_RANGE6 -j REJECT "*) exit 0 ;;
  esac
fi
# Drop only one captured range's TCP REDIRECT: the first-range probe still
# succeeds while that range's TCP leaves the device unproxied.
if [ "$name" = "iptables" ] && [ -n "${T2S_SILENT_REDIRECT_RANGE:-}" ]; then
  case " $* " in
    *" -A "*" -p tcp "*" --uid-owner $T2S_SILENT_REDIRECT_RANGE -j REDIRECT "*) exit 0 ;;
  esac
fi
# Accept the DNS fallback MARK / tether fallback TPROXY rules with exit 0
# but never record them: the kernel -C probes must catch the silent drop.
if [ -n "$T2S_SILENT_DNS_MARK" ]; then
  case " $* " in
    *" -A BETTBOX_TPROXY "*" --dport 53 "*" -j MARK "*) exit 0 ;;
  esac
fi
# Drop only one captured range's fallback MARK: the first-range probe still
# succeeds while that range's :53 hits the LAN RETURN and leaves in plaintext.
if [ -n "${T2S_SILENT_DNS_MARK_RANGE:-}" ]; then
  case " $* " in
    *" -A BETTBOX_TPROXY "*" --dport 53 "*" --uid-owner $T2S_SILENT_DNS_MARK_RANGE -j MARK "*) exit 0 ;;
  esac
fi
# Drop only one captured range's general UDP MARK (no dport): the first-range
# probe still succeeds while that range's UDP leaves outside the listener.
if [ -n "${T2S_SILENT_UDP_MARK_RANGE:-}" ]; then
  case " $* " in
    *" -A BETTBOX_TPROXY "*" --uid-owner $T2S_SILENT_UDP_MARK_RANGE -j MARK "*)
      case " $* " in
        *" --dport "*) ;;
        *) exit 0 ;;
      esac
      ;;
  esac
fi
if [ -n "${T2S_SILENT_UDP_MARK6_RANGE:-}" ] && [ "$name" = "ip6tables" ]; then
  case " $* " in
    *" -A BETTBOX_TPROXY "*" --uid-owner $T2S_SILENT_UDP_MARK6_RANGE -j MARK "*)
      case " $* " in
        *" --dport "*) ;;
        *) exit 0 ;;
      esac
      ;;
  esac
fi
if [ -n "$T2S_SILENT_TETHER_DNS" ]; then
  case " $* " in
    *" -A BETTBOX_TETHER "*" --dport 53 -j TPROXY "*) exit 0 ;;
  esac
fi
# Drop one tether interface pattern's general TPROXY rule or DNS rule for a
# single family: the old first-pattern -C probe passed while that interface's
# clients left unproxied. Format: family:iface:proto:gen|dns
if [ -n "${T2S_SILENT_TETHER_RULE:-}" ]; then
  tvar=$T2S_SILENT_TETHER_RULE
  tfam=${tvar%%:*}; tvar=${tvar#*:}
  tiface=${tvar%%:*}; tvar=${tvar#*:}
  tproto=${tvar%%:*}; tkind=${tvar#*:}
  if [ "$name" = "$tfam" ]; then
    case " $* " in
      *" -A BETTBOX_TETHER -i $tiface -p $tproto -j TPROXY "*)
        [ "$tkind" = "gen" ] && exit 0 ;;
      *" -A BETTBOX_TETHER -i $tiface -p $tproto --dport 53 -j RETURN "*)
        [ "$tkind" = "dns" ] && exit 0 ;;
      *" -A BETTBOX_TETHER -i $tiface -p $tproto --dport 53 -j TPROXY "*)
        [ "$tkind" = "dns" ] && exit 0 ;;
    esac
  fi
fi
# Drop one tether interface pattern's DNS DNAT, INPUT ACCEPT or loopback
# DROP rule silently. The old guard probed only g_tether_patterns[0]'s DNAT
# and never looked at the INPUT rules at all. Format: iface:kind
if [ -n "${T2S_SILENT_TETHER_GUARD:-}" ]; then
  gvar=$T2S_SILENT_TETHER_GUARD
  giface=${gvar%%:*}
  gkind=${gvar#*:}
  if [ "$name" = "iptables" ]; then
    case " $* " in
      *" -A BETTBOX_TETHER_DNS -i $giface -p udp --dport 53 -j DNAT "*)
        [ "$gkind" = "dnat-udp" ] && exit 0 ;;
      *" -A BETTBOX_TETHER_DNS -i $giface -p tcp --dport 53 -j DNAT "*)
        [ "$gkind" = "dnat-tcp" ] && exit 0 ;;
      *" -A BETTBOX_TETHER_IN -i $giface -d "*" -p udp --dport "*" -j ACCEPT "*)
        [ "$gkind" = "accept-udp" ] && exit 0 ;;
      *" -A BETTBOX_TETHER_IN -i $giface -d "*" -p tcp --dport "*" -j ACCEPT "*)
        [ "$gkind" = "accept-tcp" ] && exit 0 ;;
      *" -A BETTBOX_TETHER_IN -i $giface -d 127.0.0.0/8 -j DROP "*)
        [ "$gkind" = "drop" ] && exit 0 ;;
    esac
  fi
fi
# Drop one tether MAC bypass rule silently (deny: that client's RETURN;
# allow: the single negated RETURN that sends unlisted clients direct).
# Format: name:mac
if [ -n "${T2S_SILENT_TETHER_MAC:-}" ]; then
  mvar=$T2S_SILENT_TETHER_MAC
  mname=${mvar%%:*}
  mmac=${mvar#*:}
  if [ "$name" = "$mname" ]; then
    case " $* " in
      *" -A BETTBOX_TETHER "*" --mac-source $mmac -j RETURN "*) exit 0 ;;
      *" -A BETTBOX_TETHER_DNS "*" --mac-source $mmac -j RETURN "*) exit 0 ;;
    esac
  fi
fi
# Accept the IPv6-only DNS reject in the TPROXY TCP guard with exit 0 but do
# not record it: the kernel -C probe must catch the silent drop.
if [ -n "$T2S_SILENT_TPROXY6_DNS" ] && [ "$name" = "ip6tables" ]; then
  case " $* " in
    *" -A BETTBOX_TPROXY6 -p tcp --dport 53 "*" -j REJECT "*) exit 0 ;;
  esac
fi
# Drop only one captured range's IPv6 TCP reject (generic or :53): the
# first-range probe still succeeds while that range keeps using IPv6 TCP.
if [ "$name" = "ip6tables" ] && [ -n "${T2S_SILENT_TPROXY6_REJECT_RANGE:-}" ]; then
  case " $* " in
    *" -A BETTBOX_TPROXY6 "*" --uid-owner $T2S_SILENT_TPROXY6_REJECT_RANGE -j REJECT "*)
      case " $* " in
        *" --dport "*) ;;
        *) exit 0 ;;
      esac
      ;;
  esac
fi
if [ "$name" = "ip6tables" ] && [ -n "${T2S_SILENT_TPROXY6_DNS_RANGE:-}" ]; then
  case " $* " in
    *" -A BETTBOX_TPROXY6 "*" --dport 53 "*" --uid-owner $T2S_SILENT_TPROXY6_DNS_RANGE -j REJECT "*) exit 0 ;;
  esac
fi
# Drop one protocol's PREROUTING TPROXY target silently. The old probes
# checked only IPv4 TCP and IPv6 UDP, so these two rules were never verified.
# Format: name:proto
if [ -n "${T2S_SILENT_TPROXY_PRE:-}" ]; then
  pvar=$T2S_SILENT_TPROXY_PRE
  pname=${pvar%%:*}
  pproto=${pvar#*:}
  if [ "$name" = "$pname" ]; then
    case " $* " in
      *" -A BETTBOX_TPROXY_PRE -p $pproto "*) exit 0 ;;
    esac
  fi
fi
printf '%s %s\n' "$name" "$*" >> "$T2S_LOG"
# Replay the chain's accepted rules for -S so the all-ranges DNS verification
# sees exactly what reached this fake kernel.
case " $* " in
  *" -S "*)
    chain=""
    table="nat"
    prev=""
    for arg; do
      [ "$prev" = "-S" ] && chain=$arg
      [ "$prev" = "-t" ] && table=$arg
      prev=$arg
    done
    [ -n "$chain" ] || exit 1
    grep -F -- "$name -w 2 -t $table -A $chain " "$T2S_LOG" 2>/dev/null |
      sed "s/^$name -w 2 -t $table //" |
      sed -E 's/--uid-owner ([0-9]+)-\1([[:space:]]|$)/--uid-owner \1\2/g' |
      sed -E 's/ -j TPROXY --on-port ([^ ]+) --tproxy-mark / -j TPROXY --on-port \1 --on-ip 0.0.0.0 --tproxy-mark /' |
      sed -E 's/ -i ([^ ]+) -d 127\.0\.0\.0\/8 -j DROP/ -d 127.0.0.0\/8 -i \1 -j DROP/' |
      # iptables-legacy stores --set-mark as --set-xmark with an all-ones
      # mask and lists that spelling. HyperOS does this on the real device;
      # the verifier must accept the numeric value, not the literal text.
      if [ -n "${T2S_MARK_MISMATCH:-}" ]; then
        sed -E 's/ -j MARK --set-mark [^ ]+/ -j MARK --set-xmark 0x4b43\/0xffffffff/'
      else
        sed -E 's/ -j MARK --set-mark ([^ ]+)/ -j MARK --set-xmark \1\/0xffffffff/'
      fi
    exit 0
    ;;
esac
# Answer every -C probe from the -A lines that were actually accepted: that is
# how the tests distinguish "rule added" from "exit 0 but dropped/unavailable".
# A missing rule still reports absent, so the builder adds its rule.
case " $* " in
  *" -C "*)
    probe=$(printf '%s' "$*" | sed 's/ -C / -A /')
    if grep -Fqx -- "$name $probe" "$T2S_LOG"; then exit 0; fi
    # A chain hooked with `-I <builtin> 1` is still present for `-C <builtin>`.
    probe=$(printf '%s' "$*" | sed 's/ -C / -I /; s/ -j / 1 -j /')
    if grep -Fqx -- "$name $probe" "$T2S_LOG"; then exit 0; fi
    exit 1
    ;;
esac
# A kernel without the ip6tables nat table: keep logging the attempt so the
# test can still see which chain was tried, then fail the command.
if [ -n "$T2S_NO_V6_NAT" ] && [ "$name" = "ip6tables" ]; then
  case " $* " in
    *" -t nat "*) exit 1 ;;
  esac
fi
exit 0
EOF
cat > "$TMP/bin/iptables-restore" <<'EOF'
#!/bin/sh
# Replay the restore file as the equivalent single iptables commands so the
# access-rule assertions stay independent of the batching strategy.
name=$(basename "$0")
name=${name%-restore}
case " $name " in
  *" ip6tables "*)
    if [ -n "$T2S_NO_V6_NAT" ]; then exit 1; fi
    ;;
esac
table=""
for last; do :; done
while IFS= read -r line; do
  case "$line" in
    \**) table=${line#\*} ;;
    COMMIT) ;;
    *)
      # Simulate a DNAT rule accepted with exit 0 but not installed: skip the
      # replay so the -C probe above reports it absent.
      if [ -n "$T2S_SILENT_DNAT" ]; then
        case "$line" in
          *" -j DNAT "*) continue ;;
        esac
      fi
      if [ -n "${T2S_SILENT_DNAT_RANGE:-}" ]; then
        case "$line" in
          *" --uid-owner $T2S_SILENT_DNAT_RANGE -j DNAT "*) continue ;;
        esac
      fi
      # Simulate a filter chain that cannot be created or hooked: the batch
      # still exits 0 but none of its rules reach the kernel.
      if [ -n "$T2S_NO_QUIC" ]; then
        case "$line" in
          *" BETTBOX_QUIC "*) continue ;;
        esac
      fi
      if [ -n "$T2S_NO_REDIR6_GUARD" ]; then
        case "$line" in
          *" BETTBOX_REDIR6 "*) continue ;;
        esac
      fi
      if [ -n "$T2S_SILENT_REDIR6_REJECT" ]; then
        case " $line " in
          *"BETTBOX_REDIR6"*" -j REJECT "*) continue ;;
        esac
      fi
      if [ -n "$T2S_SILENT_REDIR6_DNS_TCP" ]; then
        case " $line " in
          *" -A BETTBOX_REDIR6 -p tcp --dport 53 "*" -j REJECT "*) continue ;;
        esac
      fi
      if [ "$name" = "iptables" ] && [ -n "${T2S_SILENT_REJECT_RANGE:-}" ]; then
        case " $line " in
          *" --uid-owner $T2S_SILENT_REJECT_RANGE -j REJECT "*) continue ;;
        esac
      fi
      if [ "$name" = "ip6tables" ] && [ -n "${T2S_SILENT_REJECT_RANGE6:-}" ]; then
        case " $line " in
          *" --uid-owner $T2S_SILENT_REJECT_RANGE6 -j REJECT "*) continue ;;
        esac
      fi
      if [ "$name" = "iptables" ] && [ -n "${T2S_SILENT_REDIRECT_RANGE:-}" ]; then
        case " $line " in
          *" -p tcp "*" --uid-owner $T2S_SILENT_REDIRECT_RANGE -j REDIRECT "*) continue ;;
        esac
      fi
      if [ -n "$T2S_SILENT_DNS_MARK" ]; then
        case "$line" in
          *" BETTBOX_TPROXY "*" --dport 53 "*" -j MARK "*) continue ;;
        esac
      fi
      if [ -n "${T2S_SILENT_DNS_MARK_RANGE:-}" ]; then
        case "$line" in
          *" BETTBOX_TPROXY "*" --dport 53 "*" --uid-owner $T2S_SILENT_DNS_MARK_RANGE -j MARK "*) continue ;;
        esac
      fi
      if [ -n "${T2S_SILENT_UDP_MARK_RANGE:-}" ]; then
        case "$line" in
          *" BETTBOX_TPROXY "*" --uid-owner $T2S_SILENT_UDP_MARK_RANGE -j MARK "*)
            case "$line" in
              *" --dport "*) ;;
              *) continue ;;
            esac
            ;;
        esac
      fi
      if [ -n "${T2S_SILENT_UDP_MARK6_RANGE:-}" ] && [ "$name" = "ip6tables" ]; then
        case "$line" in
          *" BETTBOX_TPROXY "*" --uid-owner $T2S_SILENT_UDP_MARK6_RANGE -j MARK "*)
            case "$line" in
              *" --dport "*) ;;
              *) continue ;;
            esac
            ;;
        esac
      fi
      if [ -n "$T2S_SILENT_TETHER_DNS" ]; then
        case "$line" in
          *" BETTBOX_TETHER "*" --dport 53 -j TPROXY "*) continue ;;
        esac
      fi
      if [ -n "${T2S_SILENT_TETHER_RULE:-}" ]; then
        tvar=$T2S_SILENT_TETHER_RULE
        tfam=${tvar%%:*}; tvar=${tvar#*:}
        tiface=${tvar%%:*}; tvar=${tvar#*:}
        tproto=${tvar%%:*}; tkind=${tvar#*:}
        if [ "$name" = "$tfam" ]; then
          case " $line " in
            *" BETTBOX_TETHER -i $tiface -p $tproto -j TPROXY "*)
              [ "$tkind" = "gen" ] && continue ;;
            *" BETTBOX_TETHER -i $tiface -p $tproto --dport 53 -j RETURN "*)
              [ "$tkind" = "dns" ] && continue ;;
            *" BETTBOX_TETHER -i $tiface -p $tproto --dport 53 -j TPROXY "*)
              [ "$tkind" = "dns" ] && continue ;;
          esac
        fi
      fi
      if [ -n "$T2S_SILENT_TPROXY6_DNS" ]; then
        case " $line " in
          *BETTBOX_TPROXY6*"--dport 53"*" -j REJECT "*) continue ;;
        esac
      fi
      if [ "$name" = "ip6tables" ] && [ -n "${T2S_SILENT_TPROXY6_REJECT_RANGE:-}" ]; then
        case " $line " in
          *" BETTBOX_TPROXY6 "*" --uid-owner $T2S_SILENT_TPROXY6_REJECT_RANGE -j REJECT "*)
            case " $line " in
              *" --dport "*) ;;
              *) continue ;;
            esac
            ;;
        esac
      fi
      if [ "$name" = "ip6tables" ] && [ -n "${T2S_SILENT_TPROXY6_DNS_RANGE:-}" ]; then
        case " $line " in
          *" BETTBOX_TPROXY6 "*" --dport 53 "*" --uid-owner $T2S_SILENT_TPROXY6_DNS_RANGE -j REJECT "*) continue ;;
        esac
      fi
      printf '%s -w 2 -t %s %s\n' "$name" "$table" "$line" >> "$T2S_LOG"
      ;;
  esac
done < "$last"
exit 0
EOF
chmod +x "$TMP/bin/ip" "$TMP/bin/iptables" "$TMP/bin/iptables-restore"
ln -s iptables "$TMP/bin/ip6tables"
ln -s iptables-restore "$TMP/bin/ip6tables-restore"

command -v cc >/dev/null || {
  echo "test-root-access: cc is required" >&2
  exit 1
}
cc -O0 "-DIP_PATH=\"$TMP/bin/ip\"" \
  "-DIPV6_ADDR_PATH=\"$TMP/if_inet6\"" \
  -o "$TMP/access-test" "$REPO_DIR/helper/tests/access-rules-test.c" \
  2> "$TMP/cc.log" || {
  cat "$TMP/cc.log" >&2
  echo "test-root-access: compile failed" >&2
  exit 1
}

run_mode() {
  : > "$TMP/log"
  : > "$TMP/err"
  if ! T2S_LOG="$TMP/log" PATH="$TMP/bin:$PATH" \
      "$TMP/access-test" "$1" > "$TMP/bpf-path" 2> "$TMP/err"; then
    cat "$TMP/err" >&2
    fail "$1" "access-test rejected the case"
  fi
  BPF_JSON=$(tail -n1 "$TMP/bpf-path")
  [ -f "$BPF_JSON" ] || fail "$1" "bpf config not written"
}

# ------------------------------------------------------------ allow mode
run_mode allow
has allow "ip rule add pref 8900 iif lo uidrange 10101-10101 lookup 100"
has allow "ip rule add pref 8901 iif lo uidrange 10103-10103 lookup 100"
has allow "ip -6 rule add pref 8900 iif lo uidrange 10101-10101 lookup 100"
has allow "ip -6 rule add pref 8901 iif lo uidrange 10103-10103 lookup 100"
has allow "iptables -w 2 -t nat -A BETTBOX_REDIR -p tcp -m owner --uid-owner 10101-10101 -j REDIRECT --to-ports 7892"
has allow "iptables -w 2 -t nat -A BETTBOX_REDIR -p tcp -m owner --uid-owner 10103-10103 -j REDIRECT --to-ports 7892"
has allow "iptables -w 2 -t nat -A BETTBOX_REDIR -p udp --dport 53 -m owner --uid-owner 10101-10101 -j DNAT --to-destination 127.0.0.1:15353"
has allow "iptables -w 2 -t nat -A BETTBOX_REDIR -p tcp --dport 53 -m owner --uid-owner 10103-10103 -j DNAT --to-destination 127.0.0.1:15353"
has allow "iptables -w 2 -t mangle -A BETTBOX_TPROXY -p udp -m owner --uid-owner 10103-10103 -j MARK --set-mark 0x4b42"
has allow "ip6tables -w 2 -t mangle -A BETTBOX_TPROXY -p udp -m owner --uid-owner 10101-10101 -j MARK --set-mark 0x4b42"
has allow "iptables -w 2 -t mangle -S BETTBOX_TPROXY"
has allow "ip6tables -w 2 -t mangle -S BETTBOX_TPROXY"
has allow "ip6tables -w 2 -t mangle -A BETTBOX_TPROXY -p udp --dport 53 -j RETURN"
has allow "ip6tables -w 2 -t mangle -A BETTBOX_TPROXY -p tcp --dport 53 -j RETURN"
has allow "ip6tables -w 2 -t filter -N BETTBOX_TPROXY6"
has allow "ip6tables -w 2 -t filter -A OUTPUT -j BETTBOX_TPROXY6"
has allow "ip6tables -w 2 -t filter -A BETTBOX_TPROXY6 -p tcp -m owner --uid-owner 10101-10101 -j REJECT"
# With the IPv6 DNS DNAT active, the generic TCP reject is enough; the
# DNS-specific fallback must not be installed (the DNAT maps :53 to ::1,
# which the loopback RETURN allows).
has_not_fragment allow "BETTBOX_TPROXY6 -p tcp --dport 53"
has allow "iptables -w 2 -t mangle -N BETTBOX_TPROXY_PRE"
has allow "iptables -w 2 -t mangle -I PREROUTING 1 -j BETTBOX_TPROXY_PRE"
has allow "iptables -w 2 -t mangle -A BETTBOX_TPROXY_PRE -p tcp -m mark --mark 0x4b42/0xffff -j TPROXY --on-port 7895 --tproxy-mark 0x4b42/0xffff"
has allow "iptables -w 2 -t mangle -A BETTBOX_TPROXY_PRE -p udp -m mark --mark 0x4b42/0xffff -j TPROXY --on-port 7895 --tproxy-mark 0x4b42/0xffff"
has allow "ip6tables -w 2 -t mangle -N BETTBOX_TPROXY_PRE"
has allow "ip6tables -w 2 -t mangle -I PREROUTING 1 -j BETTBOX_TPROXY_PRE"
has allow "ip6tables -w 2 -t mangle -A BETTBOX_TPROXY_PRE -p tcp -m mark --mark 0x4b42/0xffff -j TPROXY --on-port 7895 --tproxy-mark 0x4b42/0xffff"
has allow "ip6tables -w 2 -t mangle -A BETTBOX_TPROXY_PRE -p udp -m mark --mark 0x4b42/0xffff -j TPROXY --on-port 7895 --tproxy-mark 0x4b42/0xffff"
has allow "iptables -w 2 -t mangle -D PREROUTING -j BETTBOX_TPROXY_PRE"
has allow "iptables -w 2 -t mangle -X BETTBOX_TPROXY_PRE"
has allow "ip6tables -w 2 -t mangle -D PREROUTING -j BETTBOX_TPROXY_PRE"
has allow "ip6tables -w 2 -t mangle -X BETTBOX_TPROXY_PRE"
has allow "ip6tables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 10103-10103 -j DNAT --to-destination [::1]:15353"
has allow "iptables -w 2 -t mangle -I PREROUTING 1 -j BETTBOX_TETHER"
has allow "iptables -w 2 -t mangle -A BETTBOX_TETHER -i ap+ -p tcp -j TPROXY --on-port 7896 --tproxy-mark 0x5442/0xffff"
has allow "iptables -w 2 -t mangle -A BETTBOX_TETHER -i ap+ -p udp --dport 53 -j RETURN"
has allow "iptables -w 2 -t mangle -A BETTBOX_TETHER -i usb+ -d 192.168.0.0/16 -j RETURN"
has allow "ip6tables -w 2 -t mangle -A BETTBOX_TETHER -i rndis+ -p tcp -j TPROXY --on-port 7896 --tproxy-mark 0x5442/0xffff"
has allow "iptables -w 2 -t mangle -A BETTBOX_TETHER -m mac --mac-source 02:11:22:33:44:55 -j RETURN"
has allow "ip6tables -w 2 -t mangle -A BETTBOX_TETHER -m mac --mac-source 02:11:22:33:44:55 -j RETURN"
has allow "iptables -w 2 -t mangle -A BETTBOX_TETHER -m mac ! --mac-source 02:11:22:33:44:66 -m mac ! --mac-source 02:11:22:33:44:77 -j RETURN"
has allow "ip6tables -w 2 -t mangle -A BETTBOX_TETHER -m mac ! --mac-source 02:11:22:33:44:66 -m mac ! --mac-source 02:11:22:33:44:77 -j RETURN"
has allow "iptables -w 2 -t nat -A BETTBOX_TETHER_DNS -m mac --mac-source 02:11:22:33:44:55 -j RETURN"
has allow "iptables -w 2 -t nat -A BETTBOX_TETHER_DNS -m mac ! --mac-source 02:11:22:33:44:66 -m mac ! --mac-source 02:11:22:33:44:77 -j RETURN"
has allow "iptables -w 2 -t nat -I PREROUTING 1 -j BETTBOX_TETHER_DNS"
has allow "iptables -w 2 -t nat -A BETTBOX_TETHER_DNS -i ap+ -p udp --dport 53 -j DNAT --to-destination 127.0.0.1:15353"
has allow "iptables -w 2 -t filter -I INPUT 1 -j BETTBOX_TETHER_IN"
has allow "iptables -w 2 -t filter -A BETTBOX_TETHER_IN -i ap+ -d 127.0.0.1/32 -p udp --dport 15353 -j ACCEPT"
has allow "iptables -w 2 -t filter -A BETTBOX_TETHER_IN -i ap+ -d 127.0.0.0/8 -j DROP"
has allow "ip rule add pref 8840 fwmark 0x5442/0xffff lookup 1089"
has allow "ip -6 rule add pref 8841 fwmark 0x5442/0xffff lookup 1089"
has allow "ip route add local default dev lo table 1089"
has allow "ip -6 route add local default dev lo table 1089"
has allow "ip rule del pref 8840"
has allow "ip -6 rule del pref 8841"
has allow "ip route flush table 1089"
has allow "iptables -w 2 -t mangle -D PREROUTING -j BETTBOX_TETHER"
has allow "iptables -w 2 -t nat -D PREROUTING -j BETTBOX_TETHER_DNS"
has allow "iptables -w 2 -t filter -D INPUT -j BETTBOX_TETHER_IN"

# Every local capture path must return LAN destinations before its proxy
# rules: a selected app talking to a NAS, printer or router on the same
# Wi-Fi has to stay direct instead of being sent to the core.
for cidr in 10.0.0.0/8 100.64.0.0/10 127.0.0.0/8 169.254.0.0/16 \
            172.16.0.0/12 192.168.0.0/16 224.0.0.0/4 240.0.0.0/4; do
  has allow "iptables -w 2 -t nat -A BETTBOX_REDIR -d $cidr -j RETURN"
  has allow "iptables -w 2 -t mangle -A BETTBOX_TPROXY -d $cidr -j RETURN"
  has allow "iptables -w 2 -t mangle -A BETTBOX_TETHER -i usb+ -d $cidr -j RETURN"
done
for cidr in ::1/128 fe80::/10 fc00::/7 ff00::/8; do
  has allow "ip6tables -w 2 -t mangle -A BETTBOX_TPROXY -d $cidr -j RETURN"
  has allow "ip6tables -w 2 -t mangle -A BETTBOX_TETHER -i rndis+ -d $cidr -j RETURN"
done
before allow "iptables -w 2 -t nat -A BETTBOX_REDIR -d 192.168.0.0/16 -j RETURN" "iptables -w 2 -t nat -A BETTBOX_REDIR -p tcp -m owner --uid-owner 10101-10101 -j REDIRECT --to-ports 7892"
before allow "iptables -w 2 -t mangle -A BETTBOX_TPROXY -d 192.168.0.0/16 -j RETURN" "iptables -w 2 -t mangle -A BETTBOX_TPROXY -p udp -m owner --uid-owner 10103-10103 -j MARK --set-mark 0x4b42"
# DNS hijack must win over the LAN RETURN: Android resolves through the
# router (a LAN address), and a RETURN installed first would send :53 direct,
# bypassing fake-IP and every domain rule. Both DNS DNATs precede it.
before allow "iptables -w 2 -t nat -A BETTBOX_REDIR -p udp --dport 53 -m owner --uid-owner 10101-10101 -j DNAT --to-destination 127.0.0.1:15353" "iptables -w 2 -t nat -A BETTBOX_REDIR -d 192.168.0.0/16 -j RETURN"
before allow "iptables -w 2 -t nat -A BETTBOX_REDIR -p tcp --dport 53 -m owner --uid-owner 10103-10103 -j DNAT --to-destination 127.0.0.1:15353" "iptables -w 2 -t nat -A BETTBOX_REDIR -d 192.168.0.0/16 -j RETURN"
# DNS-specific handling must precede the LAN RETURN: when the DNAT is
# active the query is handed to it, and when the DNAT is missing the query
# has to stay in the local capture path instead of leaking to the router.
before allow "iptables -w 2 -t mangle -A BETTBOX_TPROXY -p udp --dport 53 -j RETURN" "iptables -w 2 -t mangle -A BETTBOX_TPROXY -d 192.168.0.0/16 -j RETURN"
before allow "ip6tables -w 2 -t mangle -A BETTBOX_TPROXY -p udp --dport 53 -j RETURN" "ip6tables -w 2 -t mangle -A BETTBOX_TPROXY -d ::1/128 -j RETURN"
before allow "iptables -w 2 -t mangle -A BETTBOX_TETHER -i ap+ -p udp --dport 53 -j RETURN" "iptables -w 2 -t mangle -A BETTBOX_TETHER -i ap+ -d 192.168.0.0/16 -j RETURN"
before allow "ip6tables -w 2 -t mangle -A BETTBOX_TETHER -i ap+ -p udp --dport 53 -j TPROXY --on-port 7896 --tproxy-mark 0x5442/0xffff" "ip6tables -w 2 -t mangle -A BETTBOX_TETHER -i ap+ -d ::1/128 -j RETURN"
has_not_fragment allow "BETTBOX_TETHER -i wlan+"
has_not_fragment allow "iptables -w 2 -t nat -A BETTBOX_REDIR -p tcp -j REDIRECT"
has_not_fragment allow "iptables -w 2 -t mangle -A BETTBOX_TPROXY -p tcp -j MARK"
has_not_fragment allow "BETTBOX_TUN -p udp --dport 53 -j DNAT --to-destination 127.0.0.1:15353"
has allow "ip rule del pref 8900"
has allow "ip rule del pref 8901"
has allow "ip -6 rule del pref 8901"
json_has allow '"mode": 1'
json_has allow '"uids": [10101, 10103]'
json_has allow '"bypassUids": [10123]'
json_has allow '"bypassPrivateCidrsV4": ["10.0.0.0/8", "100.64.0.0/10", "127.0.0.0/8", "169.254.0.0/16", "172.16.0.0/12", "192.168.0.0/16", "224.0.0.0/4", "240.0.0.0/4"]'
json_has allow '"bypassPrivateCidrsV6": ["::1/128", "fe80::/10", "fc00::/7", "ff00::/8"]'

# ------------------------------------------------------------- deny mode
run_mode deny
has deny "ip rule add pref 8900 iif lo uidrange 1-10100 lookup 100"
has deny "ip rule add pref 8903 iif lo uidrange 10124-4294967294 lookup 100"
has deny "iptables -w 2 -t nat -A BETTBOX_REDIR -p tcp -m owner --uid-owner 10110-10122 -j REDIRECT --to-ports 7892"
has deny "iptables -w 2 -t mangle -A BETTBOX_TPROXY -p udp -m owner --uid-owner 10124-4294967294 -j MARK --set-mark 0x4b42"
has_not_fragment deny '--uid-owner 10122-10124'
has deny "ip rule del pref 8903"
json_has deny '"mode": 0'
json_has deny '"uids": [10101, 10109]'
json_has deny '"bypassUids": [10123]'

# ------------------------------------------------------------ all mode
# Capture-all includes root-UID DNS (UID 0 is not in access-ranges). In pure
# REDIRECT the root RETURN at the top of BETTBOX_REDIR must be replaced by
# explicit UID 0 DNAT rules, otherwise resolver queries from netd/Play bypass
# fake-IP while every other UID is captured.
run_mode all
has all "iptables -w 2 -t nat -A BETTBOX_REDIR -p udp --dport 53 -m owner --uid-owner 0 -j DNAT --to-destination 127.0.0.1:15353"
has all "iptables -w 2 -t nat -A BETTBOX_REDIR -p tcp --dport 53 -m owner --uid-owner 0 -j DNAT --to-destination 127.0.0.1:15353"
has_not_fragment all "BETTBOX_REDIR -m owner --uid-owner 0 -j RETURN"

# ------------------------------------------- allow mode, empty selection
run_mode empty
if grep -Fq -- "uidrange" "$TMP/log"; then
  fail empty "empty whitelist installed a capture rule"
fi
has_not_fragment empty "-j REDIRECT --to-ports 7892"
has_not_fragment empty "BETTBOX_TUN -p udp --dport 53 -j DNAT --to-destination"
has_not_fragment empty "-j MARK --set-mark"
has_not_fragment empty "rule del pref 890"
json_has empty '"mode": 1'
json_has empty '"uids": []'
json_has empty '"bypassUids": [10123]'

# ------------------------------------------- kernel without ip6tables nat
# The IPv6 DNS DNAT chain cannot be installed. UDP/53 must then stay inside
# the TPROXY capture path (marked, proxied by hev) instead of returning to
# the physical network, where it would leak the query. IPv4 DNS keeps its
# REDIRECT-chain DNAT.
run_mode nonat
has nonat "ip6tables -w 2 -t nat -N BETTBOX_TUN"
has_not_fragment nonat "ip6tables -w 2 -t mangle -A BETTBOX_TPROXY -p udp --dport 53 -j RETURN"
has_not_fragment nonat "ip6tables -w 2 -t mangle -A BETTBOX_TPROXY -p tcp --dport 53 -j RETURN"
has nonat "iptables -w 2 -t mangle -A BETTBOX_TPROXY -p udp --dport 53 -j RETURN"
has nonat "ip6tables -w 2 -t mangle -A BETTBOX_TPROXY -p udp -m owner --uid-owner 10101-10101 -j MARK --set-mark 0x4b42"
before nonat "iptables -w 2 -t mangle -A BETTBOX_TPROXY -p udp --dport 53 -j RETURN" "iptables -w 2 -t mangle -A BETTBOX_TPROXY -d 192.168.0.0/16 -j RETURN"
before nonat "ip6tables -w 2 -t mangle -A BETTBOX_TPROXY -p udp --dport 53 -m owner --uid-owner 10101-10101 -j MARK --set-mark 0x4b42" "ip6tables -w 2 -t mangle -A BETTBOX_TPROXY -d ::1/128 -j RETURN"
has nonat "iptables -w 2 -t nat -A BETTBOX_REDIR -p udp --dport 53 -m owner --uid-owner 10101-10101 -j DNAT --to-destination 127.0.0.1:15353"
# Without the IPv6 DNS DNAT, captured TCP/53 must be rejected ahead of the
# link-local/ULA RETURNs; the generic TCP reject stays after them so direct
# LAN services still work.
has nonat "ip6tables -w 2 -t filter -A BETTBOX_TPROXY6 -p tcp --dport 53 -m owner --uid-owner 10101-10101 -j REJECT"
has nonat "ip6tables -w 2 -t filter -S BETTBOX_TPROXY6"
before nonat "ip6tables -w 2 -t filter -A BETTBOX_TPROXY6 -p tcp --dport 53 -m owner --uid-owner 10101-10101 -j REJECT" "ip6tables -w 2 -t filter -A BETTBOX_TPROXY6 -d fe80::/10 -j RETURN"
before nonat "ip6tables -w 2 -t filter -A BETTBOX_TPROXY6 -p tcp --dport 53 -m owner --uid-owner 10101-10101 -j REJECT" "ip6tables -w 2 -t filter -A BETTBOX_TPROXY6 -d fc00::/7 -j RETURN"
before nonat "ip6tables -w 2 -t filter -A BETTBOX_TPROXY6 -d fe80::/10 -j RETURN" "ip6tables -w 2 -t filter -A BETTBOX_TPROXY6 -p tcp -m owner --uid-owner 10101-10101 -j REJECT"

# ------------------------------------------- core DNS listener unavailable
# waitForDnsListen() timed out, so the app passes empty DNS strings. Neither
# the IPv4 REDIRECT DNAT nor the IPv6 relay chain exists; UDP/53 must stay
# marked in TPROXY (hev proxies it) instead of returning to the physical
# network, which would leak the query in plaintext.
run_mode nodns
has nodns "iptables -w 2 -t mangle -A BETTBOX_TPROXY -p udp -m owner --uid-owner 10101-10101 -j MARK --set-mark 0x4b42"
has nodns "ip6tables -w 2 -t mangle -A BETTBOX_TPROXY -p udp -m owner --uid-owner 10101-10101 -j MARK --set-mark 0x4b42"
has_not_fragment nodns "iptables -w 2 -t mangle -A BETTBOX_TPROXY -p udp --dport 53 -j RETURN"
has_not_fragment nodns "iptables -w 2 -t mangle -A BETTBOX_TPROXY -p tcp --dport 53 -j RETURN"
has_not_fragment nodns "ip6tables -w 2 -t mangle -A BETTBOX_TPROXY -p udp --dport 53 -j RETURN"
has_not_fragment nodns "iptables -w 2 -t nat -A BETTBOX_REDIR -p udp --dport 53"
has_not_fragment nodns "ip6tables -w 2 -t nat -N BETTBOX_TUN"
# The fallback MUST be installed ahead of the LAN RETURNs: the router is a
# LAN destination, so a RETURN first would send DNS straight to the LAN
# instead of marking/proxying it.
before nodns "iptables -w 2 -t mangle -A BETTBOX_TPROXY -p udp --dport 53 -m owner --uid-owner 10101-10101 -j MARK --set-mark 0x4b42" "iptables -w 2 -t mangle -A BETTBOX_TPROXY -d 192.168.0.0/16 -j RETURN"
before nodns "ip6tables -w 2 -t mangle -A BETTBOX_TPROXY -p udp --dport 53 -m owner --uid-owner 10101-10101 -j MARK --set-mark 0x4b42" "ip6tables -w 2 -t mangle -A BETTBOX_TPROXY -d ::1/128 -j RETURN"
# Conversely, the tether backend always receives a usable listener in the
# default scenarios, so its fallback is covered by tetherdnsdown below.

# ---------------------------------- fallback DNS marks silently dropped
# The DNS fallback MARK rules are accepted with exit 0 but never reach the
# kernel. The chain listing must catch it and refuse TPROXY instead of
# trusting exit codes and letting the LAN RETURN carry :53 out.
run_mode tproxysilentdns
err_has tproxysilentdns "fallback DNS MARK verification failed (family=4 chain=BETTBOX_TPROXY range=10101-10101"
err_has tproxysilentdns "cannot mark IPv4 fallback DNS ahead of the LAN bypass"
has tproxysilentdns "iptables -w 2 -t mangle -S BETTBOX_TPROXY"
has tproxysilentdns "ip6tables -w 2 -t mangle -S BETTBOX_TPROXY"

# -------------------------- the capture mark itself was rewritten
# iptables-legacy lists `--set-mark 0x4b42` as
# `--set-xmark 0x4b42/0xffffffff`; that is the same rule and must pass. A
# different mark is not the capture mark and must still be rejected.
T2S_MARK_MISMATCH=1 run_mode markmismatch
err_has markmismatch "UDP MARK verification failed (family=4 chain=BETTBOX_TPROXY range=10101-10101"
err_has markmismatch "TPROXY rule verification failed"
has markmismatch "iptables -w 2 -t mangle -S BETTBOX_TPROXY"

# ------------------ one range's fallback DNS MARK silently dropped (TPROXY)
# Only the second captured range's MARK is missing from the mangle chain. The
# old first-range -C probe passed and that app's :53 hit the LAN RETURN and
# left in plaintext; the chain listing must reject the backend.
run_mode tproxydnsrange
err_has tproxydnsrange "fallback DNS MARK verification failed (family=4 chain=BETTBOX_TPROXY range=10103-10103"
err_has tproxydnsrange "cannot mark IPv4 fallback DNS ahead of the LAN bypass"
has tproxydnsrange "iptables -w 2 -t mangle -S BETTBOX_TPROXY"
has_not_fragment tproxydnsrange "iptables -w 2 -t mangle -A BETTBOX_TPROXY -p udp --dport 53 -m owner --uid-owner 10103-10103 -j MARK --set-mark 0x4b42"

# ------------------ one range's main UDP MARK silently dropped (TPROXY)
# The old probe only asked for the first IPv4 range. A later range accepted
# with exit 0 and silently dropped still passed, and that app's UDP left
# outside the transparent listener while the backend started.
run_mode tproxyudprange
err_has tproxyudprange "UDP MARK verification failed (family=4 chain=BETTBOX_TPROXY range=10103-10103"
err_has tproxyudprange "TPROXY rule verification failed"
has tproxyudprange "iptables -w 2 -t mangle -S BETTBOX_TPROXY"
has_not_fragment tproxyudprange "iptables -w 2 -t mangle -A BETTBOX_TPROXY -p udp -m owner --uid-owner 10103-10103 -j MARK --set-mark 0x4b42"

# ------------------ one range's IPv6 UDP MARK silently dropped (TPROXY)
# The old check never looked at IPv6 at all. A missing IPv6 mark let that
# range's IPv6 UDP bypass the tunnel while the backend still started.
run_mode tproxyudp6range
err_has tproxyudp6range "UDP MARK verification failed (family=6 chain=BETTBOX_TPROXY range=10103-10103"
err_has tproxyudp6range "TPROXY rule verification failed"
has tproxyudp6range "ip6tables -w 2 -t mangle -S BETTBOX_TPROXY"
has_not_fragment tproxyudp6range "ip6tables -w 2 -t mangle -A BETTBOX_TPROXY -p udp -m owner --uid-owner 10103-10103 -j MARK --set-mark 0x4b42"

# ---------------------- one protocol's PREROUTING TPROXY target dropped
# The pre chain carries every marked UDP flow, but the old probes asked only
# about IPv4 TCP and IPv6 UDP. A silently dropped IPv4 UDP rule black-holed
# all proxied UDP (including the fallback DNS MARK path) while the backend
# still started; the IPv6 TCP rule was never verified either.
run_mode tproxypre4udp
err_has tproxypre4udp "TPROXY target verification failed (family=4 missing=0x2"
has tproxypre4udp "iptables -w 2 -t mangle -S BETTBOX_TPROXY_PRE"
has_not_fragment tproxypre4udp "iptables -w 2 -t mangle -A BETTBOX_TPROXY_PRE -p udp -m mark --mark 0x4b42/0xffff -j TPROXY --on-port 7895 --tproxy-mark 0x4b42/0xffff"

run_mode tproxypre6tcp
err_has tproxypre6tcp "TPROXY target verification failed (family=6 missing=0x1"
has tproxypre6tcp "ip6tables -w 2 -t mangle -S BETTBOX_TPROXY_PRE"
has_not_fragment tproxypre6tcp "ip6tables -w 2 -t mangle -A BETTBOX_TPROXY_PRE -p tcp -m mark --mark 0x4b42/0xffff -j TPROXY --on-port 7895 --tproxy-mark 0x4b42/0xffff"

# ------------------- one half of the TPROXY policy routing silently dropped
# `ip rule add` and `ip route add` can each return 0 without installing the
# rule/route. Trusting the exit code starts hev even though marked packets
# never reach the capture table (rule) or never leave it for lo (route).
run_mode tproxyrule4
err_has tproxyrule4 "TPROXY policy routing verification failed (family=4 missing=0x1"
has tproxyrule4 "ip rule show"

run_mode tproxyrule6
err_has tproxyrule6 "TPROXY policy routing verification failed (family=6 missing=0x1"
has tproxyrule6 "ip -6 rule show"

run_mode tproxyroute4
err_has tproxyroute4 "TPROXY policy routing verification failed (family=4 missing=0x2"
has tproxyroute4 "ip route show default table 1088"

run_mode tproxyroute6
err_has tproxyroute6 "TPROXY policy routing verification failed (family=6 missing=0x2"
has tproxyroute6 "ip -6 route show default table 1088"

# ------------------------------- core DNS listener unavailable (TETHER)
# Tether has no REDIRECT nat chain to fall back on. Without the DNS DNAT,
# client :53 must be handed to TPROXY ahead of the LAN RETURN (the router is
# a LAN destination), for IPv4 and IPv6 alike.
run_mode tetherdnsdown
has tetherdnsdown "iptables -w 2 -t mangle -A BETTBOX_TETHER -i ap+ -p udp --dport 53 -j TPROXY --on-port 7896 --tproxy-mark 0x5442/0xffff"
has tetherdnsdown "iptables -w 2 -t mangle -A BETTBOX_TETHER -i ap+ -p tcp --dport 53 -j TPROXY --on-port 7896 --tproxy-mark 0x5442/0xffff"
before tetherdnsdown "iptables -w 2 -t mangle -A BETTBOX_TETHER -i ap+ -p udp --dport 53 -j TPROXY --on-port 7896 --tproxy-mark 0x5442/0xffff" "iptables -w 2 -t mangle -A BETTBOX_TETHER -i ap+ -d 192.168.0.0/16 -j RETURN"
has tetherdnsdown "ip6tables -w 2 -t mangle -A BETTBOX_TETHER -i ap+ -p udp --dport 53 -j TPROXY --on-port 7896 --tproxy-mark 0x5442/0xffff"
before tetherdnsdown "ip6tables -w 2 -t mangle -A BETTBOX_TETHER -i ap+ -p udp --dport 53 -j TPROXY --on-port 7896 --tproxy-mark 0x5442/0xffff" "ip6tables -w 2 -t mangle -A BETTBOX_TETHER -i ap+ -d ::1/128 -j RETURN"
has_not_fragment tetherdnsdown "BETTBOX_TETHER -i ap+ -p udp --dport 53 -j RETURN"

# ------------------------------- tether fallback DNS rules silently dropped
# Tether's DNS fallback TPROXY rules are accepted with exit 0 but never reach
# the kernel. The kernel -C probes must refuse the setup for both families;
# otherwise the LAN RETURN would let tether clients resolve in plaintext.
run_mode tethersilentdns
err_has tethersilentdns "tether IPv4 DNS fallback verification failed; refusing to bypass DNS"
err_has tethersilentdns "tether IPv6 DNS fallback verification failed; refusing to bypass DNS"
has tethersilentdns "iptables -w 2 -t mangle -C BETTBOX_TETHER -i ap+ -p udp --dport 53 -j TPROXY --on-port 7896 --tproxy-mark 0x5442/0xffff"
has tethersilentdns "ip6tables -w 2 -t mangle -C BETTBOX_TETHER -i ap+ -p udp --dport 53 -j TPROXY --on-port 7896 --tproxy-mark 0x5442/0xffff"
# With the IPv4 DNAT active, only the always-on IPv6 fallback can go missing.
run_mode tetherdns6silent
err_has tetherdns6silent "tether IPv6 DNS fallback verification failed; refusing to bypass DNS"
err_not_has tetherdns6silent "tether IPv4 DNS fallback verification failed"
has tetherdns6silent "iptables -w 2 -t mangle -A BETTBOX_TETHER -i ap+ -p udp --dport 53 -j RETURN"
has tetherdns6silent "ip6tables -w 2 -t mangle -C BETTBOX_TETHER -i ap+ -p udp --dport 53 -j TPROXY --on-port 7896 --tproxy-mark 0x5442/0xffff"

# ---------------------- one tether interface pattern's rule silently dropped
# The rules are installed for every interface pattern, but the old probe only
# asked for g_tether_patterns[0]'s IPv4 TCP rule. A later interface whose
# general TPROXY or DNS rule was accepted with exit 0 and silently dropped
# still passed, and its clients left the device unproxied.
run_mode tethertcp4range
err_has tethertcp4range "tether mangle rule verification failed (family=4 iface=swlan+ missing=0x1"
err_has tethertcp4range "tether rule verification failed"
has tethertcp4range "iptables -w 2 -t mangle -S BETTBOX_TETHER"
has_not_fragment tethertcp4range "iptables -w 2 -t mangle -A BETTBOX_TETHER -i swlan+ -p tcp -j TPROXY --on-port 7896 --tproxy-mark 0x5442/0xffff"

run_mode tetherudp6range
err_has tetherudp6range "tether mangle rule verification failed (family=6 iface=softap+ missing=0x2"
err_has tetherudp6range "tether rule verification failed"
has tetherudp6range "ip6tables -w 2 -t mangle -S BETTBOX_TETHER"
has_not_fragment tetherudp6range "ip6tables -w 2 -t mangle -A BETTBOX_TETHER -i softap+ -p udp -j TPROXY --on-port 7896 --tproxy-mark 0x5442/0xffff"

run_mode tetherdns4range
err_has tetherdns4range "tether mangle rule verification failed (family=4 iface=rndis+ missing=0x4"
err_has tetherdns4range "tether rule verification failed"
has tetherdns4range "iptables -w 2 -t mangle -S BETTBOX_TETHER"
has_not_fragment tetherdns4range "iptables -w 2 -t mangle -A BETTBOX_TETHER -i rndis+ -p tcp --dport 53 -j RETURN"

run_mode tetherdns6range
err_has tetherdns6range "tether mangle rule verification failed (family=6 iface=usb+ missing=0x8"
err_has tetherdns6range "tether rule verification failed"
has tetherdns6range "ip6tables -w 2 -t mangle -S BETTBOX_TETHER"
has_not_fragment tetherdns6range "ip6tables -w 2 -t mangle -A BETTBOX_TETHER -i usb+ -p udp --dport 53 -j TPROXY --on-port 7896 --tproxy-mark 0x5442/0xffff"

# ------------------- one tether interface pattern's DNS guard silently dropped
# install_tether_dns_guard() installs DNAT and INPUT ACCEPT/DROP rules for
# every pattern, but the old guard probed only g_tether_patterns[0]'s DNAT.
# A later interface could lose its DNAT (plaintext DNS through the router) or
# its INPUT guard (DNS never reaches the loopback listener) with exit 0.
run_mode tetherdnatrange
err_has tetherdnatrange "tether DNS DNAT verification failed (iface=swlan+ missing=0x1"
err_has tetherdnatrange "tether DNS guard incomplete; refusing to bypass DNS"
has tetherdnatrange "iptables -w 2 -t nat -S BETTBOX_TETHER_DNS"
has_not_fragment tetherdnatrange "iptables -w 2 -t nat -A BETTBOX_TETHER_DNS -i swlan+ -p udp --dport 53 -j DNAT --to-destination 127.0.0.1:15353"

run_mode tetherinputrange
err_has tetherinputrange "tether DNS INPUT guard verification failed (iface=softap+ missing=0x1"
err_has tetherinputrange "tether DNS guard incomplete; refusing to bypass DNS"
has tetherinputrange "iptables -w 2 -t filter -S BETTBOX_TETHER_IN"
has_not_fragment tetherinputrange "iptables -w 2 -t filter -A BETTBOX_TETHER_IN -i softap+ -d 127.0.0.1/32 -p udp --dport 15353 -j ACCEPT"

run_mode tetherdroprange
err_has tetherdroprange "tether DNS INPUT guard verification failed (iface=usb+ missing=0x4"
err_has tetherdroprange "tether DNS guard incomplete; refusing to bypass DNS"
has tetherdroprange "iptables -w 2 -t filter -S BETTBOX_TETHER_IN"
has_not_fragment tetherdroprange "iptables -w 2 -t filter -A BETTBOX_TETHER_IN -i usb+ -d 127.0.0.0/8 -j DROP"

# --------------------------- one tether MAC bypass RETURN silently dropped
# add_tether_mac_bypass() ignored every iptables result and never read the
# chain back. In allow mode a missing negated RETURN proxies unlisted clients;
# in deny mode a missing per-MAC RETURN proxies clients that should bypass.
run_mode tethermacdeny
err_has tethermacdeny "tether MAC bypass verification failed (family=4 chain=BETTBOX_TETHER missing=02:00:00:00:00:02"
has tethermacdeny "iptables -w 2 -t mangle -S BETTBOX_TETHER"
has_not_fragment tethermacdeny "iptables -w 2 -t mangle -A BETTBOX_TETHER -m mac --mac-source 02:00:00:00:00:02 -j RETURN"

run_mode tethermacallow
err_has tethermacallow "tether MAC bypass verification failed (family=4 chain=BETTBOX_TETHER mode=allow)"
has tethermacallow "iptables -w 2 -t mangle -S BETTBOX_TETHER"
has_not_fragment tethermacallow "iptables -w 2 -t mangle -A BETTBOX_TETHER -m mac ! --mac-source 02:00:00:00:00:01 -m mac ! --mac-source 02:00:00:00:00:02 -j RETURN"

# ------------------------------------- pure REDIRECT without a core DNS listener
# cmd_redir() runs install_redir_rules(..., quic_guard=true) and has no UDP
# proxy to fall back to. waitForDnsListen() timed out, so the nat :53 DNAT is
# absent: captured apps' UDP/53 would leave the device in plaintext. It must
# be rejected so resolvers retry over TCP, which the REDIRECT chain proxies.
run_mode redirnodns
has redirnodns "iptables -w 2 -t filter -N BETTBOX_QUIC"
has redirnodns "iptables -w 2 -t filter -A OUTPUT -j BETTBOX_QUIC"
has redirnodns "iptables -w 2 -t filter -A BETTBOX_QUIC -d 192.168.0.0/16 -j RETURN"
before redirnodns "iptables -w 2 -t filter -A BETTBOX_QUIC -d 192.168.0.0/16 -j RETURN" "iptables -w 2 -t filter -A BETTBOX_QUIC -p udp --dport 443 -m owner --uid-owner 10101-10101 -j REJECT"
has redirnodns "iptables -w 2 -t filter -A BETTBOX_QUIC -p udp --dport 53 -m owner --uid-owner 10101-10101 -j REJECT"
has redirnodns "iptables -w 2 -t filter -A BETTBOX_QUIC -p udp --dport 53 -m owner --uid-owner 10103-10103 -j REJECT"
# The DNS reject guard must win over the LAN RETURN: DNS to the router is a
# LAN destination, and a RETURN first would leak the query in plaintext.
before redirnodns "iptables -w 2 -t filter -A BETTBOX_QUIC -p udp --dport 53 -m owner --uid-owner 10101-10101 -j REJECT" "iptables -w 2 -t filter -A BETTBOX_QUIC -d 192.168.0.0/16 -j RETURN"
has redirnodns "iptables -w 2 -t filter -A BETTBOX_QUIC -p udp --dport 443 -m owner --uid-owner 10101-10101 -j REJECT"
has redirnodns "iptables -w 2 -t nat -A BETTBOX_REDIR -p tcp -m owner --uid-owner 10101-10101 -j REDIRECT --to-ports 7892"
has_not_fragment redirnodns "iptables -w 2 -t nat -A BETTBOX_REDIR -p udp --dport 53"
has_not_fragment redirnodns "iptables -w 2 -t nat -A BETTBOX_REDIR -p tcp --dport 53"

# ---------------------------------- DNAT accepted but not installed (REDIRECT)
# Some iptables builds return success for a DNAT rule without installing it.
# The builder must ask the kernel. When the REDIRECT-chain :53 DNAT is
# absent, pure REDIRECT must reject captured UDP/53 instead of trusting the
# command exit code and leaving DNS to the physical network.
run_mode redirsilentnat
has redirsilentnat "iptables -w 2 -t filter -A BETTBOX_QUIC -p udp --dport 53 -m owner --uid-owner 10101-10101 -j REJECT"
has redirsilentnat "iptables -w 2 -t filter -A BETTBOX_QUIC -p udp --dport 53 -m owner --uid-owner 10103-10103 -j REJECT"
has redirsilentnat "iptables -w 2 -t filter -A BETTBOX_QUIC -p udp --dport 443 -m owner --uid-owner 10101-10101 -j REJECT"
has redirsilentnat "iptables -w 2 -t nat -A BETTBOX_REDIR -p tcp -m owner --uid-owner 10101-10101 -j REDIRECT --to-ports 7892"
has_not_fragment redirsilentnat "iptables -w 2 -t nat -A BETTBOX_REDIR -p udp --dport 53"

# Only the second captured range's DNAT is missing from the REDIRECT chain.
# The old first-range -C probe passed and left 10103-10103 sending :53 to the
# physical network; the chain listing must reject the setup.
run_mode redirnatpartial
err_has redirnatpartial "DNS DNAT rule verification failed (family=4 dns=127.0.0.1:15353 range=10103-10103"
err_has redirnatpartial "DNS DNAT rule verification failed; :53 is not redirected"
has redirnatpartial "iptables -w 2 -t nat -S BETTBOX_REDIR"
has redirnatpartial "iptables -w 2 -t filter -A BETTBOX_QUIC -p udp --dport 53 -m owner --uid-owner 10103-10103 -j REJECT"
has_not_fragment redirnatpartial "iptables -w 2 -t nat -A BETTBOX_REDIR -p udp --dport 53 -m owner --uid-owner 10103-10103 -j DNAT"

# Only the second captured range's TCP REDIRECT is missing from the nat
# chain. The old first-range -C probe passed and that app's TCP left the
# device directly, unproxied; the chain listing must reject the setup.
run_mode redirtcprange
err_has redirtcprange "TCP REDIRECT rule verification failed (family=4 port=7892 range=10103-10103"
err_has redirtcprange "REDIRECT rule verification failed"
has redirtcprange "iptables -w 2 -t nat -S BETTBOX_REDIR"
has_not_fragment redirtcprange "iptables -w 2 -t nat -A BETTBOX_REDIR -p tcp -m owner --uid-owner 10103-10103 -j REDIRECT --to-ports 7892"

# ------------------------------- UDP/443 reject chain unavailable (REDIRECT)
# Pure REDIRECT has no UDP proxy. Without the QUIC reject, browsers send QUIC
# directly outside the tunnel: the page loads but never reaches the core.
# The backend must refuse to start instead of leaking UDP/443.
run_mode redirquicfail
err_has redirquicfail "UDP reject guard incomplete; refusing to start REDIRECT"
has redirquicfail "iptables -w 2 -t nat -A BETTBOX_REDIR -p udp --dport 53 -m owner --uid-owner 10101-10101 -j DNAT --to-destination 127.0.0.1:15353"
has_not_fragment redirquicfail "iptables -w 2 -t filter -A BETTBOX_QUIC -p udp --dport 443"

# ------------------ one range's UDP/443 reject silently dropped (REDIRECT)
# Only the second captured range's QUIC reject is accepted with exit 0 but
# never installed. The old first-range -C probe still passed, so browsers in
# 10103-10103 sent QUIC outside the tunnel. The chain listing must refuse the
# backend instead of trusting the first range.
run_mode redirquicrange
err_has redirquicrange "REJECT rule verification failed (family=4 chain=BETTBOX_QUIC range=10103-10103"
err_has redirquicrange "UDP reject guard incomplete; refusing to start REDIRECT"
has redirquicrange "iptables -w 2 -t filter -S BETTBOX_QUIC"

# ---------------------------- IPv6 guard unavailable while IPv6 is present
# Pure REDIRECT cannot proxy IPv6. When the guard cannot be installed and the
# host has a global IPv6 address, captured apps would connect over IPv6
# directly; the backend must refuse to start and fall back to TUN2SOCKS.
run_mode redir6guardfail
err_has redir6guardfail "IPv6 guard incomplete; refusing to start REDIRECT while IPv6 is present"
has redir6guardfail "iptables -w 2 -t nat -A BETTBOX_REDIR -p tcp -m owner --uid-owner 10101-10101 -j REDIRECT --to-ports 7892"
has_not_fragment redir6guardfail "ip6tables -w 2 -t filter -A OUTPUT -j BETTBOX_REDIR6"

# ---------------------------- IPv6 guard unavailable on an IPv4-only host
# A link-local fe80:: address exists even on IPv4-only Wi-Fi; it must not turn
# the IPv6 guard failure into a false abort. The IPv4 redirect has to start.
run_mode redir6guardfail4
err_has redir6guardfail4 "IPv6 guard unavailable; no global IPv6 address"
err_not_has redir6guardfail4 "refusing to start REDIRECT"
has redir6guardfail4 "iptables -w 2 -t nat -A BETTBOX_REDIR -p tcp -m owner --uid-owner 10101-10101 -j REDIRECT --to-ports 7892"

# ----------------------------------- IPv6 guard installed with IPv6 present
# A complete guard on a host that does have IPv6: the IPv4 redirect starts,
# and captured apps' UDP/53 and TCP/53 must be rejected ahead of the
# fe80::/10 and fc00::/7 LAN RETURNs. Otherwise IPv6 DNS to the router leaves
# in plaintext when no IPv6 DNS DNAT exists, including the TCP retry after
# the UDP reject. The generic TCP and QUIC rejects stay after the RETURNs so
# direct LAN services and LAN UDP/443 still bypass.
run_mode redir6ok
err_not_has redir6ok "refusing to start REDIRECT"
err_not_has redir6ok "IPv6 guard unavailable"
has redir6ok "ip6tables -w 2 -t filter -A OUTPUT -j BETTBOX_REDIR6"
has redir6ok "ip6tables -w 2 -t filter -A BETTBOX_REDIR6 -p udp --dport 53 -m owner --uid-owner 10101-10101 -j REJECT"
has redir6ok "ip6tables -w 2 -t filter -S BETTBOX_REDIR6"
has redir6ok "ip6tables -w 2 -t filter -A BETTBOX_REDIR6 -p tcp --dport 53 -m owner --uid-owner 10101-10101 -j REJECT"
has redir6ok "ip6tables -w 2 -t filter -A BETTBOX_REDIR6 -p udp --dport 443 -m owner --uid-owner 10103-10103 -j REJECT"
before redir6ok "ip6tables -w 2 -t filter -A BETTBOX_REDIR6 -p udp --dport 53 -m owner --uid-owner 10101-10101 -j REJECT" "ip6tables -w 2 -t filter -A BETTBOX_REDIR6 -d fe80::/10 -j RETURN"
before redir6ok "ip6tables -w 2 -t filter -A BETTBOX_REDIR6 -p udp --dport 53 -m owner --uid-owner 10101-10101 -j REJECT" "ip6tables -w 2 -t filter -A BETTBOX_REDIR6 -d fc00::/7 -j RETURN"
before redir6ok "ip6tables -w 2 -t filter -A BETTBOX_REDIR6 -p tcp --dport 53 -m owner --uid-owner 10101-10101 -j REJECT" "ip6tables -w 2 -t filter -A BETTBOX_REDIR6 -d fe80::/10 -j RETURN"
before redir6ok "ip6tables -w 2 -t filter -A BETTBOX_REDIR6 -p tcp --dport 53 -m owner --uid-owner 10101-10101 -j REJECT" "ip6tables -w 2 -t filter -A BETTBOX_REDIR6 -d fc00::/7 -j RETURN"
before redir6ok "ip6tables -w 2 -t filter -A BETTBOX_REDIR6 -d fe80::/10 -j RETURN" "ip6tables -w 2 -t filter -A BETTBOX_REDIR6 -p tcp -m owner --uid-owner 10101-10101 -j REJECT"

# ---------------------------- IPv6 TCP/53 reject silently dropped (REDIR6)
# Only the TCP/53 REJECT is accepted with exit 0 but never installed. The
# -C probe must still fail the guard (with IPv6 present, the backend refuses
# to start and removes the half-installed chain) instead of letting the LAN
# RETURN carry the resolver's TCP retry out in plaintext.
run_mode redir6dns6silent
err_has redir6dns6silent "IPv6 guard incomplete; refusing to start REDIRECT while IPv6 is present"
has redir6dns6silent "ip6tables -w 2 -t filter -S BETTBOX_REDIR6"
has redir6dns6silent "ip6tables -w 2 -t filter -D OUTPUT -j BETTBOX_REDIR6"
has redir6dns6silent "ip6tables -w 2 -t filter -X BETTBOX_REDIR6"
has_not_fragment redir6dns6silent "ip6tables -w 2 -t filter -A BETTBOX_REDIR6 -p tcp --dport 53"

# ----------------------------- IPv6 guard half installed on an IPv4-only host
# The hook and exemptions are accepted but the REJECT rules are silently
# dropped. The guard fails its -C checks; without IPv6 the IPv4 redirect may
# start, but the half-installed chain must be unhooked and removed so the next
# network does not inherit a guard that rejects only some families.
run_mode redir6partial
err_has redir6partial "IPv6 guard unavailable; no global IPv6 address"
err_not_has redir6partial "refusing to start REDIRECT"
has redir6partial "ip6tables -w 2 -t filter -D OUTPUT -j BETTBOX_REDIR6"
has redir6partial "ip6tables -w 2 -t filter -X BETTBOX_REDIR6"
before redir6partial "ip6tables -w 2 -t filter -D OUTPUT -j BETTBOX_REDIR6" "iptables -w 2 -t nat -C BETTBOX_REDIR -m owner --uid-owner 10123 -j RETURN"
has redir6partial "iptables -w 2 -t nat -A BETTBOX_REDIR -p tcp -m owner --uid-owner 10101-10101 -j REDIRECT --to-ports 7892"

# ----------------------------- IPv6 guard half installed while IPv6 is present
# Same partial install, but a global IPv6 address is present: the backend must
# refuse to start and must also remove the half-installed chain.
run_mode redir6partial6
err_has redir6partial6 "IPv6 guard incomplete; refusing to start REDIRECT while IPv6 is present"
has redir6partial6 "ip6tables -w 2 -t filter -D OUTPUT -j BETTBOX_REDIR6"
has redir6partial6 "ip6tables -w 2 -t filter -X BETTBOX_REDIR6"
before redir6partial6 "ip6tables -w 2 -t filter -D OUTPUT -j BETTBOX_REDIR6" "iptables -w 2 -t nat -C BETTBOX_REDIR -m owner --uid-owner 10123 -j RETURN"

# ------------------ one range's IPv6 rejects silently dropped (REDIR6)
# Only 10103-10103's REJECT rules are missing from the IPv6 guard. The old
# first-range -C probe passed, so that captured app kept using IPv6 (and IPv6
# QUIC) outside the proxy. With IPv6 present the backend must refuse to start
# and remove the half-installed chain.
run_mode redir6rejectrange
err_has redir6rejectrange "REJECT rule verification failed (family=6 chain=BETTBOX_REDIR6 range=10103-10103"
err_has redir6rejectrange "IPv6 guard verification failed; IPv6 may bypass the proxy"
err_has redir6rejectrange "IPv6 guard incomplete; refusing to start REDIRECT while IPv6 is present"
has redir6rejectrange "ip6tables -w 2 -t filter -S BETTBOX_REDIR6"
has redir6rejectrange "ip6tables -w 2 -t filter -D OUTPUT -j BETTBOX_REDIR6"
has redir6rejectrange "ip6tables -w 2 -t filter -X BETTBOX_REDIR6"

# ------------------------------------ DNAT accepted but not installed (TPROXY)
# Hybrid's REDIRECT-chain DNAT and the IPv6 relay chain are silently absent.
# Neither family may return :53 to the physical network: UDP/53 must stay
# marked in TPROXY and be proxied like any other UDP flow.
run_mode tproxysilentnat
has tproxysilentnat "iptables -w 2 -t mangle -A BETTBOX_TPROXY -p udp -m owner --uid-owner 10101-10101 -j MARK --set-mark 0x4b42"
has tproxysilentnat "ip6tables -w 2 -t mangle -A BETTBOX_TPROXY -p udp -m owner --uid-owner 10101-10101 -j MARK --set-mark 0x4b42"
has_not_fragment tproxysilentnat "iptables -w 2 -t mangle -A BETTBOX_TPROXY -p udp --dport 53 -j RETURN"
has_not_fragment tproxysilentnat "iptables -w 2 -t mangle -A BETTBOX_TPROXY -p tcp --dport 53 -j RETURN"
has_not_fragment tproxysilentnat "ip6tables -w 2 -t mangle -A BETTBOX_TPROXY -p udp --dport 53 -j RETURN"
has_not_fragment tproxysilentnat "ip6tables -w 2 -t mangle -A BETTBOX_TPROXY -p tcp --dport 53 -j RETURN"

# ----------------------------- IPv6 TCP guard unavailable (TPROXY/hybrid)
# TPROXY captures IPv6 UDP but cannot hand IPv6 TCP to the local transparent
# listener. Without the reject guard, dual-stack apps connect over IPv6
# directly; the backend must refuse to start.
run_mode tproxy6guardfail
err_has tproxy6guardfail "IPv6 TCP guard incomplete; refusing to let IPv6 TCP bypass the tunnel"
has tproxy6guardfail "iptables -w 2 -t mangle -A BETTBOX_TPROXY -p udp -m owner --uid-owner 10101-10101 -j MARK --set-mark 0x4b42"
has_not_fragment tproxy6guardfail "ip6tables -w 2 -t filter -A OUTPUT -j BETTBOX_TPROXY6"

# ------------------------------- no IPv6 DNS relay (TPROXY/hybrid)
# IPv4 has a DNS relay, IPv6 does not. Captured apps' TCP/53 fallback to the
# router is a LAN destination, so the DNS-specific reject must precede the
# link-local/ULA RETURNs; the generic TCP reject stays after them.
run_mode tproxy6nodns
has tproxy6nodns "ip6tables -w 2 -t filter -A BETTBOX_TPROXY6 -p tcp --dport 53 -m owner --uid-owner 10101-10101 -j REJECT"
has tproxy6nodns "ip6tables -w 2 -t filter -S BETTBOX_TPROXY6"
before tproxy6nodns "ip6tables -w 2 -t filter -A BETTBOX_TPROXY6 -p tcp --dport 53 -m owner --uid-owner 10101-10101 -j REJECT" "ip6tables -w 2 -t filter -A BETTBOX_TPROXY6 -d fe80::/10 -j RETURN"
before tproxy6nodns "ip6tables -w 2 -t filter -A BETTBOX_TPROXY6 -p tcp --dport 53 -m owner --uid-owner 10101-10101 -j REJECT" "ip6tables -w 2 -t filter -A BETTBOX_TPROXY6 -d fc00::/7 -j RETURN"
before tproxy6nodns "ip6tables -w 2 -t filter -A BETTBOX_TPROXY6 -d fe80::/10 -j RETURN" "ip6tables -w 2 -t filter -A BETTBOX_TPROXY6 -p tcp -m owner --uid-owner 10101-10101 -j REJECT"

# ---------------------- IPv6 DNS reject silently dropped (TPROXY/hybrid)
# The DNS-specific reject is accepted with exit 0 but never reaches the
# kernel. The -C probe must catch it and refuse the backend; otherwise the
# LAN RETURN would let captured apps resolve over TCP in plaintext.
run_mode tproxy6dnssilent
err_has tproxy6dnssilent "REJECT rule verification failed (family=6 chain=BETTBOX_TPROXY6 range=10101-10101 missing=0x8"
err_has tproxy6dnssilent "IPv6 TCP guard incomplete; refusing to let IPv6 TCP bypass the tunnel"
has tproxy6dnssilent "ip6tables -w 2 -t filter -S BETTBOX_TPROXY6"
has_not_fragment tproxy6dnssilent "ip6tables -w 2 -t filter -A BETTBOX_TPROXY6 -p tcp --dport 53"

# Only the second captured range's generic TCP reject is missing from the
# guard. The old first-range -C probe passed while that range kept using
# IPv6 TCP directly; the chain listing must reject the setup.
run_mode tproxy6rejectrange
err_has tproxy6rejectrange "REJECT rule verification failed (family=6 chain=BETTBOX_TPROXY6 range=10103-10103 missing=0x1"
err_has tproxy6rejectrange "IPv6 TCP guard incomplete; refusing to let IPv6 TCP bypass the tunnel"
has tproxy6rejectrange "ip6tables -w 2 -t filter -S BETTBOX_TPROXY6"
has_not_fragment tproxy6rejectrange "ip6tables -w 2 -t filter -A BETTBOX_TPROXY6 -p tcp -m owner --uid-owner 10103-10103 -j REJECT"

# Only the second range's TCP :53 reject is missing while the IPv6 DNS DNAT
# is unavailable: the old first-range -C probe passed and that range's DNS
# would have hit the LAN RETURN.
run_mode tproxy6dnsrange
err_has tproxy6dnsrange "REJECT rule verification failed (family=6 chain=BETTBOX_TPROXY6 range=10103-10103 missing=0x8"
err_has tproxy6dnsrange "IPv6 TCP guard incomplete; refusing to let IPv6 TCP bypass the tunnel"
has tproxy6dnsrange "ip6tables -w 2 -t filter -S BETTBOX_TPROXY6"
has_not_fragment tproxy6dnsrange "ip6tables -w 2 -t filter -A BETTBOX_TPROXY6 -p tcp --dport 53 -m owner --uid-owner 10103-10103 -j REJECT"

# ---------------------------------- DNAT accepted but not installed (TETHER)
# The tether mangle chain returns :53 before TPROXY because the nat DNAT is
# supposed to own it. If the DNAT is silently absent, the whole tether setup
# must be refused: cmd_tether() then fails instead of serving plaintext DNS.
run_mode tethersilentnat
err_has tethersilentnat "tether DNS DNAT verification failed (iface=ap+ missing=0x3"
err_has tethersilentnat "tether DNS guard incomplete; refusing to bypass DNS"
has tethersilentnat "iptables -w 2 -t nat -I PREROUTING 1 -j BETTBOX_TETHER_DNS"

# ---------------------------------- TUN(ROOT) DNS DNAT silently dropped
# TUN sends the fake-DNS DNAT into its own tunnel. When iptables accepts the
# rules and drops them, the helper used to report ready anyway: fake-IP was
# gone and captured apps' :53 to a LAN resolver left through the throw route
# in plaintext. install_routes() must fail, so cmd_run() exits before writing
# root-tun.ready and the supervisor falls back to another backend.
# Only the second captured range's DNAT is missing. The old first-range probe
# found 10101-10101 and trusted the whole chain; 10103-10103 then resolved
# through the LAN throw route in plaintext. Every range must be verified.
run_mode tunnatpartial
err_has tunnatpartial "TUN IPv4 DNS hijack incomplete; refusing to start"
err_has tunnatpartial "TUN IPv6 DNS hijack incomplete; refusing to start"
has tunnatpartial "iptables -w 2 -t nat -S BETTBOX_TUN"
has tunnatpartial "ip6tables -w 2 -t nat -S BETTBOX_TUN"
has_not_fragment tunnatpartial "iptables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 10103-10103 -j DNAT"

run_mode tunok
err_not_has tunok "TUN IPv4 DNS hijack incomplete"
err_not_has tunok "TUN IPv6 DNS hijack incomplete"
has tunok "iptables -w 2 -t nat -S BETTBOX_TUN"
has tunok "ip6tables -w 2 -t nat -S BETTBOX_TUN"

# Capture-all TUN hijacks UID 0 DNS too; allow/deny tests above must not
# record UID 0 DNAT or RETURN here, only the all-mode chain does.
run_mode alltun
err_not_has alltun "TUN IPv4 DNS hijack incomplete"
err_not_has alltun "TUN IPv6 DNS hijack incomplete"
has alltun "iptables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 0 -j DNAT --to-destination 198.51.100.2:53"
has alltun "iptables -w 2 -t nat -A BETTBOX_TUN -p tcp --dport 53 -m owner --uid-owner 0 -j DNAT --to-destination 198.51.100.2:53"
has alltun "ip6tables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 0 -j DNAT --to-destination [fdfe:dcba:9876::2]:53"
has alltun "ip6tables -w 2 -t nat -A BETTBOX_TUN -p tcp --dport 53 -m owner --uid-owner 0 -j DNAT --to-destination [fdfe:dcba:9876::2]:53"
has_not_fragment alltun "BETTBOX_TUN -m owner --uid-owner 0 -j RETURN"

# Dropping only UID 0's :53 DNAT in capture-all must fail verification, not
# report ready while root resolver traffic still leaks to the physical DNS.
run_mode alltunrootmissing
err_has alltunrootmissing "DNS DNAT rule verification failed (family=4 dns=198.51.100.2:53 range=0-0"
err_has alltunrootmissing "DNS DNAT rule verification failed (family=6 dns=[fdfe:dcba:9876::2]:53 range=0-0"
err_has alltunrootmissing "TUN IPv4 DNS hijack incomplete; refusing to start"
err_has alltunrootmissing "TUN IPv6 DNS hijack incomplete; refusing to start"
has_not_fragment alltunrootmissing "BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 0 -j DNAT"

run_mode tunsilentnat
err_has tunsilentnat "TUN IPv4 DNS hijack incomplete; refusing to start"
err_has tunsilentnat "TUN IPv6 DNS hijack incomplete; refusing to start"
has tunsilentnat "iptables -w 2 -t nat -S BETTBOX_TUN"
has tunsilentnat "ip6tables -w 2 -t nat -S BETTBOX_TUN"
has_not_fragment tunsilentnat "iptables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 10101-10101 -j DNAT"
has_not_fragment tunsilentnat "ip6tables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 10101-10101 -j DNAT"

# ---------------------------------- TUN(ROOT) DNS chain not hooked into OUTPUT
# A chain full of DNAT rules is invisible if the OUTPUT jump was accepted but
# silently dropped. The helper must verify the hook, not just the DNAT rule,
# or it writes ready while captured DNS never enters the fake-DNS chain.
run_mode tunnohook
err_has tunnohook "DNS chain hook verification failed (family=4)"
err_has tunnohook "DNS chain hook verification failed (family=6)"
err_has tunnohook "TUN IPv4 DNS hijack incomplete; refusing to start"
err_has tunnohook "TUN IPv6 DNS hijack incomplete; refusing to start"
has tunnohook "iptables -w 2 -t nat -C OUTPUT -j BETTBOX_TUN"
has tunnohook "ip6tables -w 2 -t nat -C OUTPUT -j BETTBOX_TUN"
has_not_fragment tunnohook "iptables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 10101-10101 -j DNAT"
has_not_fragment tunnohook "ip6tables -w 2 -t nat -A BETTBOX_TUN -p udp --dport 53 -m owner --uid-owner 10101-10101 -j DNAT"

# ---------------------------------- TUN(ROOT) IPv4 default silently dropped
# `ip route replace` returned 0 but the IPv4 default never reached table 100:
# the policy lookup falls through to netd's physical default and captured
# UIDs bypass the tunnel. install_routes() must refuse to start.
run_mode tunblock4
err_has tunblock4 "IPv4 capture table has no usable default route; refusing to start"
has tunblock4 "ip route show default table 100"

# -------------------------------- TUN(ROOT) IPv4 policy rules silently dropped
# `ip rule add` returned 0 but `ip rule show` has no uidrange rule: table 100
# is never selected and captured UIDs keep using netd's physical default.
run_mode rulesilent4
err_has rulesilent4 "capture rules missing from kernel (family=4"
has rulesilent4 "ip rule show"

echo "test-root-access: all checks passed"
