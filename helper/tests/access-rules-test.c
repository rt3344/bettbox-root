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

int main(int argc, char **argv) {
    const char *mode = argc > 1 ? argv[1] : "allow";

    if (strcmp(mode, "nonat") == 0) {
        /* Simulate a kernel without the ip6tables nat table. */
        setenv("T2S_NO_V6_NAT", "1", 1);
    }

    /*
     * nodns/redirnodns simulate the core DNS listener still being unavailable
     * when the capture starts (waitForDnsListen() times out and passes empty
     * strings). Both DNS DNAT chains stay absent, so neither the TPROXY
     * mangle chains nor the pure REDIRECT filter chain may let :53 reach the
     * physical network.
     */
    bool no_dns = strcmp(mode, "nodns") == 0 ||
                  strcmp(mode, "redirnodns") == 0;
    const char *dns = no_dns ? "" : "127.0.0.1:15353";
    const char *dns6 = no_dns ? "" : "[::1]:15353";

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
                       strcmp(mode, "tethersilentnat") == 0;
    if (silent_dnat) {
        setenv("T2S_SILENT_DNAT", "1", 1);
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

    if (strcmp(mode, "redirnodns") == 0 ||
        strcmp(mode, "redirsilentnat") == 0 ||
        strcmp(mode, "redirquicfail") == 0) {
        /*
         * cmd_redir() calls install_redir_rules() with quic_guard=true and
         * has no TUN/TPROXY fallback. With the core DNS listener
         * unavailable (redirnodns), the nat DNAT silently dropped
         * (redirsilentnat) or the UDP/443 reject chain unavailable
         * (redirquicfail), install_redir_rules() must refuse to start.
         */
        install_redir_rules("7892", "10123", dns, true);
    } else if (strcmp(mode, "tproxysilentnat") == 0 ||
               strcmp(mode, "tproxy6guardfail") == 0) {
        /*
         * Hybrid: the REDIRECT-chain DNAT is silently missing, or the IPv6
         * TCP guard cannot be created. TPROXY must keep :53 marked / refuse
         * to start rather than let traffic bypass the proxy.
         */
        install_redir_rules("7892", "10123", dns, false);
        install_tproxy_rules("10123", "7895", dns, dns6, false);
    } else if (strcmp(mode, "tethersilentnat") == 0) {
        /*
         * The tether mangle chain returns :53 before TPROXY, so a DNAT
         * accepted with exit 0 but not installed would leak client DNS.
         * install_tether_rules() must reject the setup; cmd_tether() then
         * fails instead of starting a backend with plaintext DNS.
         */
        install_tether_rules("7896", "127.0.0.1:15353", "off", "");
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
