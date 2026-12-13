/*
 * Host regression for the TPROXY/hybrid IPv6 DNS DNAT chain.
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
    fputs("all\n", file);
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

    if (redirwild) {
        install_redir_rules("7892", "10123", "[::]:15353", false);
        return 0;
    }

    install_backend_dns("10123", dns4, dns6, dns_chain);
    return 0;
}
