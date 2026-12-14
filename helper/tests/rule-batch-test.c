/*
 * Host regression for batched iptables/ip rule installation.
 *
 * Includes the helper source and runs the real REDIRECT and TUN rule
 * builders against stub `ip`, `iptables` and `iptables-restore` programs in
 * a temporary PATH. With 24 access ranges the old code spawned roughly 170
 * processes per switch; batching must keep the direct invocations to the
 * fixed chain setup/verification and put every per-range rule in the
 * restore/batch file.
 */
#define main root_tun_helper_main
#include "../root-tun.c"
#undef main

#define RANGES 24

static char g_log_path[PATH_MAX];

static void write_text(const char *path, const char *text) {
    FILE *file = fopen(path, "w");
    if (file == NULL) {
        perror(path);
        exit(1);
    }
    fputs(text, file);
    fclose(file);
}

static void write_script(const char *path, const char *text) {
    write_text(path, text);
    if (chmod(path, 0755) != 0) {
        perror(path);
        exit(1);
    }
}

static char *read_all(const char *path) {
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        return NULL;
    }
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return NULL;
    }
    long size = ftell(file);
    rewind(file);
    char *buffer = calloc((size_t) size + 1, 1);
    if (buffer != NULL && size > 0) {
        if (fread(buffer, 1, (size_t) size, file) != (size_t) size) {
            free(buffer);
            buffer = NULL;
        }
    }
    fclose(file);
    return buffer;
}

static size_t count_prefix(const char *text, const char *prefix) {
    size_t count = 0;
    size_t length = strlen(prefix);
    const char *line = text;
    while (line != NULL && *line != '\0') {
        if (strncmp(line, prefix, length) == 0) {
            count++;
        }
        line = strchr(line, '\n');
        if (line != NULL) {
            line++;
        }
    }
    return count;
}

static size_t count_substr(const char *text, const char *needle) {
    size_t count = 0;
    size_t length = strlen(needle);
    for (const char *p = text; (p = strstr(p, needle)) != NULL; p += length) {
        count++;
    }
    return count;
}

static void clear_log(void) {
    write_text(g_log_path, "");
}

static char *log_text(void) {
    char *text = read_all(g_log_path);
    if (text == NULL) {
        fprintf(stderr, "rule-batch-test: cannot read fake log\n");
        exit(1);
    }
    return text;
}

int main(void) {
    char root[] = "/tmp/bettbox-rule-batch-XXXXXX";
    if (mkdtemp(root) == NULL) {
        perror("mkdtemp");
        return 1;
    }
    char work[PATH_MAX];
    char bin[PATH_MAX];
    snprintf(work, sizeof(work), "%s/work", root);
    snprintf(bin, sizeof(bin), "%s/bin", root);
    if (mkdir(work, 0755) != 0 || mkdir(bin, 0755) != 0) {
        perror("mkdir");
        return 1;
    }
    snprintf(g_work, sizeof(g_work), "%s", work);
    snprintf(g_log_path, sizeof(g_log_path), "%s/calls.log", root);
    clear_log();

    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/ip", bin);
    write_script(path,
                 "#!/bin/sh\n"
                 "printf 'IP %s\\n' \"$*\" >> \"$FAKE_LOG\"\n"
                 "case \" $* \" in\n"
                 "  *\" -batch \"*)\n"
                 "    for last; do :; done\n"
                 "    printf 'BATCH-BEGIN\\n' >> \"$FAKE_LOG\"\n"
                 "    cat \"$last\" >> \"$FAKE_LOG\"\n"
                 "    printf 'BATCH-END\\n' >> \"$FAKE_LOG\"\n"
                 "    ;;\n"
                 "  *\" rule show \"*)\n"
                 "    i=0\n"
                 "    while [ \"$i\" -lt 24 ]; do\n"
                 "      echo \"890$i: from all iif lo uidrange 1000-1000 lookup 100\"\n"
                 "      i=$((i + 1))\n"
                 "    done\n"
                 "    ;;\n"
                 "esac\n"
                 "exit 0\n");
    snprintf(path, sizeof(path), "%s/iptables", bin);
    write_script(path,
                 "#!/bin/sh\n"
                 "printf 'IPT %s\\n' \"$*\" >> \"$FAKE_LOG\"\n"
                 "case \" $* \" in\n"
                 "  *\" -S \"*)\n"
                 "    chain=\"\"\n"
                 "    prev=\"\"\n"
                 "    for arg; do\n"
                 "      [ \"$prev\" = \"-S\" ] && chain=$arg\n"
                 "      prev=$arg\n"
                 "    done\n"
                 "    [ -n \"$chain\" ] || exit 1\n"
                 "    grep -F -- \"-A $chain \" \"$FAKE_LOG\" 2>/dev/null\n"
                 "    grep -F -- \"IPT -w 2 -t nat -A $chain \" \"$FAKE_LOG\" "
                 "2>/dev/null | sed 's/^IPT -w 2 -t nat //'\n"
                 "    ;;\n"
                 "esac\n"
                 "exit 0\n");
    snprintf(path, sizeof(path), "%s/ip6tables", bin);
    write_script(path,
                 "#!/bin/sh\n"
                 "printf 'IPT6 %s\\n' \"$*\" >> \"$FAKE_LOG\"\n"
                 "case \" $* \" in\n"
                 "  *\" -S \"*)\n"
                 "    chain=\"\"\n"
                 "    prev=\"\"\n"
                 "    for arg; do\n"
                 "      [ \"$prev\" = \"-S\" ] && chain=$arg\n"
                 "      prev=$arg\n"
                 "    done\n"
                 "    [ -n \"$chain\" ] || exit 1\n"
                 "    grep -F -- \"-A $chain \" \"$FAKE_LOG\" 2>/dev/null\n"
                 "    grep -F -- \"IPT6 -w 2 -t nat -A $chain \" \"$FAKE_LOG\" "
                 "2>/dev/null | sed 's/^IPT6 -w 2 -t nat //'\n"
                 "    ;;\n"
                 "esac\n"
                 "exit 0\n");
    snprintf(path, sizeof(path), "%s/iptables-restore", bin);
    write_script(path,
                 "#!/bin/sh\n"
                 "printf 'RESTORE4 %s\\n' \"$*\" >> \"$FAKE_LOG\"\n"
                 "for last; do :; done\n"
                 "cat \"$last\" >> \"$FAKE_LOG\"\n"
                 "exit 0\n");
    snprintf(path, sizeof(path), "%s/ip6tables-restore", bin);
    write_script(path,
                 "#!/bin/sh\n"
                 "printf 'RESTORE6 %s\\n' \"$*\" >> \"$FAKE_LOG\"\n"
                 "for last; do :; done\n"
                 "cat \"$last\" >> \"$FAKE_LOG\"\n"
                 "exit 0\n");

    setenv("FAKE_LOG", g_log_path, 1);
    char new_path[PATH_MAX * 2];
    snprintf(new_path, sizeof(new_path), "%s:%s", bin, getenv("PATH"));
    setenv("PATH", new_path, 1);

    char ranges[2048];
    size_t used = 0;
    for (int i = 0; i < RANGES; i++) {
        used += (size_t) snprintf(ranges + used, sizeof(ranges) - used,
                                  "%d-%d\n", 1000 + i, 1000 + i);
    }
    snprintf(path, sizeof(path), "%s/access-mode", work);
    write_text(path, "allow\n");
    snprintf(path, sizeof(path), "%s/access-ranges", work);
    write_text(path, ranges);

    load_access_config("10403");
    if (g_access_range_count != RANGES) {
        fprintf(stderr, "rule-batch-test: expected %d ranges, got %zu\n",
                RANGES, g_access_range_count);
        return 1;
    }

    /* TUN capture rules: one `ip -batch`, delivered in one line list. */
    clear_log();
    if (!install_capture_rules(4)) {
        fprintf(stderr, "rule-batch-test: capture rules failed\n");
        return 1;
    }
    char *log = log_text();
    if (count_prefix(log, "IP ") != 2) {
        fprintf(stderr, "rule-batch-test: capture rules used %zu ip calls\n",
                count_prefix(log, "IP "));
        free(log);
        return 1;
    }
    if (count_substr(log, "rule add pref 8900 iif lo uidrange 1000-1000") != 1 ||
        count_substr(log, "rule add pref 8923 iif lo uidrange 1023-1023") != 1) {
        fprintf(stderr, "rule-batch-test: capture batch contents wrong\n");
        free(log);
        return 1;
    }
    free(log);

    /* REDIRECT + QUIC + IPv6 guard: per-range rules must be in three
     * restore files, not hundreds of iptables invocations. */
    clear_log();
    if (!install_redir_rules("7894", "10403", "127.0.0.1:15353", true)) {
        fprintf(stderr, "rule-batch-test: redirect rules failed\n");
        return 1;
    }
    log = log_text();
    size_t direct = count_prefix(log, "IPT ") + count_prefix(log, "IPT6 ");
    size_t restore4 = count_prefix(log, "RESTORE4 ");
    size_t restore6 = count_prefix(log, "RESTORE6 ");
    /* The LAN bypass is a fixed set of direct RETURNs (8 in REDIRECT plus 8
     * in QUIC) and must not grow with the access list. Everything per-range
     * still has to stay in the three restore files. */
    if (direct > 48) {
        fprintf(stderr, "rule-batch-test: %zu direct iptables calls\n", direct);
        free(log);
        return 1;
    }
    if (restore4 != 2 || restore6 != 1) {
        fprintf(stderr, "rule-batch-test: restore calls v4=%zu v6=%zu\n",
                restore4, restore6);
        free(log);
        return 1;
    }
    if (count_substr(log, "-A BETTBOX_REDIR -p tcp -m owner "
                          "--uid-owner 1000-1000 -j REDIRECT --to-ports 7894") != 1) {
        fprintf(stderr, "rule-batch-test: missing TCP redirect line\n");
        free(log);
        return 1;
    }
    if (count_substr(log, "-A BETTBOX_QUIC -p udp --dport 443") != RANGES) {
        fprintf(stderr, "rule-batch-test: QUIC rule count wrong\n");
        free(log);
        return 1;
    }
    if (count_substr(log, "-A BETTBOX_REDIR6 -p tcp -m owner") != RANGES ||
        count_substr(log, "-A BETTBOX_REDIR6 -p tcp --dport 53 -m owner") !=
            RANGES) {
        fprintf(stderr, "rule-batch-test: IPv6 guard count wrong\n");
        free(log);
        return 1;
    }
    free(log);

    /* Cleanup of the previous access prefs: two forced batches, not 2*N
     * separate `ip rule del` calls. */
    snprintf(path, sizeof(path), "%s/access-prefs", work);
    char prefs[32];
    snprintf(prefs, sizeof(prefs), "%d\n", RANGES);
    write_text(path, prefs);
    clear_log();
    cleanup_access_prefs();
    log = log_text();
    if (count_prefix(log, "IP ") != 2) {
        fprintf(stderr, "rule-batch-test: cleanup used %zu ip calls\n",
                count_prefix(log, "IP "));
        free(log);
        return 1;
    }
    if (count_substr(log, "-force -batch") != 2) {
        fprintf(stderr, "rule-batch-test: cleanup is not forced\n");
        free(log);
        return 1;
    }
    if (count_substr(log, "rule del pref 8900") != 2 ||
        count_substr(log, "rule del pref 8923") != 2) {
        fprintf(stderr, "rule-batch-test: cleanup batch contents wrong\n");
        free(log);
        return 1;
    }
    free(log);

    printf("rule-batch-test: all checks passed\n");
    return 0;
}
