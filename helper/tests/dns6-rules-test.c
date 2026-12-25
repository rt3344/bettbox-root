/*
 * Host regression for the TUN/TPROXY/hybrid IPv6 DNS DNAT chains.
 *
 * Includes the helper source so the static rule builder can be exercised
 * without a device or root. scripts/test-root-dns6.sh puts stub
 * iptables/ip6tables in PATH; they append the exact argv to $T2S_LOG.
 *
 * The DNS rules are access-controlled: only the UID ranges written by the
 * app may be DNATed. Seed a two-range allow set (all UIDs except the app)
 * the same way RootPlugin.kt does, then let the real loader read it back.
 */
#define main root_tun_helper_main
#include "../root-tun.c"
#undef main

static int failures;

static int expect_dest(int family, const char *input, const char *want) {
    char out[128];
    if (!dns_destination(family, input, out, sizeof(out))) {
        fprintf(stderr, "FAIL dns_destination(%d, %s): rejected\n", family,
                input);
        return ++failures;
    }
    if (strcmp(out, want) != 0) {
        fprintf(stderr, "FAIL dns_destination(%d, %s) = %s, want %s\n",
                family, input, out, want);
        return ++failures;
    }
    return failures;
}

static int reject_dest(int family, const char *input) {
    char out[128];
    if (dns_destination(family, input, out, sizeof(out))) {
        fprintf(stderr, "FAIL dns_destination(%d, %s) = %s, want rejection\n",
                family, input, out);
        return ++failures;
    }
    return failures;
}

/*
 * The TUN backend passes the fake DNS addresses from the core options:
 * "198.51.100.2" and "fdfe:dcba:9876::2", i.e. bare hosts with no port.
 * The DNAT rules match --dport 53, so an omitted port must stay 53.
 */
static int check_destinations(void) {
    expect_dest(4, "198.51.100.2", "198.51.100.2:53");
    expect_dest(6, "fdfe:dcba:9876::2", "[fdfe:dcba:9876::2]:53");
    expect_dest(4, "127.0.0.1:15353", "127.0.0.1:15353");
    expect_dest(6, "[::1]:15353", "[::1]:15353");
    expect_dest(4, "[::]:15353", "127.0.0.1:15353");
    expect_dest(6, "[::]:15353", "[::1]:15353");
    expect_dest(4, "0.0.0.0", "127.0.0.1:53");
    expect_dest(6, "::", "[::1]:53");
    expect_dest(4, "::", "127.0.0.1:53");
    reject_dest(4, "fdfe:dcba:9876::2");
    reject_dest(6, "127.0.0.1:15353");
    reject_dest(6, "[::1]:notaport");
    reject_dest(4, "");
    return failures;
}

int main(int argc, char **argv) {
    const char *mode = argc > 1 ? argv[1] : "tproxy";
    const bool wildcard = strcmp(mode, "wildcard") == 0;
    const bool v4only = strcmp(mode, "v4only") == 0;
    const bool redirwild = strcmp(mode, "redirwild") == 0;
    const char *dns4 = wildcard ? "[::]:15353" : "127.0.0.1:15353";
    const char *dns6 = "[::1]:15353";
    if (wildcard || v4only || strcmp(mode, "nov6") == 0) {
        /* wildcard: the core only reports the dual-stack listener;
         * v4only/nov6: there is no IPv6 relay to redirect to. */
        dns6 = "";
    }
    bool dns_chain = strcmp(mode, "hybrid") != 0;

    char work[] = "/tmp/bettbox-dns6-XXXXXX";
    if (mkdtemp(work) == NULL) {
        perror("mkdtemp");
        return 1;
    }
    snprintf(g_work, sizeof(g_work), "%s", work);

    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/access-mode", work);
    FILE *file = fopen(path, "w");
    if (file == NULL) {
        perror("access-mode");
        return 1;
    }
    const char *access_mode = "all\n";
    if (strcmp(mode, "allow") == 0) {
        access_mode = "allow\n";
    } else if (strcmp(mode, "deny") == 0) {
        access_mode = "deny\n";
    }
    fputs(access_mode, file);
    fclose(file);

    snprintf(path, sizeof(path), "%s/access-ranges", work);
    file = fopen(path, "w");
    if (file == NULL) {
        perror("access-ranges");
        return 1;
    }
    fputs("1-10122\n10124-4294967294\n", file);
    fclose(file);

    load_access_config("10123");

    if (strcmp(mode, "dest") == 0) {
        return check_destinations() == 0 ? 0 : 1;
    }

    if (redirwild) {
        install_redir_rules("7892", "10123", "[::]:15353", false);
        return 0;
    }

    if (strcmp(mode, "tun") == 0) {
        /* The exact arguments RootPlugin.kt passes for TUN(ROOT). */
        bool v4 = install_dns_chain(4, "10123", "198.51.100.2");
        bool v6 = install_dns_chain(6, "10123", "fdfe:dcba:9876::2");
        return v4 && v6 ? 0 : 1;
    }

    install_backend_dns("10123", dns4, dns6, dns_chain, NULL, NULL);
    return 0;
}
