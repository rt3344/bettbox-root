/*
 * Host regression for root-mode access control.
 *
 * Includes the helper source and drives the real access loader plus the
 * REDIRECT/TPROXY/TUN rule builders against stub ip/iptables binaries.
 * scripts/test-root-access.sh supplies $T2S_LOG and checks the argv that
 * would reach the kernel.
 */
#define main root_tun_helper_main
#include "../root-tun.c"
#undef main

static int write_file(const char *work, const char *name, const char *data) {
    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/%s", work, name);
    FILE *file = fopen(path, "w");
    if (file == NULL) {
        perror(path);
        return -1;
    }
    fputs(data, file);
    fclose(file);
    return 0;
}

static int write_path(const char *path, const char *data) {
    FILE *file = fopen(path, "w");
    if (file == NULL) {
        perror(path);
        return -1;
    }
    fputs(data, file);
    fclose(file);
    return 0;
}

int main(int argc, char **argv) {
    const char *mode = argc > 1 ? argv[1] : "allow";

    if (strcmp(mode, "nonat") == 0) {
        /* Simulate a kernel without the ip6tables nat table. */
        setenv("T2S_NO_V6_NAT", "1", 1);
    }
    if (strcmp(mode, "tunblock4") == 0) {
        /* The IPv4 default replace returned 0 but never reached the kernel. */
        setenv("T2S_NO_V4_DEFAULT", "1", 1);
    }
    if (strcmp(mode, "rulesilent4") == 0) {
        /* rule add returned 0 but ip rule show has no uidrange rules. */
        setenv("T2S_NO_RULES", "1", 1);
    }

    /*
     * nodns/redirnodns simulate the core DNS listener still being unavailable
     * when the capture starts (waitForDnsListen() times out and passes empty
     * strings). Both DNS DNAT chains stay absent, so neither the TPROXY
     * mangle chains nor the pure REDIRECT filter chain may let :53 reach the
     * physical network.
     */
    bool no_dns = strcmp(mode, "nodns") == 0 ||
                  strcmp(mode, "redirnodns") == 0 ||
                  strcmp(mode, "tproxysilentdns") == 0 ||
                  strcmp(mode, "tproxydnsrange") == 0 ||
                  strcmp(mode, "tethersilentdns") == 0;
    const char *dns = no_dns ? "" : "127.0.0.1:15353";
    const char *dns6 = no_dns ? "" : "[::1]:15353";
    if (strcmp(mode, "tproxy6nodns") == 0 ||
        strcmp(mode, "tproxy6dnssilent") == 0 ||
        strcmp(mode, "tproxy6rejectrange") == 0 ||
        strcmp(mode, "tproxy6dnsrange") == 0) {
        /* The IPv4 DNS relay exists, but there is no IPv6 relay. */
        dns6 = "";
    }

    char work[] = "/tmp/bettbox-access-XXXXXX";
    if (mkdtemp(work) == NULL) {
        perror("mkdtemp");
        return 1;
    }
    snprintf(g_work, sizeof(g_work), "%s", work);

    if (strcmp(mode, "deny") == 0) {
        if (write_file(work, "access-mode", "deny\n") != 0 ||
            write_file(work, "access-uids", "10101\n10109\n") != 0 ||
            write_file(work, "access-ranges",
                       "1-10100\n10102-10108\n10110-10122\n"
                       "10124-4294967294\n") != 0) {
            return 1;
        }
    } else if (strcmp(mode, "all") == 0 ||
               strcmp(mode, "alltun") == 0 ||
               strcmp(mode, "alltunrootmissing") == 0) {
        /*
         * Capture-all mirrors RootAccessRanges.capture(ALL): every UID except
         * the app UID, starting at 1. UID 0 is intentionally not in the list;
         * the DNS chains must add it explicitly in this mode.
         */
        if (write_file(work, "access-mode", "all\n") != 0 ||
            write_file(work, "access-uids", "") != 0 ||
            write_file(work, "access-ranges",
                       "1-10122\n10124-4294967294\n") != 0) {
            return 1;
        }
    } else if (strcmp(mode, "empty") == 0) {
        if (write_file(work, "access-mode", "allow\n") != 0 ||
            write_file(work, "access-uids", "") != 0 ||
            write_file(work, "access-ranges", "") != 0) {
            return 1;
        }
    } else {
        if (write_file(work, "access-mode", "allow\n") != 0 ||
            write_file(work, "access-uids", "10101\n10103\n") != 0 ||
            write_file(work, "access-ranges",
                       "10101-10101\n10103-10103\n") != 0) {
            return 1;
        }
    }

    load_access_config("10123");

    /*
     * redirsilentnat/tproxysilentnat simulate an iptables build that accepts
     * the :53 DNAT commands with exit 0 but never installs them. The DNAT
     * probes must notice, so pure REDIRECT rejects UDP/53 and TPROXY keeps
     * :53 marked instead of returning it to the physical network.
     */
    bool silent_dnat = strcmp(mode, "redirsilentnat") == 0 ||
                       strcmp(mode, "tproxysilentnat") == 0 ||
                       strcmp(mode, "tethersilentnat") == 0 ||
                       strcmp(mode, "tunsilentnat") == 0;
    if (silent_dnat) {
        setenv("T2S_SILENT_DNAT", "1", 1);
    }
    /*
     * tunnatpartial: only the second captured range is dropped. The
     * single-range probe used before root.85 still found the first rule and
     * reported success while apps in 10103-10103 sent :53 in plaintext.
     */
    if (strcmp(mode, "tunnatpartial") == 0 ||
        strcmp(mode, "redirnatpartial") == 0) {
        setenv("T2S_SILENT_DNAT_RANGE", "10103-10103", 1);
    }
    /*
     * In capture-all mode the root-UID DNS rule is verified too: dropping
     * only UID 0's DNAT must fail install_routes() rather than silently
     * letting root resolver traffic bypass fake-IP again.
     */
    if (strcmp(mode, "alltunrootmissing") == 0) {
        setenv("T2S_SILENT_DNAT_RANGE", "0", 1);
    }
    bool silent_hook = strcmp(mode, "tunnohook") == 0;
    if (silent_hook) {
        setenv("T2S_SILENT_HOOK", "1", 1);
    }
    /*
     * tproxysilentdns/tethersilentdns/tetherdns6silent simulate iptables
     * builds that accept the DNS fallback MARK or tether TPROXY rules with
     * exit 0 but never install them. The kernel -C probes must notice and
     * refuse the backend instead of letting the LAN RETURN carry :53 out.
     */
    if (strcmp(mode, "tproxysilentdns") == 0) {
        setenv("T2S_SILENT_DNS_MARK", "1", 1);
    }
    /*
     * tproxydnsrange drops only the second captured range's fallback MARK.
     * The old first-range -C probe still found 10101-10101 and approved the
     * backend while 10103-10103's :53 hit the LAN RETURN and left in
     * plaintext; the chain listing must reject the setup.
     */
    if (strcmp(mode, "tproxydnsrange") == 0) {
        setenv("T2S_SILENT_DNS_MARK_RANGE", "10103-10103", 1);
    }
    /*
     * tproxyudprange/tproxyudp6range drop only the second captured range's
     * general UDP MARK (no dport), for both families or IPv6 alone. The old
     * probe only asked for the first IPv4 range, so both silently passed
     * while that app's UDP left outside the transparent listener.
     */
    if (strcmp(mode, "tproxyudprange") == 0) {
        setenv("T2S_SILENT_UDP_MARK_RANGE", "10103-10103", 1);
    }
    if (strcmp(mode, "tproxyudp6range") == 0) {
        setenv("T2S_SILENT_UDP_MARK6_RANGE", "10103-10103", 1);
    }
    /*
     * One protocol's PREROUTING TPROXY target is silently dropped. The old
     * probes checked IPv4 TCP and IPv6 UDP only, so the IPv4 UDP rule (the
     * one that carries every marked UDP flow) and the IPv6 TCP rule were
     * never verified.
     */
    if (strcmp(mode, "tproxypre4udp") == 0) {
        setenv("T2S_SILENT_TPROXY_PRE", "iptables:udp", 1);
    }
    if (strcmp(mode, "tproxypre6tcp") == 0) {
        setenv("T2S_SILENT_TPROXY_PRE", "ip6tables:tcp", 1);
    }
    /*
     * tproxyrule4/6 and tproxyroute4/6 make one half of the TPROXY policy
     * routing vanish from the kernel listing while the install command
     * still exits 0. The old code trusted those exit codes, so marked
     * packets never reached the capture table or were never routed to lo.
     */
    if (strcmp(mode, "tproxyrule4") == 0) {
        setenv("T2S_SILENT_TPROXY_RULE", "4", 1);
    }
    if (strcmp(mode, "tproxyrule6") == 0) {
        setenv("T2S_SILENT_TPROXY_RULE", "6", 1);
    }
    if (strcmp(mode, "tproxyroute4") == 0) {
        setenv("T2S_SILENT_TPROXY_ROUTE", "4", 1);
    }
    if (strcmp(mode, "tproxyroute6") == 0) {
        setenv("T2S_SILENT_TPROXY_ROUTE", "6", 1);
    }
    if (strcmp(mode, "tethersilentdns") == 0 ||
        strcmp(mode, "tetherdns6silent") == 0) {
        setenv("T2S_SILENT_TETHER_DNS", "1", 1);
    }
    /*
     * The tether mangle rules are installed for every interface pattern.
     * These modes drop one pattern's general TPROXY rule (no dport) or its
     * DNS rule for one family: the old first-pattern -C probe passed while
     * that interface's clients left unproxied.
     */
    if (strcmp(mode, "tethertcp4range") == 0) {
        setenv("T2S_SILENT_TETHER_RULE", "iptables:swlan+:tcp:gen", 1);
    }
    if (strcmp(mode, "tetherudp6range") == 0) {
        setenv("T2S_SILENT_TETHER_RULE", "ip6tables:softap+:udp:gen", 1);
    }
    if (strcmp(mode, "tetherdns4range") == 0) {
        setenv("T2S_SILENT_TETHER_RULE", "iptables:rndis+:tcp:dns", 1);
    }
    if (strcmp(mode, "tetherdns6range") == 0) {
        setenv("T2S_SILENT_TETHER_RULE", "ip6tables:usb+:udp:dns", 1);
    }
    /*
     * tetherdnatrange/tetherinputrange/tetherdroprange drop one later
     * pattern's DNS DNAT, INPUT ACCEPT or loopback DROP rule. The old guard
     * probed only g_tether_patterns[0]'s DNAT and never checked the INPUT
     * rules at all.
     */
    if (strcmp(mode, "tetherdnatrange") == 0) {
        setenv("T2S_SILENT_TETHER_GUARD", "swlan+:dnat-udp", 1);
    }
    if (strcmp(mode, "tetherinputrange") == 0) {
        setenv("T2S_SILENT_TETHER_GUARD", "softap+:accept-udp", 1);
    }
    if (strcmp(mode, "tetherdroprange") == 0) {
        setenv("T2S_SILENT_TETHER_GUARD", "usb+:drop", 1);
    }
    /*
     * tethermacdeny/tethermacallow drop one MAC bypass RETURN rule in the
     * mangle chain. The old code ignored the command result and never read
     * the chain back, so allow mode proxied unlisted clients and deny mode
     * proxied listed clients without any warning.
     */
    if (strcmp(mode, "tethermacdeny") == 0 ||
        strcmp(mode, "tethermacallow") == 0) {
        setenv("T2S_SILENT_TETHER_MAC", "iptables:02:00:00:00:00:02", 1);
    }
    if (strcmp(mode, "tproxy6dnssilent") == 0) {
        setenv("T2S_SILENT_TPROXY6_DNS", "1", 1);
    }
    /*
     * tproxy6rejectrange/tproxy6dnsrange drop only the second captured
     * range's generic TCP reject or TCP :53 reject. The old first-range -C
     * probes still found the first range and approved the backend while
     * 10103-10103 kept using IPv6 TCP directly.
     */
    if (strcmp(mode, "tproxy6rejectrange") == 0) {
        setenv("T2S_SILENT_TPROXY6_REJECT_RANGE", "10103-10103", 1);
    }
    if (strcmp(mode, "tproxy6dnsrange") == 0) {
        setenv("T2S_SILENT_TPROXY6_DNS_RANGE", "10103-10103", 1);
    }
    /*
     * redirquicfail: the filter chain that rejects UDP/443 cannot be created.
     * tproxy6guardfail: the IPv6 TCP reject chain cannot be created. Both
     * would otherwise let traffic leave the device outside the proxy.
     */
    if (strcmp(mode, "redirquicfail") == 0) {
        setenv("T2S_NO_QUIC", "1", 1);
    }
    if (strcmp(mode, "tproxy6guardfail") == 0) {
        setenv("T2S_NO_V6_GUARD", "1", 1);
    }
    /*
     * redir6guardfail: the pure-REDIRECT IPv6 guard cannot be installed while
     * this host has a global IPv6 address, so install_redir_rules() must
     * refuse to start. redir6guardfail4 is the same failure on an IPv4-only
     * host: no IPv6 address exists, so the guard is best-effort and the IPv4
     * redirect may start. redir6ok installs the guard successfully with IPv6
     * present so the rule order can be asserted.
     */
    bool redir6_fail_present = strcmp(mode, "redir6guardfail") == 0 ||
                               strcmp(mode, "redir6partial6") == 0 ||
                               strcmp(mode, "redir6dns6silent") == 0 ||
                               strcmp(mode, "redir6rejectrange") == 0;
    bool redir6_ok = strcmp(mode, "redir6ok") == 0;
    bool redir6_present = redir6_fail_present || redir6_ok;
    bool redir6_absent = strcmp(mode, "redir6guardfail4") == 0 ||
                         strcmp(mode, "redir6partial") == 0;
    bool redir6_partial = strcmp(mode, "redir6partial") == 0 ||
                          strcmp(mode, "redir6partial6") == 0;
    /*
     * redirquicrange drops only the second captured range's UDP/443 REJECT
     * from the IPv4 QUIC chain; redir6rejectrange drops the same range's
     * REJECT rules from the IPv6 guard. The old first-range -C probe still
     * found the first rule and approved the backend while 10103-10103 kept
     * sending QUIC (or IPv6) outside the proxy.
     */
    if (strcmp(mode, "redirquicrange") == 0) {
        setenv("T2S_SILENT_REJECT_RANGE", "10103-10103", 1);
    }
    if (strcmp(mode, "redir6rejectrange") == 0) {
        setenv("T2S_SILENT_REJECT_RANGE6", "10103-10103", 1);
    }
    /*
     * redirtcprange drops only the second captured range's TCP REDIRECT in
     * the nat chain. The old first-range -C probe still found the first rule
     * and approved the backend while 10103-10103's TCP left unproxied.
     */
    if (strcmp(mode, "redirtcprange") == 0) {
        setenv("T2S_SILENT_REDIRECT_RANGE", "10103-10103", 1);
    }
    if (redir6_partial) {
        /* Accept the REJECT -A lines with exit 0 but never install them, so
         * the guard fails its kernel -C verification after the hook is up. */
        setenv("T2S_SILENT_REDIR6_REJECT", "1", 1);
    }
    if (strcmp(mode, "redir6dns6silent") == 0) {
        /* Only the TCP/53 reject is dropped; the new -C probe must still
         * fail the guard instead of letting LAN RETURN carry TCP DNS out. */
        setenv("T2S_SILENT_REDIR6_DNS_TCP", "1", 1);
    }
    if (strcmp(mode, "redir6guardfail") == 0 ||
        strcmp(mode, "redir6guardfail4") == 0) {
        setenv("T2S_NO_REDIR6_GUARD", "1", 1);
    }
    if (redir6_present || redir6_absent) {
        const char *addr = redir6_present
            ? "20010db8000000000000000000000001 02 40 00 00 wlan0\n"
            : "fe800000000000000000000000000001 02 40 20 80 wlan0\n";
        if (write_path(IPV6_ADDR_PATH, addr) != 0) {
            return 1;
        }
    }

    if (strcmp(mode, "redirnodns") == 0 ||
        strcmp(mode, "redirsilentnat") == 0 ||
        strcmp(mode, "redirnatpartial") == 0 ||
        strcmp(mode, "redirquicfail") == 0 ||
        strcmp(mode, "redirquicrange") == 0 ||
        strcmp(mode, "redirtcprange") == 0 ||
        redir6_present || redir6_absent) {
        /*
         * cmd_redir() calls install_redir_rules() with quic_guard=true and
         * has no TUN/TPROXY fallback. With the core DNS listener
         * unavailable (redirnodns), the nat DNAT silently dropped
         * (redirsilentnat), the UDP/443 reject chain unavailable
         * (redirquicfail), one range's UDP/443 reject dropped
         * (redirquicrange), the IPv6 guard unavailable while IPv6 is present
         * (redir6guardfail), or its REJECT rules silently dropped
         * (redir6partial6, redir6rejectrange), install_redir_rules() must
         * refuse to start. On an IPv4-only host (redir6guardfail4,
         * redir6partial) the IPv6 guard is best-effort and the IPv4 redirect
         * must still start.
         */
        bool rc = install_redir_rules("7892", "10123", dns, true);
        if (strcmp(mode, "redirquicrange") == 0 && rc) {
            fprintf(stderr, "install_redir_rules accepted a partially missing "
                    "QUIC reject\n");
            return 1;
        }
        if (strcmp(mode, "redirtcprange") == 0 && rc) {
            fprintf(stderr, "install_redir_rules accepted a partially missing "
                    "TCP redirect\n");
            return 1;
        }
        if (redir6_fail_present && rc) {
            fprintf(stderr, "install_redir_rules accepted an incomplete "
                    "IPv6 guard while IPv6 is present\n");
            return 1;
        }
        if (redir6_ok && !rc) {
            fprintf(stderr, "install_redir_rules failed with a complete "
                    "IPv6 guard\n");
            return 1;
        }
        if (redir6_absent && !rc) {
            fprintf(stderr, "install_redir_rules failed without IPv6\n");
            return 1;
        }
    } else if (strcmp(mode, "tproxysilentnat") == 0 ||
               strcmp(mode, "tproxy6guardfail") == 0) {
        /*
         * Hybrid: the REDIRECT-chain DNAT is silently missing, or the IPv6
         * TCP guard cannot be created. TPROXY must keep :53 marked / refuse
         * to start rather than let traffic bypass the proxy.
         */
        install_redir_rules("7892", "10123", dns, false);
        install_tproxy_rules("10123", "7895", dns, dns6, false);
    } else if (strcmp(mode, "tproxysilentdns") == 0 ||
               strcmp(mode, "tproxydnsrange") == 0) {
        /* Fallback MARK rules are silently dropped; TPROXY must refuse. */
        bool rc = install_tproxy_rules("10123", "7895", dns, dns6, true);
        if (rc) {
            fprintf(stderr, "install_tproxy_rules accepted a silently "
                    "missing DNS fallback MARK\n");
            return 1;
        }
    } else if (strcmp(mode, "tproxyudprange") == 0 ||
               strcmp(mode, "tproxyudp6range") == 0) {
        /* General per-UID UDP MARK rules are silently dropped. */
        bool rc = install_tproxy_rules("10123", "7895", dns, dns6, true);
        if (rc) {
            fprintf(stderr, "install_tproxy_rules accepted a silently "
                    "missing UDP MARK\n");
            return 1;
        }
    } else if (strcmp(mode, "tproxypre4udp") == 0 ||
               strcmp(mode, "tproxypre6tcp") == 0) {
        /* One protocol's PREROUTING TPROXY target is silently dropped. */
        bool rc = install_tproxy_rules("10123", "7895", dns, dns6, true);
        if (rc) {
            fprintf(stderr, "install_tproxy_rules accepted a partially "
                    "missing TPROXY target\n");
            return 1;
        }
    } else if (strcmp(mode, "tproxyrule4") == 0 ||
               strcmp(mode, "tproxyrule6") == 0 ||
               strcmp(mode, "tproxyroute4") == 0 ||
               strcmp(mode, "tproxyroute6") == 0) {
        /* One half of the TPROXY policy routing is silently dropped. */
        bool rc = install_tproxy_rules("10123", "7895", dns, dns6, true);
        if (rc) {
            fprintf(stderr, "install_tproxy_rules accepted a partially "
                    "missing policy route\n");
            return 1;
        }
    } else if (strcmp(mode, "tproxy6nodns") == 0 ||
               strcmp(mode, "tproxy6dnssilent") == 0 ||
               strcmp(mode, "tproxy6rejectrange") == 0 ||
               strcmp(mode, "tproxy6dnsrange") == 0) {
        /*
         * IPv4 has a DNS relay, IPv6 does not. Captured apps' TCP/53 to the
         * router must be rejected ahead of the IPv6 LAN RETURNs, and a
         * partially or silently dropped reject must fail the chain listing.
         */
        bool rc = install_tproxy_rules("10123", "7895", dns, dns6, true);
        if (strcmp(mode, "tproxy6nodns") == 0 && !rc) {
            fprintf(stderr, "install_tproxy_rules failed without an IPv6 "
                    "DNS listener\n");
            return 1;
        }
        if (strcmp(mode, "tproxy6dnssilent") == 0 && rc) {
            fprintf(stderr, "install_tproxy_rules accepted a silently "
                    "missing IPv6 DNS reject\n");
            return 1;
        }
        if ((strcmp(mode, "tproxy6rejectrange") == 0 ||
             strcmp(mode, "tproxy6dnsrange") == 0) && rc) {
            fprintf(stderr, "install_tproxy_rules accepted a partially "
                    "missing IPv6 TCP reject\n");
            return 1;
        }
    } else if (strcmp(mode, "tetherdnsdown") == 0) {
        /*
         * Core DNS listener unavailable for a tether backend. Client :53
         * must enter TPROXY ahead of the LAN bypass instead of leaking to
         * the router, for IPv4 and IPv6 alike.
         */
        install_tether_rules("7896", "", "deny", "02:11:22:33:44:55");
    } else if (strcmp(mode, "tethersilentdns") == 0) {
        /* Both tether fallback DNS families are silently dropped. */
        bool rc = install_tether_rules("7896", "", "off", "");
        if (rc) {
            fprintf(stderr, "install_tether_rules accepted a silently "
                    "missing IPv4/IPv6 DNS fallback\n");
            return 1;
        }
    } else if (strcmp(mode, "tetherdns6silent") == 0) {
        /* IPv4 keeps its DNAT, but the always-on IPv6 fallback is absent. */
        bool rc = install_tether_rules("7896", "127.0.0.1:15353", "off", "");
        if (rc) {
            fprintf(stderr, "install_tether_rules accepted a silently "
                    "missing IPv6 DNS fallback\n");
            return 1;
        }
    } else if (strcmp(mode, "tethertcp4range") == 0 ||
               strcmp(mode, "tetherudp6range") == 0 ||
               strcmp(mode, "tetherdns4range") == 0 ||
               strcmp(mode, "tetherdns6range") == 0) {
        /* One tether interface pattern's rule is silently dropped. */
        bool rc = install_tether_rules("7896", "127.0.0.1:15353", "off", "");
        if (rc) {
            fprintf(stderr, "install_tether_rules accepted a partially "
                    "missing interface rule\n");
            return 1;
        }
    } else if (strcmp(mode, "tetherdnatrange") == 0 ||
               strcmp(mode, "tetherinputrange") == 0 ||
               strcmp(mode, "tetherdroprange") == 0) {
        /* One tether interface pattern's DNS guard rule is silently dropped. */
        bool rc = install_tether_rules("7896", "127.0.0.1:15353", "off", "");
        if (rc) {
            fprintf(stderr, "install_tether_rules accepted a partially "
                    "missing DNS guard rule\n");
            return 1;
        }
    } else if (strcmp(mode, "tethermacdeny") == 0 ||
               strcmp(mode, "tethermacallow") == 0) {
        /* One tether MAC bypass RETURN rule is silently dropped. */
        const char *policy =
            strcmp(mode, "tethermacdeny") == 0 ? "deny" : "allow";
        bool rc = install_tether_rules("7896", "127.0.0.1:15353", policy,
                                       "02:00:00:00:00:01,"
                                       "02:00:00:00:00:02");
        if (rc) {
            fprintf(stderr, "install_tether_rules accepted a silently "
                    "missing MAC bypass\n");
            return 1;
        }
    } else if (strcmp(mode, "tethersilentnat") == 0) {
        /*
         * The tether mangle chain returns :53 before TPROXY, so a DNAT
         * accepted with exit 0 but not installed would leak client DNS.
         * install_tether_rules() must reject the setup; cmd_tether() then
         * fails instead of starting a backend with plaintext DNS.
         */
        install_tether_rules("7896", "127.0.0.1:15353", "off", "");
    } else if (strcmp(mode, "rulesilent4") == 0) {
        /*
         * `ip rule add` exited 0 but the kernel holds no IPv4 uidrange rule.
         * The capture table is never selected and captured UIDs keep using
         * netd's physical default, so install_capture_rules() must reject it.
         */
        if (install_capture_rules(4)) {
            fprintf(stderr, "install_capture_rules accepted a silently "
                    "missing IPv4 policy rule\n");
            return 1;
        }
    } else if (strcmp(mode, "tunsilentnat") == 0 ||
               strcmp(mode, "tunnatpartial") == 0 ||
               strcmp(mode, "tunnohook") == 0 ||
               strcmp(mode, "tunblock4") == 0 ||
               strcmp(mode, "tunok") == 0) {
        /*
         * TUN (ROOT) installs the fake-DNS DNAT from install_routes(). A
         * silently dropped rule or chain hook used to be ignored: the helper
         * still wrote its ready file, fake-IP stopped working, and captured
         * apps' DNS to a LAN resolver left through the throw route in
         * plaintext. install_routes() must report the failure so cmd_run()
         * can refuse to start and the supervisor can fall back.
         */
        bool rc = install_routes("bbtun0", "fdfe:dcba:9876::1/126",
                                 "10123", "198.51.100.2",
                                 "fdfe:dcba:9876::2");
        if ((strcmp(mode, "tunsilentnat") == 0 ||
             strcmp(mode, "tunnohook") == 0) && rc) {
            fprintf(stderr, "install_routes accepted a silently missing "
                    "DNS DNAT or chain hook\n");
            return 1;
        }
        if (strcmp(mode, "tunnatpartial") == 0 && rc) {
            fprintf(stderr, "install_routes accepted a partially missing "
                    "DNS DNAT\n");
            return 1;
        }
        if (strcmp(mode, "tunblock4") == 0 && rc) {
            fprintf(stderr, "install_routes accepted a silently missing "
                    "IPv4 default route\n");
            return 1;
        }
        if (strcmp(mode, "tunok") == 0 && !rc) {
            fprintf(stderr, "install_routes rejected a complete DNS DNAT\n");
            return 1;
        }
    } else if (strcmp(mode, "alltun") == 0 ||
               strcmp(mode, "alltunrootmissing") == 0) {
        bool rc = install_routes("bbtun0", "fdfe:dcba:9876::1/126",
                                 "10123", "198.51.100.2",
                                 "fdfe:dcba:9876::2");
        if (strcmp(mode, "alltunrootmissing") == 0 && rc) {
            fprintf(stderr, "install_routes accepted a capture-all chain "
                    "missing the UID 0 DNS DNAT\n");
            return 1;
        }
        if (strcmp(mode, "alltun") == 0 && !rc) {
            fprintf(stderr, "install_routes rejected capture-all DNS DNAT\n");
            return 1;
        }
    } else {
        if (strcmp(mode, "empty") != 0) {
            install_capture_rules(4);
            install_capture_rules(6);
        }
        install_redir_rules("7892", "10123", dns, false);
        install_tproxy_rules("10123", "7895", dns, dns6, false);
        install_tether_rules("7896", "127.0.0.1:15353", "deny",
                             "02:11:22:33:44:55");
        install_tether_rules("7896", "127.0.0.1:15353", "allow",
                             "02:11:22:33:44:66,02:11:22:33:44:77");
        cleanup_rules(CLEAN_TETHER);
    }

    char bpf[PATH_MAX];
    snprintf(bpf, sizeof(bpf), "%s/bpf.json", work);
    write_bpf_config(bpf, 7890, 7891, "/tmp/bpf", "10123", "token", true);

    /* The PREROUTING TPROXY chain must be unhooked and deleted again; a
     * leftover jump keeps delivering marked packets to a dead listener. */
    cleanup_rules(CLEAN_TPROXY);

    /* Cleanup must consume the count written by load_access_config. */
    cleanup_access_prefs();

    printf("%s\n", bpf);
    return 0;
}
