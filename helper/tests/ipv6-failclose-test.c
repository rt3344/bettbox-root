/*
 * Host regression: TUN(ROOT) must never leak IPv6 around the tunnel when
 * the policy default route cannot be installed.
 *
 * Includes the real helper and stubs `ip` in a temporary PATH. In "fail"
 * mode the stub rejects only the IPv6
 *   route replace default dev bbtun0 table 100
 * call. The capture rules must still be attempted, and the capture table
 * must get an unreachable default so IPv6 is dropped instead of following
 * netd's physical default route. In "route" mode the route succeeds and no
 * unreachable fallback may be installed.
 */
#define main root_tun_helper_main
#include "../root-tun.c"
#undef main

static char g_calls[PATH_MAX];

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

static bool calls_contain(const char *needle) {
    char *text = read_all(g_calls);
    bool found = text != NULL && strstr(text, needle) != NULL;
    free(text);
    return found;
}

static bool log_contains(const char *needle) {
    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/root-tun.log", g_work);
    char *text = read_all(path);
    bool found = text != NULL && strstr(text, needle) != NULL;
    free(text);
    return found;
}

static void dump(const char *path) {
    char *text = read_all(path);
    if (text != NULL) {
        fprintf(stderr, "--- %s ---\n%s", path, text);
        free(text);
    }
}

static void expect_contains(const char *name, const char *needle) {
    if (!calls_contain(needle)) {
        fprintf(stderr, "FAIL [%s]: missing call /%s/\n", name, needle);
        dump(g_calls);
        exit(1);
    }
}

static void expect_log(const char *name, const char *needle) {
    if (!log_contains(needle)) {
        fprintf(stderr, "FAIL [%s]: missing log /%s/\n", name, needle);
        char path[PATH_MAX];
        snprintf(path, sizeof(path), "%s/root-tun.log", g_work);
        dump(path);
        exit(1);
    }
}

int main(int argc, char **argv) {
    const bool fail6 = argc > 1 && strcmp(argv[1], "fail") == 0;
    const bool fail_rules = argc > 1 && strcmp(argv[1], "rules") == 0;
    const bool blockfail = argc > 1 && strcmp(argv[1], "blockfail") == 0;
    const bool rulesilent = argc > 1 && strcmp(argv[1], "rulesilent") == 0;
    const char *name =
        rulesilent ? "rulesilent"
                   : blockfail ? "blockfail"
                               : fail6 ? "fail" : fail_rules ? "rules" : "route";

    char root[] = "/tmp/bettbox-ipv6-failclose-XXXXXX";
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
    snprintf(g_calls, sizeof(g_calls), "%s/calls.log", root);
    write_text(g_calls, "");
    open_log();

    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/ip", bin);
    write_script(path,
                 "#!/bin/sh\n"
                 "printf 'IP %s\\n' \"$*\" >> \"$TEST_LOG\"\n"
                 "case \" $* \" in\n"
                 "  *\" link show \"*) echo \"2: bbtun0: <UP> mtu 9000\"; exit 0 ;;\n"
                 "  *\" -6 route show default table 100 \"*)\n"
                 "    case \"${TEST_ROUTE_STATE:-dev}\" in\n"
                 "      dev) echo \"default dev bbtun0 table 100\" ;;\n"
                 "      unreachable) echo \"unreachable default table 100\" ;;\n"
                 "    esac\n"
                 "    exit 0 ;;\n"
                 "  *\" route show default table 100 \"*)\n"
                 "    if [ \"${TEST_NO_V4_DEFAULT:-0}\" != 1 ]; then\n"
                 "      echo \"default dev bbtun0 table 100\"\n"
                 "    fi\n"
                 "    exit 0 ;;\n"
                 "  *\" -6 rule show \"*)\n"
                 "    n=$(grep -c '^BATCH6 rule add .*uidrange .*lookup 100$' \"$TEST_LOG\" 2>/dev/null || true)\n"
                 "    [ \"${TEST_RULES_STATE6:-ok}\" = none ] && n=0\n"
                 "    i=0\n"
                 "    while [ \"$i\" -lt \"$n\" ]; do\n"
                 "      echo \"890$i: from all iif lo uidrange 1-$i lookup 100\"\n"
                 "      i=$((i + 1))\n"
                 "    done\n"
                 "    exit 0 ;;\n"
                 "  *\" rule show \"*)\n"
                 "    n=$(grep -c '^BATCH4 rule add .*uidrange .*lookup 100$' \"$TEST_LOG\" 2>/dev/null || true)\n"
                 "    i=0\n"
                 "    while [ \"$i\" -lt \"$n\" ]; do\n"
                 "      echo \"890$i: from all iif lo uidrange 1-$i lookup 100\"\n"
                 "      i=$((i + 1))\n"
                 "    done\n"
                 "    exit 0 ;;\n"
                 "esac\n"
                 "if [ \"${TEST_FAIL6:-0}\" = 1 ]; then\n"
                 "  case \" $* \" in\n"
                 "    *\" -6 route replace default dev bbtun0 table 100 \"*) exit 1 ;;\n"
                 "  esac\n"
                 "fi\n"
                 "if [ \"${TEST_FAIL6_RULES:-0}\" = 1 ]; then\n"
                 "  case \" $* \" in\n"
                 "    *\" -6 -batch \"*) exit 1 ;;\n"
                 "    *\" -6 rule add \"*) exit 1 ;;\n"
                 "  esac\n"
                 "fi\n"
                 "case \" $* \" in\n"
                 "  *\" -batch \"*)\n"
                 "    family=4\n"
                 "    case \" $* \" in *\" -6 \"*) family=6 ;; esac\n"
                 "    for last; do :; done\n"
                 "    while IFS= read -r line; do\n"
                 "      [ -n \"$line\" ] || continue\n"
                 "      printf 'BATCH%s %s\\n' \"$family\" \"$line\" >> \"$TEST_LOG\"\n"
                 "    done < \"$last\"\n"
                 "    ;;\n"
                 "esac\n"
                 "exit 0\n");
    for (const char *tool = "iptables"; tool != NULL;
         tool = strcmp(tool, "iptables") == 0 ? "ip6tables" : NULL) {
        snprintf(path, sizeof(path), "%s/%s", bin, tool);
        write_script(path,
                     "#!/bin/sh\n"
                     "printf '%s %s\\n' \"$(basename \"$0\")\" \"$*\" "
                     ">> \"$TEST_LOG\"\n"
                     "case \" $* \" in\n"
                     "  *\" -S \"*)\n"
                     "    chain=\"\"\n"
                     "    prev=\"\"\n"
                     "    for arg; do\n"
                     "      [ \"$prev\" = \"-S\" ] && chain=$arg\n"
                     "      prev=$arg\n"
                     "    done\n"
                     "    [ -n \"$chain\" ] || exit 1\n"
                     "    name=$(basename \"$0\")\n"
                     "    grep -F -- \"$name -w 2 -t nat -A $chain \" "
                     "\"$TEST_LOG\" 2>/dev/null |\n"
                     "      sed \"s/^$name -w 2 -t nat //\"\n"
                     "    exit 0 ;;\n"
                     "  *\" -C \"*) exit 0 ;;\n"
                     "esac\n"
                     "exit 0\n");
    }

    setenv("TEST_LOG", g_calls, 1);
    setenv("TEST_FAIL6", (fail6 || blockfail) ? "1" : "0", 1);
    setenv("TEST_FAIL6_RULES", fail_rules ? "1" : "0", 1);
    setenv("TEST_RULES_STATE6", rulesilent ? "none" : "ok", 1);
    setenv("TEST_ROUTE_STATE",
           blockfail ? "none"
                     : (fail6 || fail_rules) ? "unreachable" : "dev",
           1);
    char new_path[PATH_MAX * 2];
    snprintf(new_path, sizeof(new_path), "%s:%s", bin, getenv("PATH"));
    setenv("PATH", new_path, 1);

    snprintf(path, sizeof(path), "%s/access-mode", work);
    write_text(path, "allow\n");
    snprintf(path, sizeof(path), "%s/access-ranges", work);
    write_text(path, "10123-10123\n10124-10124\n");
    load_access_config("10403");
    if (g_access_range_count != 2) {
        fprintf(stderr, "ipv6-failclose-test: expected 2 ranges, got %zu\n",
                g_access_range_count);
        return 1;
    }
    write_text(g_calls, "");

    bool routed = install_routes("bbtun0", "fdfe:dcba:9876::1/126", "10403",
                                 "198.51.100.2", "fdfe:dcba:9876::2");

    expect_contains(name, "IP -6 route replace default dev bbtun0 table 100");
    if (blockfail) {
        /*
         * The tunnel default was rejected, and the unreachable fallback was
         * accepted with exit 0 but never reached the kernel. Table 100 then
         * has no default route at all, so the policy lookup falls through to
         * netd's physical IPv6 default. install_routes() must report failure.
         */
        if (routed) {
            fprintf(stderr, "FAIL [blockfail]: install_routes accepted a "
                            "silently missing IPv6 default route\n");
            dump(g_calls);
            return 1;
        }
        expect_contains(name,
                        "IP -6 route replace unreachable default table 100");
        expect_contains(name, "IP -6 route show default table 100");
        expect_log(name, "IPv6 capture table has no usable default route");
        puts("ipv6-failclose-test: ok");
        return 0;
    }
    if (fail_rules) {
        /*
         * Both the batch and the per-line fallback reject IPv6 policy rules:
         * the capture table would never be reached and captured UIDs would
         * use netd's physical IPv6 default, so the helper must report failure
         * instead of letting cmd_run() write its ready file.
         */
        expect_contains(name, "IP -6 rule add pref 8900 iif lo uidrange 10123-10123");
        if (routed) {
            fprintf(stderr, "FAIL [rules]: install_routes accepted missing "
                            "IPv6 capture rules\n");
            dump(g_calls);
            return 1;
        }
        expect_log(name, "IPv6 capture rules not installed");
        puts("ipv6-failclose-test: ok");
        return 0;
    }
    if (rulesilent) {
        /*
         * `ip rule add` returned 0 for both families, but the kernel holds
         * no IPv6 uidrange rules. The capture table is never selected and
         * captured UIDs keep using netd's physical IPv6 default, so
         * install_routes() must report failure instead of writing ready.
         */
        if (routed) {
            fprintf(stderr, "FAIL [rulesilent]: install_routes accepted "
                            "silently missing IPv6 capture rules\n");
            dump(g_calls);
            return 1;
        }
        expect_contains(name, "IP -6 rule show");
        expect_log(name, "capture rules missing from kernel");
        puts("ipv6-failclose-test: ok");
        return 0;
    }
    if (!routed) {
        fprintf(stderr, "FAIL [%s]: install_routes returned false\n", name);
        dump(g_calls);
        return 1;
    }
    expect_contains(name, "BATCH6 rule add pref 8900 iif lo uidrange 10123-10123");
    if (fail6) {
        expect_contains(name,
                        "IP -6 route replace unreachable default table 100");
        expect_log(name, "IPv6 black-holed");
    } else {
        if (calls_contain("IP -6 route replace unreachable default table 100")) {
            fprintf(stderr, "FAIL [route]: unexpected unreachable fallback\n");
            dump(g_calls);
            return 1;
        }
        expect_log(name, "IPv6 routing installed");
    }
    puts("ipv6-failclose-test: ok");
    return 0;
}
