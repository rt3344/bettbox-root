/*
 * Bettbox root TUN helper.
 *
 * Runs as root. Opens /dev/net/tun, configures the interface and hands the
 * descriptor to the app process over the abstract unix socket created by
 * RootPlugin.kt. Policy routing is installed only after the app has started
 * its in-process TUN stack (the app writes <work>/root-tun.go), so traffic is
 * never redirected into a tunnel that has no reader.
 *
 * The helper stays alive as a watchdog: when the app process disappears it
 * removes every rule/route it installed and closes the descriptor.
 *
 * Modes:
 *   run <socket> <tun> <ipv4-cidr> <mtu> <uid> <pid> <work> <dns> [ipv6-cidr]
 *   redir <work> <port> <uid> <pid> <dns>
 *   tproxy <work> <redir-port> <mixed> <port> <uid> <pid> <dns>
 *          <hev-tproxy-binary> [dns6]
 *   hybrid <work> <redir-port> <mixed> <tproxy-port> <uid> <pid> <dns>
 *          <hev-tproxy-binary> [dns6]
 *   bpf2socks <work> <mixed> <bridge> <uid> <pid> <bpf2socks-binary>
 *   tether <work> <mixed> <port> <uid> <pid> <hev-tproxy-binary> [dns-port]
 *   cleanup <work> [tether]
 *
 * ipv6-cidr may be "-" when IPv6 capture is disabled. In that case IPv6 is
 * black-holed while the tunnel is active instead of leaking around it.
 */

#define _GNU_SOURCE
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/if.h>
#include <linux/if_tun.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/types.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

/* Tests point these at stubs; the device always uses the platform binaries. */
#ifndef IP_PATH
#define IP_PATH "/system/bin/ip"
#endif
#ifndef IPTABLES_RESTORE_PATH
#define IPTABLES_RESTORE_PATH "/system/bin/iptables-restore"
#endif
#ifndef IP6TABLES_RESTORE_PATH
#define IP6TABLES_RESTORE_PATH "/system/bin/ip6tables-restore"
#endif
/* Tests point this at a fixture; the device reads the kernel address list. */
#ifndef IPV6_ADDR_PATH
#define IPV6_ADDR_PATH "/proc/net/if_inet6"
#endif

#define TABLE "100"
#define PREF_BYPASS_APP "8800"
#define PREF_BYPASS_ROOT "8801"
#define PREF_BYPASS_MARK "8802"
#define PREF_TUN4 "8810"
#define PREF_TUN4_HI "8811"
#define PREF_TUN6 "8812"
#define PREF_TUN6_HI "8813"
#define FWMARK "0x2020"
#define CHAIN_NAME "BETTBOX_TUN"
#define REDIR_CHAIN "BETTBOX_REDIR"
#define QUIC_CHAIN "BETTBOX_QUIC"
#define REDIR6_CHAIN "BETTBOX_REDIR6"
#define TPROXY_CHAIN "BETTBOX_TPROXY"
#define TPROXY_PRE_CHAIN "BETTBOX_TPROXY_PRE"
/* Local IPv6 TCP cannot be handed to a TPROXY listener: the route is resolved
 * at connect() from the socket mark, before mangle OUTPUT can mark the packet.
 * Selected UIDs get a TCP reset here so Happy Eyeballs falls back to IPv4,
 * where REDIRECT owns TCP. */
#define TPROXY6_GUARD "BETTBOX_TPROXY6"
#define TPROXY_TABLE "1088"
#define TPROXY_MARK "0x4b42"
#define TPROXY_MARK_MASK "0xffff"
#define PREF_TPROXY4 "8830"
#define PREF_TPROXY6 "8831"
/* Installed basename of the hev listener (see RootPlugin.kt TPROXY_TMP_BINARY
 * and TETHER_TPROXY_TMP_BINARY). A pid file alone is not trusted: an app
 * update can leave the child alive and recycle the pid. Both names contain
 * this marker, so every TPROXY/hybrid/tether cleanup can verify the target. */
#define TPROXY_CHILD_MARKER "bettbox-hev-tproxy"

/*
 * Tethered clients (Wi-Fi hotspot, USB, Bluetooth) arrive on PREROUTING and
 * have no app UID, so they cannot use the OUTPUT-based rules above. A
 * separate hev listener (tether mode) receives them with TPROXY. The port,
 * mark and routing table are deliberately distinct from the local TPROXY
 * backend: both helpers can run at once without sharing cleanup state.
 */
#define TETHER_CHAIN "BETTBOX_TETHER"
#define TETHER_DNS_CHAIN "BETTBOX_TETHER_DNS"
#define TETHER_IN_CHAIN "BETTBOX_TETHER_IN"
#define TETHER_TABLE "1089"
#define TETHER_MARK "0x5442"
#define TETHER_MARK_MASK "0xffff"
#define PREF_TETHER4 "8840"
#define PREF_TETHER6 "8841"
#define MAX_TETHER_IFACES 32
/* Keep the allowlist in one iptables rule below the legacy 1 KB rule limit. */
#define MAX_TETHER_MACS 16

/*
 * Access-control capture rules. IPv4 and IPv6 use the same preference
 * numbers (the two rule tables are independent). 8900..9923 stays below the
 * Android netd range (10000+) and above the legacy TUN/TPROXY preferences.
 */
#define PREF_ACCESS_BASE 8900
#define MAX_ACCESS_RANGES 1024
#define MAX_ACCESS_UIDS 8192

enum cleanup_scope {
    CLEAN_ALL,
    CLEAN_TUN,
    CLEAN_REDIR,
    CLEAN_TPROXY,
    CLEAN_HYBRID,
    CLEAN_BPF,
    CLEAN_TETHER,
};

static FILE *g_log;
static char g_work[PATH_MAX];
static char g_pid_path[PATH_MAX];
static bool g_pid_written;
static enum cleanup_scope g_scope = CLEAN_ALL;
static int g_tun_fd = -1;
static volatile sig_atomic_t g_stop;
static volatile sig_atomic_t g_child_pid;
static bool g_child_graceful;

struct uid_range {
    unsigned long long start;
    unsigned long long end;
};

static struct uid_range g_access_ranges[MAX_ACCESS_RANGES];
static size_t g_access_range_count;
static unsigned long long g_access_uids[MAX_ACCESS_UIDS];
static size_t g_access_uid_count;
static int g_access_mode = 2; /* 2 global, 1 allow, 0 deny (bpf2socks) */
static bool g_access_loaded;
/*
 * Whether the REDIRECT chain really owns the IPv4 :53 DNAT after the last
 * install_redir_rules(). TPROXY/hybrid must not return DNS to the physical
 * network when that DNAT is absent; the flag is set fail-closed after a
 * kernel -C probe, not from the command exit code.
 */
static bool g_redir_dns_installed;

static void cleanup_all(void);
static void cleanup_rules(enum cleanup_scope scope);
static bool dns_destination(int family, const char *listen, char *out,
                            size_t out_size);

static void log_msg(const char *fmt, ...) {
    char line[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);

    if (g_log) {
        time_t now = time(NULL);
        struct tm tm;
        localtime_r(&now, &tm);
        fprintf(g_log, "%02d:%02d:%02d %s\n", tm.tm_hour, tm.tm_min,
                tm.tm_sec, line);
        fflush(g_log);
    }
    fprintf(stderr, "%s\n", line);
}

static void write_error(const char *fmt, ...) {
    char msg[768];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    log_msg("ERROR: %s", msg);
    if (g_work[0] != '\0') {
        char path[PATH_MAX];
        snprintf(path, sizeof(path), "%s/root.status", g_work);
        FILE *file = fopen(path, "w");
        if (file) {
            fprintf(file, "ERROR: %s\n", msg);
            fclose(file);
        }
    }
}

static void access_path(const char *name, char *out, size_t size) {
    snprintf(out, size, "%s/%s", g_work, name);
}

static void cleanup_access_prefs(void);

static void add_access_range(unsigned long long start,
                             unsigned long long end) {
    if (start < 1ULL) {
        start = 1ULL;
    }
    if (end > 4294967294ULL) {
        end = 4294967294ULL;
    }
    if (start > end) {
        return;
    }
    if (g_access_range_count >= MAX_ACCESS_RANGES) {
        static bool warned;
        if (!warned) {
            log_msg("access control: more than %d ranges, extra ranges ignored",
                    MAX_ACCESS_RANGES);
            warned = true;
        }
        return;
    }
    g_access_ranges[g_access_range_count].start = start;
    g_access_ranges[g_access_range_count].end = end;
    g_access_range_count++;
}

static void default_access_ranges(unsigned long long app_uid) {
    g_access_range_count = 0;
    if (app_uid > 1ULL) {
        add_access_range(1ULL, app_uid - 1ULL);
    }
    if (app_uid < 4294967294ULL) {
        add_access_range(app_uid + 1ULL, 4294967294ULL);
    }
}

static bool parse_access_range(const char *line, struct uid_range *out) {
    char *end = NULL;
    errno = 0;
    unsigned long long low = strtoull(line, &end, 10);
    if (errno != 0 || end == line || *end != '-') {
        return false;
    }
    const char *high_start = end + 1;
    unsigned long long high = strtoull(high_start, &end, 10);
    if (errno != 0 || end == high_start || high > 4294967294ULL) {
        return false;
    }
    while (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n') {
        end++;
    }
    if (*end != '\0') {
        return false;
    }
    if (low < 1ULL) {
        low = 1ULL;
    }
    if (low > high) {
        return false;
    }
    out->start = low;
    out->end = high;
    return true;
}

/*
 * Match an `--uid-owner` value from `iptables -S` against a requested range.
 *
 * iptables stores a single UID as min == max and prints it back as one
 * number: `--uid-owner 10003-10003` is listed as `--uid-owner 10003`. The
 * verifiers used to compare the listed text with the `start-end` form, so
 * every per-UID check failed on a real kernel even though the rules were
 * installed. Parse the value and compare numerically instead.
 */
static bool uid_owner_matches(const char *value, unsigned long long start,
                              unsigned long long end) {
    char *next = NULL;
    errno = 0;
    unsigned long long low = strtoull(value, &next, 10);
    if (errno != 0 || next == value) {
        return false;
    }
    unsigned long long high = low;
    if (*next == '-') {
        const char *high_start = next + 1;
        high = strtoull(high_start, &next, 10);
        if (errno != 0 || next == high_start) {
            return false;
        }
    }
    if (*next != '\0' && *next != ' ' && *next != '\t' && *next != '\r' &&
        *next != '\n') {
        return false;
    }
    return low == start && high == end;
}

/*
 * Parse one MARK value token, either `0x4b42` or `0x4b42/0xffffffff`.
 * Compare numerically; a different mark or a masked write is not
 * equivalent to the full capture mark.
 */
static bool mark_token_matches(const char *token, const char *mark) {
    char *end = NULL;
    errno = 0;
    unsigned long want = strtoul(mark, NULL, 0);
    unsigned long got = strtoul(token, &end, 0);
    if (errno != 0 || end == token || got != want) {
        return false;
    }
    if (*end == '/') {
        const char *mask_text = end + 1;
        char *mask_end = NULL;
        errno = 0;
        unsigned long mask = strtoul(mask_text, &mask_end, 0);
        if (errno != 0 || mask_end == mask_text || mask != 0xffffffffUL) {
            return false;
        }
        end = mask_end;
    }
    return *end == '\0' || *end == ' ' || *end == '\t' || *end == '\r' ||
           *end == '\n';
}

/*
 * Match `option value` as two whole tokens in an `iptables -S` line.
 *
 * iptables does not preserve the order the options were given in and may
 * fill in defaults. HyperOS lists
 * `-j TPROXY --on-port 7896 --tproxy-mark ...` as
 * `-j TPROXY --on-port 7896 --on-ip 0.0.0.0 --tproxy-mark ...`, and
 * `-i ap+ -d 127.0.0.0/8 -j DROP` as `-d 127.0.0.0/8 -i ap+ -j DROP`.
 * Verifiers that looked for a fixed substring reported installed rules as
 * missing, so TPROXY and tether refused to start.
 */
static bool rule_arg_matches(const char *line, const char *option,
                             const char *value) {
    size_t option_len = strlen(option);
    size_t value_len = strlen(value);
    const char *p = line;
    while ((p = strstr(p, option)) != NULL) {
        bool starts_token = p == line || p[-1] == ' ' || p[-1] == '\t';
        bool ends_option = p[option_len] == ' ' || p[option_len] == '\t';
        if (starts_token && ends_option) {
            const char *v = p + option_len;
            while (*v == ' ' || *v == '\t') {
                v++;
            }
            if (*v != '\0') {
                bool ends_value =
                    v[value_len] == '\0' || v[value_len] == ' ' ||
                    v[value_len] == '\t' || v[value_len] == '\r' ||
                    v[value_len] == '\n';
                if (strncmp(v, value, value_len) == 0 && ends_value) {
                    return true;
                }
            }
        }
        p += option_len;
    }
    return false;
}

/*
 * iptables-legacy stores `-j MARK --set-mark 0x4b42` as an xmark with an
 * implicit all-ones mask and lists it as
 * `-j MARK --set-xmark 0x4b42/0xffffffff`. HyperOS does exactly that, while
 * the verifier only accepted the literal --set-mark spelling, so every
 * TPROXY start was rejected after the rules had already reached the kernel.
 */
static bool mark_target_matches(const char *line, const char *mark) {
    if (!rule_arg_matches(line, "-j", "MARK")) {
        return false;
    }
    const char *p = strstr(line, "--set-xmark ");
    if (p == NULL) {
        p = strstr(line, "--set-mark ");
    }
    if (p == NULL) {
        return false;
    }
    p = strchr(p, ' ');
    if (p == NULL) {
        return false;
    }
    while (*p == ' ' || *p == '\t') {
        p++;
    }
    return mark_token_matches(p, mark);
}

/*
 * Load the access-control files written by RootPlugin.kt. Missing
 * access-ranges means an older build: keep the historical two-range split
 * around the app UID. An existing but empty file is meaningful (allow mode
 * with no selected apps captures nothing).
 */
static void load_access_config(const char *uid_text) {
    if (g_access_loaded) {
        return;
    }
    g_access_loaded = true;

    unsigned long long app_uid = strtoull(uid_text, NULL, 10);

    /*
     * A backend switch must not inherit the previous backend's UID rules.
     * cleanup_rules() already does this for the TUN scope; doing it here as
     * well makes REDIRECT/TPROXY/BPF starts self-cleaning even when the app
     * skipped its explicit cleanup command.
     */
    cleanup_access_prefs();

    char path[PATH_MAX];

    access_path("access-mode", path, sizeof(path));
    FILE *file = fopen(path, "r");
    if (file != NULL) {
        char line[32] = {0};
        if (fgets(line, sizeof(line), file) != NULL) {
            if (strncmp(line, "allow", 5) == 0) {
                g_access_mode = 1;
            } else if (strncmp(line, "deny", 4) == 0) {
                g_access_mode = 0;
            } else {
                g_access_mode = 2;
            }
        }
        fclose(file);
    }

    access_path("access-ranges", path, sizeof(path));
    bool ranges_present = access(path, F_OK) == 0;
    g_access_range_count = 0;
    if (ranges_present && (file = fopen(path, "r")) != NULL) {
        char line[128];
        while (fgets(line, sizeof(line), file) != NULL) {
            struct uid_range range;
            if (parse_access_range(line, &range)) {
                add_access_range(range.start, range.end);
            } else if (line[0] != '\n' && line[0] != '\r' &&
                       line[0] != '\0') {
                log_msg("access control: invalid range ignored: %s", line);
            }
        }
        fclose(file);
    } else if (!ranges_present) {
        default_access_ranges(app_uid);
    }

    access_path("access-uids", path, sizeof(path));
    g_access_uid_count = 0;
    if ((file = fopen(path, "r")) != NULL) {
        char line[64];
        while (fgets(line, sizeof(line), file) != NULL) {
            char *end = NULL;
            errno = 0;
            unsigned long long uid = strtoull(line, &end, 10);
            if (errno != 0 || end == line || uid > 4294967294ULL) {
                continue;
            }
            if (g_access_uid_count >= MAX_ACCESS_UIDS) {
                static bool warned;
                if (!warned) {
                    log_msg("access control: more than %d UIDs, extra UIDs ignored",
                            MAX_ACCESS_UIDS);
                    warned = true;
                }
                break;
            }
            g_access_uids[g_access_uid_count++] = uid;
        }
        fclose(file);
    }

    /*
     * Record the number of preferences before installing any rule. Cleanup
     * reads this file even when the helper dies halfway through.
     */
    access_path("access-prefs", path, sizeof(path));
    if ((file = fopen(path, "w")) != NULL) {
        fprintf(file, "%zu\n", g_access_range_count);
        fclose(file);
    }

    log_msg("access control: mode=%d ranges=%zu uids=%zu",
            g_access_mode, g_access_range_count, g_access_uid_count);
}

static void fail(const char *fmt, ...) __attribute__((noreturn));
static void fail(const char *fmt, ...) {
    char msg[768];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    write_error("%s", msg);
    cleanup_all();
    exit(1);
}

static void on_signal(int sig) {
    (void) sig;
    g_stop = 1;
}

static void install_signals(void) {
    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_handler = on_signal;
    sigemptyset(&action.sa_mask);
    sigaction(SIGTERM, &action, NULL);
    sigaction(SIGINT, &action, NULL);
    sigaction(SIGHUP, &action, NULL);
    signal(SIGPIPE, SIG_IGN);
}

static void sleep_ms(long ms) {
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (ms % 1000) * 1000000L;
    while (nanosleep(&ts, &ts) < 0 && errno == EINTR && !g_stop) {
    }
}

static int runv_to(int out_fd, const char *path, const char *const *args) {
    if (g_log) {
        fflush(g_log);
    }
    pid_t pid = fork();
    if (pid < 0) {
        log_msg("fork %s failed: %s", path, strerror(errno));
        return -1;
    }
    if (pid == 0) {
        int out = out_fd >= 0 ? out_fd
                              : g_log ? fileno(g_log)
                                      : open("/dev/null", O_WRONLY);
        if (out >= 0) {
            dup2(out, STDOUT_FILENO);
            dup2(out, STDERR_FILENO);
        }
        /* Absolute paths behave as before; bare names fall back to PATH. */
        execvp(path, (char *const *) args);
        _exit(127);
    }

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            return -1;
        }
    }
    if (!WIFEXITED(status)) {
        return -1;
    }
    return WEXITSTATUS(status);
}

static int runv(const char *path, const char *const *args) {
    return runv_to(-1, path, args);
}

static int run_ip(int family, const char *const *args) {
    const char *argv[24];
    int n = 0;
    argv[n++] = IP_PATH;
    if (family == 6) {
        argv[n++] = "-6";
    }
    for (int i = 0; args[i] != NULL && n < 23; i++) {
        argv[n++] = args[i];
    }
    argv[n] = NULL;
    return runv(IP_PATH, argv);
}

static const char *iptables_path(int family) {
    static const char *v4_paths[] = {
        "/system/bin/iptables", "/vendor/bin/iptables",
        "/system/xbin/iptables", NULL,
    };
    static const char *v6_paths[] = {
        "/system/bin/ip6tables", "/vendor/bin/ip6tables",
        "/system/xbin/ip6tables", NULL,
    };
    const char *const *paths = family == 6 ? v6_paths : v4_paths;
    for (int i = 0; paths[i] != NULL; i++) {
        if (access(paths[i], X_OK) == 0) {
            return paths[i];
        }
    }
    return family == 6 ? "ip6tables" : "iptables";
}

static int run_iptables(int family, const char *const *args) {
    /* The tether MAC allowlist puts one negated match per address in a
     * single rule; 24 slots would silently truncate it. */
    const char *argv[128];
    int n = 0;
    argv[n++] = iptables_path(family);
    /* netd may hold the xtables lock; don't let the helper hang forever. */
    argv[n++] = "-w";
    argv[n++] = "2";
    for (int i = 0; args[i] != NULL && n < 127; i++) {
        argv[n++] = args[i];
    }
    argv[n] = NULL;
    return runv(argv[0], argv);
}

/*
 * Destinations that are reachable on the local link: RFC1918, CGNAT,
 * loopback, link-local, multicast and reserved space, plus their IPv6
 * equivalents. A NAS, printer or router on the same Wi-Fi must stay
 * reachable even when the app is selected, so every local capture path
 * returns these before its proxy rules. TUN installs throw routes for the
 * same set and BPF2SOCKS loads it as bypassPrivateCidrs; keeping one table
 * avoids a backend that silently sends the LAN to the core.
 */
static const char *const g_lan_v4_dst[] = {
    "10.0.0.0/8",     "100.64.0.0/10",  "127.0.0.0/8",
    "169.254.0.0/16", "172.16.0.0/12",  "192.168.0.0/16",
    "224.0.0.0/4",    "240.0.0.0/4",
};
static const char *const g_lan_v6_dst[] = {
    "::1/128", "fe80::/10", "fc00::/7", "ff00::/8",
};
#define LAN_V4_COUNT (sizeof(g_lan_v4_dst) / sizeof(g_lan_v4_dst[0]))
#define LAN_V6_COUNT (sizeof(g_lan_v6_dst) / sizeof(g_lan_v6_dst[0]))

/*
 * Per-UID rules are the bulk of every backend: a typical access list has
 * ~100 ranges, and installing one iptables/ip process per rule took 15-25
 * seconds. Batch them into `iptables-restore` / `ip -batch` so a backend
 * switch is one process per table instead of hundreds.
 *
 * `iptables-restore --noflush` is transactional per COMMIT; the explicit
 * chain create/flush/hook calls stay in `run_iptables`. If a platform lacks
 * the restore helper or rejects an option, the same file is replayed one
 * rule at a time, which is the old (slow but compatible) behaviour.
 */
struct batch_file {
    FILE *file;
    char path[PATH_MAX];
};

static bool batch_open(struct batch_file *batch, const char *tag) {
    memset(batch, 0, sizeof(*batch));
    snprintf(batch->path, sizeof(batch->path), "%s/%s.%d", g_work, tag,
             (int) getpid());
    batch->file = fopen(batch->path, "w");
    if (batch->file == NULL) {
        batch->path[0] = '\0';
        return false;
    }
    return true;
}

static void batch_add(struct batch_file *batch, const char *const *args) {
    if (batch->file == NULL) {
        return;
    }
    for (size_t i = 0; args[i] != NULL; i++) {
        fprintf(batch->file, "%s%s", i == 0 ? "" : " ", args[i]);
    }
    fputc('\n', batch->file);
}

/*
 * Append a RETURN for every LAN destination to the given chain. iface is
 * optional: tether rules match the client interface, local output rules do
 * not. When batch is non-NULL the rules are queued in file order instead of
 * being installed immediately, so the caller can keep a preceding DNS DNAT
 * ahead of them. That order matters on REDIRECT/hybrid: Android resolves
 * through the router (a LAN address), and a RETURN installed first would
 * send :53 direct, bypassing the core's fake-IP and domain rules.
 */
static void add_lan_returns(int family, const char *table,
                            const char *chain, const char *iface,
                            struct batch_file *batch) {
    const char *const *dst = family == 6 ? g_lan_v6_dst : g_lan_v4_dst;
    size_t count = family == 6 ? LAN_V6_COUNT : LAN_V4_COUNT;
    for (size_t i = 0; i < count; i++) {
        const char *rule[16];
        size_t n = 0;
        rule[n++] = "-A";
        rule[n++] = chain;
        if (iface != NULL) {
            rule[n++] = "-i";
            rule[n++] = iface;
        }
        rule[n++] = "-d";
        rule[n++] = dst[i];
        rule[n++] = "-j";
        rule[n++] = "RETURN";
        rule[n] = NULL;
        if (batch != NULL) {
            batch_add(batch, rule);
            continue;
        }
        const char *args[18];
        size_t m = 0;
        args[m++] = "-t";
        args[m++] = table;
        for (size_t k = 0; k < n; k++) {
            args[m++] = rule[k];
        }
        args[m] = NULL;
        run_iptables(family, args);
    }
}

static bool batch_flush(struct batch_file *batch) {
    if (batch->file == NULL) {
        return false;
    }
    bool ok = fflush(batch->file) == 0;
    fclose(batch->file);
    batch->file = NULL;
    return ok;
}

static void batch_discard(struct batch_file *batch) {
    if (batch->file != NULL) {
        fclose(batch->file);
        batch->file = NULL;
    }
    if (batch->path[0] != '\0') {
        unlink(batch->path);
        batch->path[0] = '\0';
    }
}

static size_t split_line(char *line, const char *argv[], size_t max_args) {
    size_t count = 0;
    char *save = NULL;
    for (char *token = strtok_r(line, " \t", &save);
         token != NULL && count + 1 < max_args;
         token = strtok_r(NULL, " \t", &save)) {
        argv[count++] = token;
    }
    argv[count] = NULL;
    return count;
}

static void trim_line(char *line) {
    size_t length = strlen(line);
    while (length > 0 &&
           (line[length - 1] == '\n' || line[length - 1] == '\r' ||
            line[length - 1] == ' ' || line[length - 1] == '\t')) {
        line[--length] = '\0';
    }
}

/* Replays a batch file without the platform helper. */
static int run_ip_file(int family, const char *path, bool force) {
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        return -1;
    }
    char line[512];
    int code = 0;
    while (fgets(line, sizeof(line), file) != NULL) {
        trim_line(line);
        if (line[0] == '\0') {
            continue;
        }
        const char *argv[32];
        if (split_line(line, argv, 32) == 0) {
            continue;
        }
        if (run_ip(family, argv) != 0 && !force) {
            code = -1;
        }
    }
    fclose(file);
    return code;
}

static int run_iptables_file(int family, const char *path,
                             const char *table) {
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        return -1;
    }
    char line[512];
    int code = 0;
    while (fgets(line, sizeof(line), file) != NULL) {
        trim_line(line);
        if (line[0] == '\0' || line[0] == '*' || line[0] == ':' ||
            strcmp(line, "COMMIT") == 0) {
            continue;
        }
        const char *tokens[64];
        size_t count = split_line(line, tokens, 64);
        if (count == 0) {
            continue;
        }
        const char *argv[66];
        argv[0] = "-t";
        argv[1] = table;
        for (size_t i = 0; i < count; i++) {
            argv[2 + i] = tokens[i];
        }
        argv[count + 2] = NULL;
        if (run_iptables(family, argv) != 0) {
            code = -1;
        }
    }
    fclose(file);
    return code;
}

static int run_ip_batch_file(struct batch_file *batch, int family,
                             bool force) {
    if (!batch_flush(batch)) {
        batch_discard(batch);
        return -1;
    }
    const char *argv[8];
    int n = 0;
    argv[n++] = IP_PATH;
    if (family == 6) {
        argv[n++] = "-6";
    }
    if (force) {
        argv[n++] = "-force";
    }
    argv[n++] = "-batch";
    argv[n++] = batch->path;
    argv[n] = NULL;
    int code = runv(IP_PATH, argv);
    if (code != 0) {
        code = run_ip_file(family, batch->path, force);
    }
    batch_discard(batch);
    return force ? 0 : code;
}

static const char *iptables_restore_path(int family) {
    static const char *v4_paths[] = {
        IPTABLES_RESTORE_PATH, "/vendor/bin/iptables-restore",
        "/system/xbin/iptables-restore", NULL,
    };
    static const char *v6_paths[] = {
        IP6TABLES_RESTORE_PATH, "/vendor/bin/ip6tables-restore",
        "/system/xbin/ip6tables-restore", NULL,
    };
    const char *const *paths = family == 6 ? v6_paths : v4_paths;
    for (int i = 0; paths[i] != NULL; i++) {
        if (access(paths[i], X_OK) == 0) {
            return paths[i];
        }
    }
    return family == 6 ? "ip6tables-restore" : "iptables-restore";
}

static int run_iptables_batch(struct batch_file *batch, int family,
                              const char *table) {
    if (batch->file == NULL) {
        batch_discard(batch);
        return -1;
    }
    fputs("COMMIT\n", batch->file);
    if (!batch_flush(batch)) {
        batch_discard(batch);
        return -1;
    }
    const char *restore = iptables_restore_path(family);
    const char *argv[8];
    int n = 0;
    argv[n++] = restore;
    argv[n++] = "-w";
    argv[n++] = "2";
    argv[n++] = "--noflush";
    argv[n++] = batch->path;
    argv[n] = NULL;
    int code = runv(restore, argv);
    if (code != 0) {
        code = run_iptables_file(family, batch->path, table);
    }
    batch_discard(batch);
    return code;
}

static void delete_pref(int family, const char *pref) {
    const char *args[] = {"rule", "del", "pref", pref, NULL};
    for (int i = 0; i < 32; i++) {
        if (run_ip(family, args) != 0) {
            break;
        }
    }
}

static size_t read_access_pref_count(void) {
    char path[PATH_MAX];
    access_path("access-prefs", path, sizeof(path));
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        return 0;
    }
    unsigned long long count = 0;
    if (fscanf(file, "%llu", &count) != 1) {
        count = 0;
    }
    fclose(file);
    if (count > MAX_ACCESS_RANGES) {
        count = MAX_ACCESS_RANGES;
    }
    return (size_t) count;
}

static void cleanup_access_prefs(void) {
    size_t count = read_access_pref_count();
    for (int family = 4; count > 0 && family <= 6; family += 2) {
        struct batch_file batch;
        bool batched = batch_open(&batch, "ip-cleanup");
        for (size_t i = 0; i < count; i++) {
            char pref[32];
            snprintf(pref, sizeof(pref), "%d", PREF_ACCESS_BASE + (int) i);
            const char *args[] = {"rule", "del", "pref", pref, NULL};
            if (batched) {
                batch_add(&batch, args);
            } else {
                run_ip(family, args);
            }
        }
        if (batched) {
            /* A missing pref makes `ip rule del` fail; that is expected. */
            run_ip_batch_file(&batch, family, true);
        }
    }
    char path[PATH_MAX];
    access_path("access-prefs", path, sizeof(path));
    unlink(path);
}

static void flush_table(int family, const char *table) {
    const char *args[] = {"route", "flush", "table", table, NULL};
    run_ip(family, args);
}

static void cleanup_iptables_chain(int family, bool mangle) {
    const char *table = mangle ? "mangle" : "nat";
    const char *delete_rule[] = {"-t", table, "-D", "OUTPUT", "-j",
                                 CHAIN_NAME, NULL};
    for (int i = 0; i < 8; i++) {
        if (run_iptables(family, delete_rule) != 0) {
            break;
        }
    }
    const char *flush[] = {"-t", table, "-F", CHAIN_NAME, NULL};
    run_iptables(family, flush);
    const char *remove[] = {"-t", table, "-X", CHAIN_NAME, NULL};
    run_iptables(family, remove);
}

/*
 * Removes a chain hooked into a built-in target. `table` is nat, mangle or
 * filter; `builtin` is the hook (OUTPUT, PREROUTING).
 */
static void cleanup_hook_chain(int family, const char *table,
                               const char *builtin, const char *chain) {
    const char *delete_rule[] = {"-t", table, "-D", builtin, "-j", chain,
                                 NULL};
    for (int i = 0; i < 8; i++) {
        if (run_iptables(family, delete_rule) != 0) {
            break;
        }
    }
    const char *flush[] = {"-t", table, "-F", chain, NULL};
    run_iptables(family, flush);
    const char *remove[] = {"-t", table, "-X", chain, NULL};
    run_iptables(family, remove);
}

/* Removes an OUTPUT-hooked chain used by the REDIRECT backend. */
static void cleanup_output_chain(int family, const char *table,
                                 const char *chain) {
    cleanup_hook_chain(family, table, "OUTPUT", chain);
}

/*
 * Tethered-client DNS is DNATed to the core's loopback listener. Linux only
 * accepts a loopback destination arriving on a non-loopback interface when
 * route_localnet is enabled, so flip it on the hotspot/USB interfaces. The
 * tethered DNS is the only loopback traffic allowed in; the INPUT guard
 * installed with the DNS rules drops everything else addressed to 127/8.
 */
static const char *const g_tether_patterns[] = {
    "ap+", "swlan+", "softap+", "rndis+", "usb+", "ncm+", "bt-pan",
};

static bool g_tether_sysctl_warned;

/*
 * Test hooks: helper/tests/tether-sysctl-test.c overrides these to drive the
 * real scan and sysctl code against a temporary tree. Production always uses
 * the live kernel paths.
 */
static const char *g_sysctl_conf = "/proc/sys/net/ipv4/conf";
static const char *g_proc_net_dev = "/proc/net/dev";

static bool tether_pattern_match(const char *name, const char *pattern) {
    size_t length = strlen(pattern);
    if (length == 0) {
        return false;
    }
    if (pattern[length - 1] == '+') {
        return strncmp(name, pattern, length - 1) == 0;
    }
    return strcmp(name, pattern) == 0;
}

static bool is_tether_iface(const char *name) {
    for (size_t i = 0;
         i < sizeof(g_tether_patterns) / sizeof(g_tether_patterns[0]); i++) {
        if (tether_pattern_match(name, g_tether_patterns[i])) {
            return true;
        }
    }
    return false;
}

static bool normalize_tether_mac(const char *text, char out[18]) {
    unsigned int parts[6];
    int consumed = 0;
    if (sscanf(text, "%2x:%2x:%2x:%2x:%2x:%2x%n",
               &parts[0], &parts[1], &parts[2], &parts[3], &parts[4],
               &parts[5], &consumed) != 6 ||
        consumed != 17) {
        return false;
    }
    snprintf(out, 18, "%02x:%02x:%02x:%02x:%02x:%02x", parts[0], parts[1],
             parts[2], parts[3], parts[4], parts[5]);
    return true;
}

static size_t parse_tether_macs(const char *list, char macs[][18],
                                size_t max) {
    if (list == NULL || list[0] == '\0') {
        return 0;
    }
    char buffer[1024];
    if (strlen(list) >= sizeof(buffer)) {
        log_msg("tether: MAC list is too long; filter disabled");
        return 0;
    }
    snprintf(buffer, sizeof(buffer), "%s", list);
    size_t count = 0;
    char *saveptr = NULL;
    for (char *token = strtok_r(buffer, ", \t\r\n", &saveptr);
         token != NULL;
         token = strtok_r(NULL, ", \t\r\n", &saveptr)) {
        char normalized[18];
        if (!normalize_tether_mac(token, normalized)) {
            log_msg("tether: ignoring invalid MAC %s", token);
            continue;
        }
        if (count >= max) {
            log_msg("tether: more than %zu MACs; extra ignored", max);
            break;
        }
        snprintf(macs[count], 18, "%s", normalized);
        count++;
    }
    return count;
}

static bool route_localnet_path(const char *iface, char *out, size_t size) {
    int length = snprintf(out, size, "%s/%s/route_localnet", g_sysctl_conf,
                          iface);
    return length > 0 && (size_t) length < size;
}

static bool write_route_localnet(const char *iface, bool enable) {
    char path[PATH_MAX];
    if (!route_localnet_path(iface, path, sizeof(path))) {
        return false;
    }
    FILE *file = fopen(path, "w");
    if (file == NULL) {
        return false;
    }
    bool ok = fprintf(file, "%d\n", enable ? 1 : 0) > 0;
    if (fclose(file) != 0) {
        ok = false;
    }
    return ok;
}

/*
 * The per-interface sysctl disappears with its netdev, and Android reuses the
 * same name when the hotspot, USB or Bluetooth link is re-created. Read the
 * live value on every scan instead of remembering that the name was enabled
 * once: a re-created interface starts from the kernel default again, and
 * every DNS query DNATed to 127.0.0.1 would otherwise be dropped as a
 * martian source until the helper restarts.
 */
static bool route_localnet_enabled(const char *iface) {
    char path[PATH_MAX];
    if (!route_localnet_path(iface, path, sizeof(path))) {
        return false;
    }
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        return false;
    }
    int value = 0;
    bool ok = fscanf(file, "%d", &value) == 1 && value == 1;
    fclose(file);
    return ok;
}

/* Returns true when the interface is (now) armed for loopback DNS. */
static bool ensure_tether_route_localnet(const char *iface) {
    if (route_localnet_enabled(iface)) {
        return true;
    }
    if (!write_route_localnet(iface, true)) {
        return false;
    }
    log_msg("tether: route_localnet enabled on %s", iface);
    return true;
}

/*
 * Enumerate via /proc/net/dev rather than /sys/class/net: procfs follows the
 * current network namespace, sysfs does not. That matters for tests and for
 * any root manager that runs the helper in its own netns.
 */
static size_t read_tether_ifaces(char names[][IFNAMSIZ], size_t max) {
    FILE *file = fopen(g_proc_net_dev, "r");
    if (file == NULL) {
        return 0;
    }
    char line[512];
    /* Skip the two header lines. */
    if (fgets(line, sizeof(line), file) == NULL ||
        fgets(line, sizeof(line), file) == NULL) {
        fclose(file);
        return 0;
    }
    size_t count = 0;
    while (count < max && fgets(line, sizeof(line), file) != NULL) {
        char *colon = strchr(line, ':');
        if (colon == NULL) {
            continue;
        }
        *colon = '\0';
        char *name = line;
        while (*name == ' ' || *name == '\t') {
            name++;
        }
        char *end = colon;
        while (end > name && (end[-1] == ' ' || end[-1] == '\t')) {
            end--;
        }
        *end = '\0';
        if (*name == '\0' || !is_tether_iface(name)) {
            continue;
        }
        bool seen = false;
        for (size_t i = 0; i < count; i++) {
            if (strcmp(names[i], name) == 0) {
                seen = true;
                break;
            }
        }
        if (!seen) {
            snprintf(names[count], IFNAMSIZ, "%s", name);
            count++;
        }
    }
    fclose(file);
    return count;
}

static void refresh_tether_sysctls(void) {
    char ifaces[MAX_TETHER_IFACES][IFNAMSIZ];
    size_t count = read_tether_ifaces(ifaces, MAX_TETHER_IFACES);
    for (size_t i = 0; i < count; i++) {
        const char *iface = ifaces[i];
        if (!ensure_tether_route_localnet(iface) &&
            !g_tether_sysctl_warned) {
            log_msg("tether: cannot enable route_localnet on %s; "
                    "DNS hijack may fail", iface);
            g_tether_sysctl_warned = true;
        }
    }
}

/*
 * A helper killed with SIGKILL cannot report which interfaces it changed, so
 * always scan the known prefixes instead of leaving route_localnet behind.
 */
static void restore_tether_sysctls(void) {
    char ifaces[MAX_TETHER_IFACES][IFNAMSIZ];
    size_t count = read_tether_ifaces(ifaces, MAX_TETHER_IFACES);
    for (size_t i = 0; i < count; i++) {
        write_route_localnet(ifaces[i], false);
    }
}

static void cleanup_rules(enum cleanup_scope scope) {
    static const char *prefs[] = {
        PREF_BYPASS_APP, PREF_BYPASS_ROOT, PREF_BYPASS_MARK,
        PREF_TUN4, PREF_TUN4_HI, PREF_TUN6, PREF_TUN6_HI,
    };

    if (scope == CLEAN_ALL || scope == CLEAN_TUN) {
        for (size_t i = 0; i < sizeof(prefs) / sizeof(prefs[0]); i++) {
            delete_pref(4, prefs[i]);
            delete_pref(6, prefs[i]);
        }
        cleanup_access_prefs();
        flush_table(4, TABLE);
        flush_table(6, TABLE);
        cleanup_iptables_chain(4, false);
        cleanup_iptables_chain(6, false);
        cleanup_iptables_chain(4, true);
        cleanup_iptables_chain(6, true);
    }
    if (scope == CLEAN_ALL || scope == CLEAN_REDIR || scope == CLEAN_TPROXY ||
        scope == CLEAN_HYBRID) {
        cleanup_output_chain(4, "nat", REDIR_CHAIN);
        cleanup_output_chain(4, "filter", QUIC_CHAIN);
        cleanup_output_chain(6, "filter", REDIR6_CHAIN);
        /* Left behind when a TUN2SOCKS helper died before its down hook. */
        cleanup_output_chain(4, "nat", "BETTBOX_T2S_DNS");
        cleanup_output_chain(6, "nat", "BETTBOX_T2S_DNS6");
    }
    if (scope == CLEAN_ALL || scope == CLEAN_TPROXY || scope == CLEAN_HYBRID) {
        delete_pref(4, PREF_TPROXY4);
        delete_pref(6, PREF_TPROXY6);
        flush_table(4, TPROXY_TABLE);
        flush_table(6, TPROXY_TABLE);
        cleanup_hook_chain(4, "mangle", "OUTPUT", TPROXY_CHAIN);
        cleanup_hook_chain(6, "mangle", "OUTPUT", TPROXY_CHAIN);
        cleanup_hook_chain(4, "mangle", "PREROUTING", TPROXY_CHAIN);
        cleanup_hook_chain(6, "mangle", "PREROUTING", TPROXY_CHAIN);
        cleanup_hook_chain(4, "mangle", "PREROUTING", TPROXY_PRE_CHAIN);
        cleanup_hook_chain(6, "mangle", "PREROUTING", TPROXY_PRE_CHAIN);
        cleanup_hook_chain(6, "filter", "OUTPUT", TPROXY6_GUARD);
        /* TPROXY reuses the TUN DNS chain name; only one backend runs. */
        cleanup_output_chain(4, "nat", CHAIN_NAME);
        cleanup_output_chain(6, "nat", CHAIN_NAME);
    }
    if (scope == CLEAN_ALL || scope == CLEAN_TETHER) {
        delete_pref(4, PREF_TETHER4);
        delete_pref(6, PREF_TETHER6);
        flush_table(4, TETHER_TABLE);
        flush_table(6, TETHER_TABLE);
        cleanup_hook_chain(4, "mangle", "PREROUTING", TETHER_CHAIN);
        cleanup_hook_chain(6, "mangle", "PREROUTING", TETHER_CHAIN);
        cleanup_hook_chain(4, "nat", "PREROUTING", TETHER_DNS_CHAIN);
        cleanup_hook_chain(4, "filter", "INPUT", TETHER_IN_CHAIN);
        /* A helper killed with SIGKILL cannot report which interfaces it
         * changed. The explicit `cleanup ... tether` command may run after
         * that kill, so both scopes scan the known prefixes instead of
         * leaving route_localnet enabled without the INPUT guard. */
        restore_tether_sysctls();
    }
}

static bool read_pid_file(const char *path, pid_t *out) {
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        return false;
    }
    long pid = -1;
    bool ok = fscanf(file, "%ld", &pid) == 1 && pid > 1;
    fclose(file);
    if (!ok) {
        return false;
    }
    *out = (pid_t) pid;
    return true;
}

static bool pid_cmdline_has(pid_t pid, const char *marker) {
    if (marker == NULL || marker[0] == '\0') {
        return true;
    }
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/cmdline", (int) pid);
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return false;
    }
    char buffer[4096];
    ssize_t n = read(fd, buffer, sizeof(buffer) - 1);
    close(fd);
    if (n <= 0) {
        return false;
    }
    buffer[n] = '\0';
    for (ssize_t i = 0; i < n; i++) {
        if (buffer[i] == '\0') {
            buffer[i] = ' ';
        }
    }
    return strstr(buffer, marker) != NULL;
}

/* Stops a process recorded in a pid file without signalling a reused pid. */
static void kill_pid_file(const char *path, const char *marker) {
    pid_t pid = 0;
    if (!read_pid_file(path, &pid) || pid == getpid()) {
        return;
    }
    if (!pid_cmdline_has(pid, marker)) {
        return;
    }
    log_msg("stopping recorded child %d (%s)", (int) pid, marker);
    kill(pid, SIGTERM);
    int waited = 0;
    while (waited < 10000) {
        if (kill(pid, 0) != 0 && errno == ESRCH) {
            return;
        }
        sleep_ms(100);
        waited += 100;
    }
    kill(pid, SIGKILL);
}

/*
 * Finds and stops an orphaned listener that no pid file points to anymore.
 *
 * Android keeps processes across an in-app update, and older releases
 * deleted the child pid file after the marker check failed. Scan /proc for a
 * process whose argv[0] is exactly `path`; anything else (the helper itself,
 * su, the app) has a different first argument. The pid is not reused while
 * the process exists, so a match here is safe to signal.
 */
static int kill_stale_binary(const char *path) {
    if (path == NULL || path[0] == '\0') {
        return 0;
    }
    DIR *dir = opendir("/proc");
    if (dir == NULL) {
        log_msg("cannot scan /proc for stale listeners: %s", strerror(errno));
        return 0;
    }
    int killed = 0;
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        if (entry->d_name[0] < '0' || entry->d_name[0] > '9') {
            continue;
        }
        char *end = NULL;
        long value = strtol(entry->d_name, &end, 10);
        if (end == NULL || *end != '\0' || value <= 1) {
            continue;
        }
        pid_t pid = (pid_t) value;
        if (pid == getpid()) {
            continue;
        }
        char proc_path[64];
        snprintf(proc_path, sizeof(proc_path), "/proc/%d/cmdline", (int) pid);
        int fd = open(proc_path, O_RDONLY | O_CLOEXEC);
        if (fd < 0) {
            continue;
        }
        char buffer[PATH_MAX + 1];
        ssize_t n = read(fd, buffer, sizeof(buffer) - 1);
        close(fd);
        if (n <= 0) {
            continue;
        }
        buffer[n] = '\0';
        if (strcmp(buffer, path) != 0) {
            continue;
        }
        log_msg("stopping orphaned listener %d (%s)", (int) pid, path);
        kill(pid, SIGTERM);
        int waited = 0;
        while (waited < 3000) {
            if (kill(pid, 0) != 0 && errno == ESRCH) {
                break;
            }
            sleep_ms(100);
            waited += 100;
        }
        if (waited >= 3000) {
            kill(pid, SIGKILL);
        }
        killed++;
    }
    closedir(dir);
    return killed;
}

static void stop_child(void) {
    pid_t pid = (pid_t) g_child_pid;
    if (pid <= 1) {
        return;
    }
    log_msg("stopping child %d", (int) pid);
    kill(pid, SIGTERM);
    int waited = 0;
    int status = 0;
    while (waited < 10000) {
        pid_t r = waitpid(pid, &status, WNOHANG);
        if (r == pid || (r < 0 && errno == ECHILD)) {
            g_child_graceful = r == pid && WIFEXITED(status) &&
                               WEXITSTATUS(status) == 0;
            g_child_pid = 0;
            return;
        }
        sleep_ms(100);
        waited += 100;
    }
    kill(pid, SIGKILL);
    waitpid(pid, &status, 0);
    g_child_graceful = false;
    g_child_pid = 0;
}

/* Returns true while the recorded child is alive; clears g_child_pid when it
 * exits, so the monitor loop can report the failure. */
static bool child_alive(void) {
    pid_t pid = (pid_t) g_child_pid;
    if (pid <= 1) {
        return false;
    }
    int status = 0;
    pid_t r = waitpid(pid, &status, WNOHANG);
    if (r == pid) {
        log_msg("child %d exited (status %d)", (int) pid,
                WIFEXITED(status) ? WEXITSTATUS(status) : status);
        g_child_graceful = WIFEXITED(status) && WEXITSTATUS(status) == 0;
        g_child_pid = 0;
        return false;
    }
    return r == 0;
}

static pid_t spawn_child(char *const argv[], const char *log_path) {
    if (g_log) {
        fflush(g_log);
    }
    pid_t pid = fork();
    if (pid < 0) {
        log_msg("fork %s failed: %s", argv[0], strerror(errno));
        return -1;
    }
    if (pid == 0) {
        setpgid(0, 0);
        int in = open("/dev/null", O_RDONLY);
        if (in >= 0) {
            dup2(in, STDIN_FILENO);
        }
        int out = open(log_path, O_WRONLY | O_CREAT | O_APPEND, 0600);
        if (out < 0) {
            out = open("/dev/null", O_WRONLY);
        }
        if (out >= 0) {
            dup2(out, STDOUT_FILENO);
            dup2(out, STDERR_FILENO);
        }
        signal(SIGPIPE, SIG_DFL);
        execv(argv[0], argv);
        _exit(127);
    }

    g_child_pid = pid;
    g_child_graceful = false;
    sleep_ms(200);
    int status = 0;
    pid_t r = waitpid(pid, &status, WNOHANG);
    if (r == pid) {
        log_msg("child %s exited during startup (status %d)", argv[0],
                WIFEXITED(status) ? WEXITSTATUS(status) : status);
        g_child_pid = 0;
        return -1;
    }
    log_msg("started child %d: %s", (int) pid, argv[0]);
    return pid;
}

static int run_timed(char *const argv[], int timeout_ms, const char *log_path) {
    if (g_log) {
        fflush(g_log);
    }
    pid_t pid = fork();
    if (pid < 0) {
        return -1;
    }
    if (pid == 0) {
        int in = open("/dev/null", O_RDONLY);
        if (in >= 0) {
            dup2(in, STDIN_FILENO);
        }
        int out = open(log_path, O_WRONLY | O_CREAT | O_APPEND, 0600);
        if (out < 0) {
            out = open("/dev/null", O_WRONLY);
        }
        if (out >= 0) {
            dup2(out, STDOUT_FILENO);
            dup2(out, STDERR_FILENO);
        }
        execv(argv[0], argv);
        _exit(127);
    }

    int waited = 0;
    int status = 0;
    while (waited < timeout_ms) {
        pid_t r = waitpid(pid, &status, WNOHANG);
        if (r == pid) {
            if (!WIFEXITED(status)) {
                return -1;
            }
            return WEXITSTATUS(status);
        }
        sleep_ms(100);
        waited += 100;
    }
    kill(pid, SIGKILL);
    waitpid(pid, &status, 0);
    return -1;
}

static void log_file_tail(const char *path, int lines) {
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        return;
    }
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return;
    }
    long size = ftell(file);
    long start = size > 8192 ? size - 8192 : 0;
    if (start < 0 || fseek(file, start, SEEK_SET) != 0) {
        fclose(file);
        return;
    }
    char buffer[8193];
    size_t n = fread(buffer, 1, 8192, file);
    fclose(file);
    buffer[n] = '\0';
    char *p = buffer + n;
    int count = 0;
    while (p > buffer && count < lines) {
        p--;
        if (*p == '\n') {
            count++;
        }
    }
    if (p > buffer) {
        p++;
    }
    log_msg("tail %s: %s", path, p);
}

/*
 * A helper that was just killed can finish its cleanup after a newer helper
 * has already installed its own rules. Only the process named by the current
 * pid file may remove the shared policy routing; a superseded helper just
 * closes its descriptor and leaves the new rules alone.
 */
static bool owns_rules(void) {
    if (!g_pid_written || g_pid_path[0] == '\0') {
        return true;
    }
    FILE *file = fopen(g_pid_path, "r");
    if (!file) {
        return true;
    }
    long pid = -1;
    if (fscanf(file, "%ld", &pid) != 1) {
        pid = -1;
    }
    fclose(file);
    return pid <= 0 || pid == (long) getpid();
}

#define BPF_TMP_BINARY "/data/local/tmp/bettbox-bpf2socks"

static void unlink_work_file(const char *name) {
    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/%s", g_work, name);
    unlink(path);
}

/*
 * bpf2socks pins BPF objects and replaces cgroup hooks; only its own --stop
 * restores the original attachment. Run it even when the process is already
 * gone so a SIGKILLed helper cannot leave the cgroup program detached.
 */
static void stop_bpf2socks_recorded(void) {
    char config[PATH_MAX];
    char pid_path[PATH_MAX];
    char log_path[PATH_MAX];
    snprintf(config, sizeof(config), "%s/bpf2socks.json", g_work);
    snprintf(pid_path, sizeof(pid_path), "%s/root-bpf2socks-child.pid", g_work);
    snprintf(log_path, sizeof(log_path), "%s/bpf2socks.log", g_work);
    if (access(config, F_OK) != 0) {
        return;
    }
    kill_pid_file(pid_path, "bpf2socks");
    if (access(BPF_TMP_BINARY, X_OK) != 0) {
        return;
    }
    char *argv[] = {BPF_TMP_BINARY, "--stop", "--config", config,
                    "--pid", pid_path, NULL};
    int code = run_timed(argv, 20000, log_path);
    log_msg("bpf2socks --stop exit=%d", code);
}

static void cleanup_all(void) {
    /* Our own child must die no matter who owns the shared rules. */
    stop_child();

    if (!owns_rules()) {
        log_msg("newer helper owns the rules; skip cleanup");
        if (g_tun_fd >= 0) {
            close(g_tun_fd);
            g_tun_fd = -1;
        }
        return;
    }

    if (g_scope == CLEAN_ALL || g_scope == CLEAN_TPROXY) {
        char path[PATH_MAX];
        snprintf(path, sizeof(path), "%s/root-tproxy-child.pid", g_work);
        kill_pid_file(path, TPROXY_CHILD_MARKER);
    }
    if (g_scope == CLEAN_ALL || g_scope == CLEAN_HYBRID) {
        char path[PATH_MAX];
        snprintf(path, sizeof(path), "%s/root-hybrid-child.pid", g_work);
        kill_pid_file(path, TPROXY_CHILD_MARKER);
    }
    if (g_scope == CLEAN_ALL || g_scope == CLEAN_TETHER) {
        char path[PATH_MAX];
        snprintf(path, sizeof(path), "%s/root-tether-child.pid", g_work);
        kill_pid_file(path, TPROXY_CHILD_MARKER);
    }
    if (g_scope == CLEAN_ALL || g_scope == CLEAN_BPF) {
        stop_bpf2socks_recorded();
    }

    cleanup_rules(g_scope);

    if (g_tun_fd >= 0) {
        close(g_tun_fd);
        g_tun_fd = -1;
    }
    if (g_work[0] != '\0') {
        if (g_scope == CLEAN_ALL || g_scope == CLEAN_TUN) {
            unlink_work_file("root-tun.ready");
            unlink_work_file("root-tun.go");
            unlink_work_file("root-tun.pid");
        }
        if (g_scope == CLEAN_ALL || g_scope == CLEAN_REDIR) {
            unlink_work_file("root-redir.ready");
            unlink_work_file("root-redir.pid");
        }
        if (g_scope == CLEAN_ALL || g_scope == CLEAN_TPROXY) {
            unlink_work_file("root-tproxy.ready");
            unlink_work_file("root-tproxy.pid");
            unlink_work_file("root-tproxy-child.pid");
        }
        if (g_scope == CLEAN_ALL || g_scope == CLEAN_HYBRID) {
            unlink_work_file("root-hybrid.ready");
            unlink_work_file("root-hybrid.pid");
            unlink_work_file("root-hybrid-child.pid");
        }
        if (g_scope == CLEAN_ALL || g_scope == CLEAN_BPF) {
            unlink_work_file("root-bpf2socks.ready");
            unlink_work_file("root-bpf2socks.pid");
            unlink_work_file("root-bpf2socks-child.pid");
            unlink_work_file("bpf2socks.json");
        }
        if (g_scope == CLEAN_ALL || g_scope == CLEAN_TETHER) {
            unlink_work_file("root-tether.ready");
            unlink_work_file("root-tether.pid");
            unlink_work_file("root-tether-child.pid");
        }
    }
    log_msg("cleanup done (scope %d)", (int) g_scope);
}

static int open_tun(const char *name) {
    int fd = open("/dev/net/tun", O_RDWR | O_CLOEXEC);
    if (fd < 0 && (errno == ENOENT || errno == ENXIO)) {
        mkdir("/dev/net", 0755);
        if (mknod("/dev/net/tun", S_IFCHR | 0600, makedev(10, 200)) == 0 ||
            errno == EEXIST) {
            fd = open("/dev/net/tun", O_RDWR | O_CLOEXEC);
        }
    }
    if (fd < 0) {
        return -1;
    }

    struct ifreq ifr;
    memset(&ifr, 0, sizeof(ifr));
    ifr.ifr_flags = IFF_TUN | IFF_NO_PI;
    snprintf(ifr.ifr_name, sizeof(ifr.ifr_name), "%s", name);
    if (ioctl(fd, TUNSETIFF, &ifr) < 0) {
        int saved = errno;
        close(fd);
        errno = saved;
        return -1;
    }
    return fd;
}

static void configure_link(const char *name, const char *cidr, const char *mtu,
                           const char *ipv6) {
    const char *mtu_args[] = {"link", "set", "dev", name, "mtu", mtu, NULL};
    if (run_ip(4, mtu_args) != 0) {
        fail("cannot set MTU %s on %s", mtu, name);
    }

    const char *addr_args[] = {"addr", "add", cidr, "dev", name, NULL};
    if (run_ip(4, addr_args) != 0) {
        fail("cannot add %s to %s", cidr, name);
    }

    if (ipv6 != NULL && ipv6[0] != '\0') {
        const char *addr6_args[] = {"addr", "add", ipv6, "dev", name, "nodad",
                                    NULL};
        if (run_ip(6, addr6_args) != 0) {
            fail("cannot add %s to %s", ipv6, name);
        }
    }

    const char *up_args[] = {"link", "set", "dev", name, "up", NULL};
    if (run_ip(4, up_args) != 0) {
        fail("cannot bring %s up", name);
    }
}

static int connect_abstract(const char *name) {
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        return -1;
    }

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    size_t length = strlen(name);
    if (length + 1 > sizeof(addr.sun_path)) {
        close(fd);
        errno = ENAMETOOLONG;
        return -1;
    }
    addr.sun_path[0] = '\0';
    memcpy(addr.sun_path + 1, name, length);
    socklen_t addr_len = (socklen_t) (offsetof(struct sockaddr_un, sun_path) +
                                      1 + length);

    for (int i = 0; i < 100; i++) {
        if (connect(fd, (struct sockaddr *) &addr, addr_len) == 0) {
            return fd;
        }
        if (errno != ENOENT && errno != ECONNREFUSED) {
            break;
        }
        sleep_ms(50);
    }
    close(fd);
    return -1;
}

static bool send_fd(int socket_fd, int fd) {
    char payload = 'F';
    struct iovec iov;
    iov.iov_base = &payload;
    iov.iov_len = 1;

    char control[CMSG_SPACE(sizeof(int))];
    memset(control, 0, sizeof(control));

    struct msghdr msg;
    memset(&msg, 0, sizeof(msg));
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    msg.msg_control = control;
    msg.msg_controllen = sizeof(control);

    struct cmsghdr *cmsg = CMSG_FIRSTHDR(&msg);
    cmsg->cmsg_level = SOL_SOCKET;
    cmsg->cmsg_type = SCM_RIGHTS;
    cmsg->cmsg_len = CMSG_LEN(sizeof(int));
    memcpy(CMSG_DATA(cmsg), &fd, sizeof(fd));

    ssize_t written;
    do {
        written = sendmsg(socket_fd, &msg, 0);
    } while (written < 0 && errno == EINTR);
    return written == 1;
}

static bool wait_for_go(int timeout_ms) {
    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/root-tun.go", g_work);
    int waited = 0;
    while (!g_stop && waited < timeout_ms) {
        if (access(path, F_OK) == 0) {
            return true;
        }
        sleep_ms(50);
        waited += 50;
    }
    return false;
}

/*
 * Verify every per-UID DNAT with a single `iptables -S` listing. Probing one
 * range with -C is not enough: the per-rule fallback used when
 * iptables-restore is missing applies rules one at a time, so a later range
 * can be accepted with exit 0 and never reach the kernel while the first
 * range still answers -C. Each requested range must appear once for UDP and
 * once for TCP in the chain's real rules.
 */
static bool dns_dnat_ranges_present(int family, const char *chain,
                                    const char *dns) {
    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/dns-rules.%d", g_work, (int) getpid());
    int fd = open(path, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) {
        log_msg("cannot create DNS rule probe file: %s", strerror(errno));
        return false;
    }
    const char *argv[12];
    int n = 0;
    argv[n++] = iptables_path(family);
    argv[n++] = "-w";
    argv[n++] = "2";
    argv[n++] = "-t";
    argv[n++] = "nat";
    argv[n++] = "-S";
    argv[n++] = chain;
    argv[n] = NULL;
    int code = runv_to(fd, argv[0], argv);
    close(fd);

    char want[160];
    snprintf(want, sizeof(want), "-j DNAT --to-destination %s", dns);
    int proto[MAX_ACCESS_RANGES];
    memset(proto, 0, sizeof(proto));
    int root_proto = 0;
    bool listed = false;
    if (code == 0) {
        FILE *file = fopen(path, "r");
        if (file != NULL) {
            listed = true;
            char line[1024];
            while (fgets(line, sizeof(line), file) != NULL) {
                if (strstr(line, want) == NULL) {
                    continue;
                }
                const char *owner = strstr(line, "--uid-owner ");
                if (owner == NULL) {
                    continue;
                }
                owner += strlen("--uid-owner ");
                char value[64];
                size_t len = 0;
                while (owner[len] != '\0' && owner[len] != ' ' &&
                       owner[len] != '\t' && owner[len] != '\n' &&
                       len + 1 < sizeof(value)) {
                    value[len] = owner[len];
                    len++;
                }
                value[len] = '\0';
                int bit = strstr(line, " -p udp ") != NULL
                              ? 1
                              : (strstr(line, " -p tcp ") != NULL ? 2 : 0);
                if (bit == 0) {
                    continue;
                }
                if (uid_owner_matches(value, 0, 0)) {
                    root_proto |= bit;
                    continue;
                }
                for (size_t i = 0; i < g_access_range_count; i++) {
                    if (uid_owner_matches(value, g_access_ranges[i].start,
                                          g_access_ranges[i].end)) {
                        proto[i] |= bit;
                        break;
                    }
                }
            }
            fclose(file);
        }
    }
    unlink(path);
    if (code != 0) {
        log_msg("cannot list DNS nat chain (family=%d chain=%s)", family,
                chain);
        return false;
    }
    if (!listed) {
        log_msg("cannot read DNS rule listing (family=%d chain=%s)", family,
                chain);
        return false;
    }
    if (g_access_mode == 2 && root_proto != 3) {
        log_msg("DNS DNAT rule verification failed "
                "(family=%d dns=%s range=0-0 udp=%d tcp=%d)",
                family, dns, !!(root_proto & 1), !!(root_proto & 2));
        return false;
    }
    for (size_t i = 0; i < g_access_range_count; i++) {
        if (proto[i] != 3) {
            log_msg("DNS DNAT rule verification failed "
                    "(family=%d dns=%s range=%llu-%llu udp=%d tcp=%d)",
                    family, dns, g_access_ranges[i].start,
                    g_access_ranges[i].end, !!(proto[i] & 1),
                    !!(proto[i] & 2));
            return false;
        }
    }
    return true;
}

enum {
    REJECT_RULE_TCP = 1u << 0,
    REJECT_RULE_UDP443 = 1u << 1,
    REJECT_RULE_UDP53 = 1u << 2,
    REJECT_RULE_TCP53 = 1u << 3,
};

/*
 * Verify every captured UID range still has its REJECT rules with a single
 * `iptables -S` listing. A first-range -C probe is not enough: the per-rule
 * fallback used when iptables-restore is missing applies rules one at a
 * time, so a later range can be accepted with exit 0 and never reach the
 * kernel while the first range still answers -C. For QUIC that leaks browser
 * UDP/443 outside the tunnel; for the IPv6 guard it lets captured apps use
 * IPv6 directly. Matching only the requested chain avoids trusting rules
 * that landed in a different table.
 */
static bool reject_ranges_present(int family, const char *table,
                                  const char *chain, unsigned need) {
    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/reject-rules.%d", g_work,
             (int) getpid());
    int fd = open(path, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) {
        log_msg("cannot create reject rule probe file: %s", strerror(errno));
        return false;
    }
    const char *argv[12];
    int n = 0;
    argv[n++] = iptables_path(family);
    argv[n++] = "-w";
    argv[n++] = "2";
    argv[n++] = "-t";
    argv[n++] = table;
    argv[n++] = "-S";
    argv[n++] = chain;
    argv[n] = NULL;
    int code = runv_to(fd, argv[0], argv);
    close(fd);

    unsigned seen[MAX_ACCESS_RANGES];
    memset(seen, 0, sizeof(seen));
    bool listed = false;
    if (code == 0) {
        FILE *file = fopen(path, "r");
        if (file != NULL) {
            listed = true;
            char line[1024];
            while (fgets(line, sizeof(line), file) != NULL) {
                if (strstr(line, "-j REJECT") == NULL) {
                    continue;
                }
                const char *owner = strstr(line, "--uid-owner ");
                if (owner == NULL) {
                    continue;
                }
                owner += strlen("--uid-owner ");
                char value[64];
                size_t len = 0;
                while (owner[len] != '\0' && owner[len] != ' ' &&
                       owner[len] != '\t' && owner[len] != '\n' &&
                       len + 1 < sizeof(value)) {
                    value[len] = owner[len];
                    len++;
                }
                value[len] = '\0';
                unsigned bit = 0;
                if (strstr(line, " -p udp ") != NULL) {
                    if (strstr(line, "--dport 443 ") != NULL) {
                        bit = REJECT_RULE_UDP443;
                    } else if (strstr(line, "--dport 53 ") != NULL) {
                        bit = REJECT_RULE_UDP53;
                    }
                } else if (strstr(line, " -p tcp ") != NULL) {
                    if (strstr(line, "--dport 53 ") != NULL) {
                        bit = REJECT_RULE_TCP53;
                    } else if (strstr(line, "--dport ") == NULL) {
                        bit = REJECT_RULE_TCP;
                    }
                }
                if (bit == 0) {
                    continue;
                }
                for (size_t i = 0; i < g_access_range_count; i++) {
                    if (uid_owner_matches(value, g_access_ranges[i].start,
                                          g_access_ranges[i].end)) {
                        seen[i] |= bit;
                        break;
                    }
                }
            }
            fclose(file);
        }
    }
    unlink(path);
    if (code != 0) {
        log_msg("cannot list reject chain (family=%d chain=%s)", family,
                chain);
        return false;
    }
    if (!listed) {
        log_msg("cannot read reject rule listing (family=%d chain=%s)",
                family, chain);
        return false;
    }
    for (size_t i = 0; i < g_access_range_count; i++) {
        unsigned missing = need & ~seen[i];
        if (missing != 0) {
            log_msg("REJECT rule verification failed "
                    "(family=%d chain=%s range=%llu-%llu missing=0x%x)",
                    family, chain, g_access_ranges[i].start,
                    g_access_ranges[i].end, missing);
            return false;
        }
    }
    return true;
}

/*
 * Verify every captured UID range's MARK rule with a single `iptables -S`
 * listing. The per-rule fallback applies rules one at a time, so a later
 * range accepted with exit 0 and silently dropped must not pass a probe that
 * only asked about the first range. dns_only selects the fallback :53 MARK
 * installed ahead of the LAN RETURNs; the general per-UID UDP MARK must not
 * accept a rule that carries any dport match.
 */
static bool mark_ranges_present(int family, const char *chain, bool dns_only) {
    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/mark-rules.%d", g_work,
             (int) getpid());
    int fd = open(path, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) {
        log_msg("cannot create MARK probe file: %s", strerror(errno));
        return false;
    }
    const char *argv[12];
    int n = 0;
    argv[n++] = iptables_path(family);
    argv[n++] = "-w";
    argv[n++] = "2";
    argv[n++] = "-t";
    argv[n++] = "mangle";
    argv[n++] = "-S";
    argv[n++] = chain;
    argv[n] = NULL;
    int code = runv_to(fd, argv[0], argv);
    close(fd);

    bool present[MAX_ACCESS_RANGES];
    memset(present, 0, sizeof(present));
    bool listed = false;
    if (code == 0) {
        FILE *file = fopen(path, "r");
        if (file != NULL) {
            listed = true;
            char line[1024];
            while (fgets(line, sizeof(line), file) != NULL) {
                if (!mark_target_matches(line, TPROXY_MARK) ||
                    strstr(line, " -p udp ") == NULL) {
                    continue;
                }
                bool has_dport = strstr(line, " --dport ") != NULL;
                bool dns = strstr(line, " --dport 53 ") != NULL;
                if (dns_only ? !dns : has_dport) {
                    continue;
                }
                const char *owner = strstr(line, "--uid-owner ");
                if (owner == NULL) {
                    continue;
                }
                owner += strlen("--uid-owner ");
                char value[64];
                size_t len = 0;
                while (owner[len] != '\0' && owner[len] != ' ' &&
                       owner[len] != '\t' && owner[len] != '\n' &&
                       len + 1 < sizeof(value)) {
                    value[len] = owner[len];
                    len++;
                }
                value[len] = '\0';
                for (size_t i = 0; i < g_access_range_count; i++) {
                    if (uid_owner_matches(value, g_access_ranges[i].start,
                                          g_access_ranges[i].end)) {
                        present[i] = true;
                        break;
                    }
                }
            }
            fclose(file);
        }
    }
    unlink(path);
    if (code != 0) {
        log_msg("cannot list MARK chain (family=%d chain=%s)", family, chain);
        return false;
    }
    if (!listed) {
        log_msg("cannot read MARK rule listing (family=%d chain=%s)", family,
                chain);
        return false;
    }
    for (size_t i = 0; i < g_access_range_count; i++) {
        if (!present[i]) {
            log_msg(dns_only ? "fallback DNS MARK verification failed "
                               "(family=%d chain=%s range=%llu-%llu)"
                             : "UDP MARK verification failed "
                               "(family=%d chain=%s range=%llu-%llu)",
                    family, chain, g_access_ranges[i].start,
                    g_access_ranges[i].end);
            return false;
        }
    }
    return true;
}

/*
 * Verify every captured UID range's TCP REDIRECT rule with a single
 * `iptables -S` listing. The first-range -C probe had the same gap as the
 * DNS and reject probes: the per-rule fallback installs one range at a
 * time, so a later range accepted with exit 0 and silently dropped still
 * let that app's TCP leave the device directly, unproxied.
 */
static bool tcp_redirect_ranges_present(int family, const char *table,
                                        const char *chain,
                                        const char *port) {
    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/redirect-rules.%d", g_work,
             (int) getpid());
    int fd = open(path, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) {
        log_msg("cannot create TCP redirect probe file: %s", strerror(errno));
        return false;
    }
    const char *argv[12];
    int n = 0;
    argv[n++] = iptables_path(family);
    argv[n++] = "-w";
    argv[n++] = "2";
    argv[n++] = "-t";
    argv[n++] = table;
    argv[n++] = "-S";
    argv[n++] = chain;
    argv[n] = NULL;
    int code = runv_to(fd, argv[0], argv);
    close(fd);

    char want[160];
    snprintf(want, sizeof(want), "-j REDIRECT --to-ports %s", port);
    bool present[MAX_ACCESS_RANGES];
    memset(present, 0, sizeof(present));
    bool listed = false;
    if (code == 0) {
        FILE *file = fopen(path, "r");
        if (file != NULL) {
            listed = true;
            char line[1024];
            while (fgets(line, sizeof(line), file) != NULL) {
                if (strstr(line, want) == NULL ||
                    strstr(line, " -p tcp ") == NULL) {
                    continue;
                }
                const char *owner = strstr(line, "--uid-owner ");
                if (owner == NULL) {
                    continue;
                }
                owner += strlen("--uid-owner ");
                char value[64];
                size_t len = 0;
                while (owner[len] != '\0' && owner[len] != ' ' &&
                       owner[len] != '\t' && owner[len] != '\n' &&
                       len + 1 < sizeof(value)) {
                    value[len] = owner[len];
                    len++;
                }
                value[len] = '\0';
                for (size_t i = 0; i < g_access_range_count; i++) {
                    if (uid_owner_matches(value, g_access_ranges[i].start,
                                          g_access_ranges[i].end)) {
                        present[i] = true;
                        break;
                    }
                }
            }
            fclose(file);
        }
    }
    unlink(path);
    if (code != 0) {
        log_msg("cannot list TCP redirect chain (family=%d chain=%s)",
                family, chain);
        return false;
    }
    if (!listed) {
        log_msg("cannot read TCP redirect rule listing (family=%d chain=%s)",
                family, chain);
        return false;
    }
    for (size_t i = 0; i < g_access_range_count; i++) {
        if (!present[i]) {
            log_msg("TCP REDIRECT rule verification failed "
                    "(family=%d port=%s range=%llu-%llu)",
                    family, port, g_access_ranges[i].start,
                    g_access_ranges[i].end);
            return false;
        }
    }
    return true;
}

static bool install_dns_chain(int family, const char *uid,
                              const char *listen) {
    /*
     * The core may report a wildcard or dual-stack listener ("[::]:15353")
     * even for the IPv4 path. The DNAT target must be a concrete address of
     * the chain's family, otherwise every rule fails with "Invalid address
     * format" while the caller still logs dns=on.
     */
    char dns[128];
    if (!dns_destination(family, listen, dns, sizeof(dns))) {
        log_msg("cannot use DNS listen address for family=%d: %s", family,
                listen == NULL || listen[0] == '\0' ? "(none)" : listen);
        return false;
    }

    const char *create[] = {"-t", "nat", "-N", CHAIN_NAME, NULL};
    run_iptables(family, create);
    const char *flush[] = {"-t", "nat", "-F", CHAIN_NAME, NULL};
    run_iptables(family, flush);

    const char *check[] = {"-t", "nat", "-C", "OUTPUT", "-j", CHAIN_NAME, NULL};
    if (run_iptables(family, check) != 0) {
        const char *jump[] = {"-t", "nat", "-A", "OUTPUT", "-j", CHAIN_NAME,
                              NULL};
        if (run_iptables(family, jump) != 0) {
            log_msg("cannot hook DNS chain into OUTPUT");
            return false;
        }
    }

    const char *app_return[] = {"-t", "nat", "-A", CHAIN_NAME, "-m", "owner",
                                "--uid-owner", uid, "-j", "RETURN", NULL};
    run_iptables(family, app_return);
    /*
     * Capture-all mode must also hijack root-UID resolver queries: Android's
     * resolver and Google Play's download stack issue DNS from UID 0, and
     * returning them here lets those lookups bypass fake-IP (Play updates
     * stall in rule/global mode). Allow/deny mode keeps the historical root
     * exemption so only the selected apps are affected.
     */
    bool capture_root_dns = g_access_mode == 2;
    if (!capture_root_dns) {
        const char *root_return[] = {"-t", "nat", "-A", CHAIN_NAME, "-m",
                                     "owner", "--uid-owner", "0", "-j",
                                     "RETURN", NULL};
        run_iptables(family, root_return);
    }

    if (family == 6) {
        /* The core's IPv6 relay lives on ::1. A query already addressed to
         * the relay must not be DNATed onto itself. */
        const char *loop_return[] = {"-t", "nat", "-A", CHAIN_NAME, "-d",
                                     "::1/128", "-j", "RETURN", NULL};
        run_iptables(6, loop_return);
    }

    if (g_access_range_count == 0 && !capture_root_dns) {
        log_msg("dns chain: access control captures no UIDs (family=%d)",
                family);
        return true;
    }

    /*
     * The DNAT rules are useless if the chain itself was never hooked into
     * OUTPUT. Some iptables builds accept the `-A OUTPUT -j` jump with exit
     * 0 and drop it, leaving a fully populated chain that is never visited;
     * verify the hook in the kernel before trusting the hijack.
     */
    const char *check_hook[] = {"-t", "nat", "-C", "OUTPUT", "-j",
                                CHAIN_NAME, NULL};
    if (run_iptables(family, check_hook) != 0) {
        log_msg("DNS chain hook verification failed (family=%d)", family);
        return false;
    }

    bool ok = true;
    struct batch_file batch;
    bool batched = batch_open(&batch, "iptables-dns");
    if (batched) {
        fprintf(batch.file, "*nat\n");
    }
    if (capture_root_dns) {
        const char *root_udp[] = {"-A", CHAIN_NAME, "-p", "udp",
                                  "--dport", "53", "-m", "owner",
                                  "--uid-owner", "0", "-j", "DNAT",
                                  "--to-destination", dns, NULL};
        const char *root_tcp[] = {"-A", CHAIN_NAME, "-p", "tcp",
                                  "--dport", "53", "-m", "owner",
                                  "--uid-owner", "0", "-j", "DNAT",
                                  "--to-destination", dns, NULL};
        if (batched) {
            batch_add(&batch, root_udp);
            batch_add(&batch, root_tcp);
        } else if (run_iptables(family, root_udp) != 0 ||
                   run_iptables(family, root_tcp) != 0) {
            ok = false;
        }
    }
    for (size_t i = 0; i < g_access_range_count; i++) {
        char range[64];
        snprintf(range, sizeof(range), "%llu-%llu",
                 g_access_ranges[i].start, g_access_ranges[i].end);
        const char *udp[] = {"-A", CHAIN_NAME, "-p", "udp",
                             "--dport", "53", "-m", "owner", "--uid-owner",
                             range, "-j", "DNAT", "--to-destination", dns,
                             NULL};
        const char *tcp[] = {"-A", CHAIN_NAME, "-p", "tcp",
                             "--dport", "53", "-m", "owner", "--uid-owner",
                             range, "-j", "DNAT", "--to-destination", dns,
                             NULL};
        if (batched) {
            batch_add(&batch, udp);
            batch_add(&batch, tcp);
        } else if (run_iptables(family, udp) != 0 ||
                   run_iptables(family, tcp) != 0) {
            ok = false;
        }
    }
    if (batched && run_iptables_batch(&batch, family, "nat") != 0) {
        ok = false;
    }
    /*
     * Some iptables builds accept a DNAT rule and report success while the
     * rule never reaches the kernel. Batching normally makes the DNAT
     * transactional, but the per-rule fallback can lose a single range;
     * probing only the first range leaves later captured apps sending :53
     * to the physical network in plaintext. Verifying the chain listing
     * covers every requested range without one process per rule.
     */
    if (ok && !dns_dnat_ranges_present(family, CHAIN_NAME, dns)) {
        ok = false;
    }
    if (ok) {
        log_msg("dns chain installed (family=%d dns=%s ranges=%zu)", family,
                dns, g_access_range_count);
    } else {
        log_msg("cannot install all DNS redirect rules (family=%d dns=%s)",
                family, dns);
    }
    return ok;
}

/*
 * Print the kernel's view of the TUN policy into root-tun.log. When the core
 * (app uid) cannot reach a proxy, this separates a miss in our capture rules
 * from a missing Android default-network route: the capture rule must skip
 * this uid, and `route get ... uid` must still resolve through netd.
 */
static void dump_routing_state(const char *uid) {
    const char *rules[] = {"rule", "show", NULL};
    const char *table[] = {"route", "show", "table", TABLE, NULL};
    const char *main_table[] = {"route", "show", "table", "main", NULL};
    const char *get_uid[] = {"route", "get", "1.1.1.1", "uid", uid, NULL};
    const char *get_root[] = {"route", "get", "1.1.1.1", NULL};

    log_msg("routing state (app uid %s):", uid);
    run_ip(4, rules);
    run_ip(4, table);
    run_ip(4, main_table);
    run_ip(4, get_uid);
    run_ip(4, get_root);
}

/*
 * `ip route show` exits 0 with empty output when the table exists but has no
 * default route, and some builds accept `route replace` without installing
 * it. Capture the listing so a missing default (tunnel or unreachable, either
 * family) fails closed: without it the capture table lookup finds no route
 * and the kernel continues to netd's physical default.
 */
static bool ip_route_default_present(int family, const char *table,
                                     const char *want) {
    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/route-check.%d", g_work,
             (int) getpid());
    int fd = open(path, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) {
        log_msg("cannot create route probe file: %s", strerror(errno));
        return false;
    }
    const char *argv[8];
    int n = 0;
    argv[n++] = IP_PATH;
    if (family == 6) {
        argv[n++] = "-6";
    }
    argv[n++] = "route";
    argv[n++] = "show";
    argv[n++] = "default";
    argv[n++] = "table";
    argv[n++] = table;
    argv[n] = NULL;
    int code = runv_to(fd, IP_PATH, argv);
    char buf[2048];
    ssize_t len = -1;
    if (lseek(fd, 0, SEEK_SET) >= 0) {
        len = read(fd, buf, sizeof(buf) - 1);
    }
    close(fd);
    unlink(path);
    if (code != 0 || len <= 0) {
        return false;
    }
    buf[len] = '\0';
    if (strstr(buf, "default") == NULL) {
        return false;
    }
    if (want != NULL && strstr(buf, want) == NULL) {
        return false;
    }
    return true;
}

/* True when the line ends with `lookup <table>` (not `lookup 1000`). */
static bool line_has_lookup_table(const char *line, const char *table) {
    char want[32];
    snprintf(want, sizeof(want), "lookup %s", table);
    size_t len = strlen(want);
    const char *p = line;
    while ((p = strstr(p, want)) != NULL) {
        char next = p[len];
        if (next == '\0' || next == '\n' || next == '\r' ||
            next == ' ' || next == '\t') {
            return true;
        }
        p += len;
    }
    return false;
}

/*
 * Read `ip rule show` and require the fwmark rule this backend installed.
 * `ip rule add` is another netlink write that some builds accept with exit 0
 * and never install; without the rule the capture table is never selected for
 * marked packets and the transparent listener sees nothing. Match the
 * preference prefix, the exact mark and the lookup table separately so a
 * different rule cannot satisfy the probe.
 */
static bool ip_rule_fwmark_present(int family, const char *pref,
                                   const char *mark, const char *table) {
    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/tproxy-rule.%d", g_work,
             (int) getpid());
    int fd = open(path, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) {
        log_msg("cannot create TPROXY rule probe file: %s", strerror(errno));
        return false;
    }
    const char *argv[6];
    int n = 0;
    argv[n++] = IP_PATH;
    if (family == 6) {
        argv[n++] = "-6";
    }
    argv[n++] = "rule";
    argv[n++] = "show";
    argv[n] = NULL;
    int code = runv_to(fd, IP_PATH, argv);
    if (code != 0 || lseek(fd, 0, SEEK_SET) < 0) {
        close(fd);
        unlink(path);
        return false;
    }
    FILE *file = fdopen(fd, "r");
    if (file == NULL) {
        close(fd);
        unlink(path);
        return false;
    }
    char prefix[32];
    snprintf(prefix, sizeof(prefix), "%s:", pref);
    bool found = false;
    char line[512];
    while (!found && fgets(line, sizeof(line), file) != NULL) {
        const char *p = line;
        while (*p == ' ' || *p == '\t') {
            p++;
        }
        if (strncmp(p, prefix, strlen(prefix)) != 0) {
            continue;
        }
        if (strstr(line, "fwmark ") == NULL ||
            strstr(line, mark) == NULL ||
            !line_has_lookup_table(line, table)) {
            continue;
        }
        found = true;
    }
    fclose(file);
    unlink(path);
    return found;
}

/*
 * Verify both halves of the TPROXY policy routing from the kernel's view.
 * `ip rule add` and `ip route add` can each return success while the netlink
 * write is dropped: the rule alone leaves marked packets on netd's physical
 * default, the route alone is never selected, and either way hev starts but
 * no marked packet reaches the transparent listener.
 */
static bool tproxy_policy_routing_present(int family, const char *pref,
                                          const char *mark) {
    enum {
        POLICY_RULE = 1u << 0,
        POLICY_ROUTE = 1u << 1,
        POLICY_ALL = POLICY_RULE | POLICY_ROUTE,
    };
    unsigned missing = POLICY_ALL;
    if (ip_rule_fwmark_present(family, pref, mark, TPROXY_TABLE)) {
        missing &= ~POLICY_RULE;
    }
    if (ip_route_default_present(family, TPROXY_TABLE,
                                 "local default dev lo")) {
        missing &= ~POLICY_ROUTE;
    }
    if (missing != 0) {
        log_msg("TPROXY policy routing verification failed "
                "(family=%d missing=0x%x)", family, missing);
        return false;
    }
    return true;
}

/*
 * Some `ip` builds accept `rule add` with exit 0 but never install the rule
 * (the netlink write is dropped). Without the per-range policy rules the
 * capture table is never selected, so the selected UIDs keep using netd's
 * physical default. Count the kernel's own view instead of trusting exit
 * codes, and refuse the backend when fewer rules exist than were requested.
 */
static int count_kernel_capture_rules(int family) {
    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/rule-check.%d", g_work,
             (int) getpid());
    int fd = open(path, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) {
        log_msg("cannot create rule probe file: %s", strerror(errno));
        return -1;
    }
    const char *argv[6];
    int n = 0;
    argv[n++] = IP_PATH;
    if (family == 6) {
        argv[n++] = "-6";
    }
    argv[n++] = "rule";
    argv[n++] = "show";
    argv[n] = NULL;
    int code = runv_to(fd, IP_PATH, argv);
    if (code != 0 || lseek(fd, 0, SEEK_SET) < 0) {
        close(fd);
        unlink(path);
        return -1;
    }
    FILE *file = fdopen(fd, "r");
    if (file == NULL) {
        close(fd);
        unlink(path);
        return -1;
    }
    int count = 0;
    char line[512];
    while (fgets(line, sizeof(line), file) != NULL) {
        if (strstr(line, "uidrange") != NULL &&
            line_has_lookup_table(line, TABLE)) {
            count++;
        }
    }
    fclose(file);
    unlink(path);
    return count;
}

static bool install_capture_rules(int family) {
    if (g_access_range_count == 0) {
        log_msg("access control: no UIDs to capture (family=%d)", family);
        return true;
    }
    bool ok = true;
    struct batch_file batch;
    bool batched = batch_open(&batch, "ip-rules");
    for (size_t i = 0; i < g_access_range_count; i++) {
        char range[64];
        char pref[32];
        snprintf(range, sizeof(range), "%llu-%llu",
                 g_access_ranges[i].start, g_access_ranges[i].end);
        snprintf(pref, sizeof(pref), "%d", PREF_ACCESS_BASE + (int) i);
        const char *args[] = {"rule", "add", "pref", pref, "iif", "lo",
                              "uidrange", range, "lookup", TABLE, NULL};
        if (batched) {
            batch_add(&batch, args);
        } else if (run_ip(family, args) != 0) {
            log_msg("cannot add capture rule family=%d range=%s", family,
                    range);
            ok = false;
        }
    }
    if (batched && run_ip_batch_file(&batch, family, false) != 0) {
        log_msg("cannot install %s capture rules (family=%d)",
                TABLE, family);
        ok = false;
    }
    if (ok) {
        int installed = count_kernel_capture_rules(family);
        if (installed < 0 || (size_t) installed < g_access_range_count) {
            log_msg("capture rules missing from kernel (family=%d "
                    "installed=%d want=%zu)",
                    family, installed, g_access_range_count);
            ok = false;
        }
    }
    return ok;
}

static bool install_routes(const char *name, const char *ipv6,
                           const char *uid, const char *dns,
                           const char *dns6) {
    /*
     * The proxy core (app UID) and root must never enter the tunnel.
     * Android's main routing table is normally empty, so the previous
     * `uidrange ... lookup main` bypass had no route and fell through to the
     * capture rule, feeding the core's dials back into its own TUN until the
     * whole process drowned in reconnect storms. RootAccessRanges in the app
     * removes the app UID from every access-controlled range; the fallback
     * (no access-ranges file) keeps the historical split around the app UID.
     * netd's rules (pref 10000+) route everything else on the physical
     * network.
     */
    long app_uid = strtol(uid, NULL, 10);
    if (app_uid <= 1 || app_uid >= 4294967294L) {
        fail("invalid app uid: %s", uid);
    }

    for (size_t i = 0; i < LAN_V4_COUNT; i++) {
        const char *args[] = {"route", "add", "throw", g_lan_v4_dst[i],
                              "table", TABLE, NULL};
        run_ip(4, args);
    }
    for (size_t i = 0; i < LAN_V6_COUNT; i++) {
        const char *args[] = {"route", "add", "throw", g_lan_v6_dst[i],
                              "table", TABLE, NULL};
        run_ip(6, args);
    }

    const char *default4[] = {"route", "replace", "default", "dev", name,
                              "table", TABLE, NULL};
    if (run_ip(4, default4) != 0) {
        fail("cannot install IPv4 default route on %s", name);
    }

    if (!install_capture_rules(4)) {
        fail("cannot install IPv4 capture rules (uidrange unsupported)");
    }

    /*
     * Same silent-drop hazard as IPv6 below: `route replace` may exit 0
     * without installing the route. With no default in the capture table the
     * policy lookup falls through to netd's physical IPv4 default, so the
     * captured UIDs bypass the tunnel. Verify the table actually resolves to
     * the tunnel device whenever UIDs are captured.
     */
    bool capture_ok = true;
    if (g_access_range_count > 0) {
        char want[64];
        snprintf(want, sizeof(want), "dev %s", name);
        if (!ip_route_default_present(4, TABLE, want)) {
            log_msg("IPv4 capture table has no usable default route; "
                    "refusing to start");
            capture_ok = false;
        }
    }

    /*
     * IPv6 must never leak around the tunnel. A transient failure to create
     * the policy default route used to short-circuit the capture rules via
     * `route && rules`, leaving IPv6 on netd's physical path with no
     * black-hole at all. Attempt the rules in every case; when the route is
     * unavailable point the capture table at an unreachable default so the
     * UIDs that do get captured are dropped instead of escaping.
     */
    bool v6_routed = false;
    if (ipv6 != NULL && ipv6[0] != '\0') {
        const char *default6[] = {"route", "replace", "default", "dev", name,
                                  "table", TABLE, NULL};
        v6_routed = run_ip(6, default6) == 0;
    }
    if (!v6_routed) {
        const char *block6[] = {"route", "replace", "unreachable", "default",
                                "table", TABLE, NULL};
        run_ip(6, block6);
    }
    /*
     * The capture table is useless without the per-range policy rules that
     * select it. If `ip -6 rule add` is rejected (or both the batch and the
     * per-line fallback fail), captured UIDs fall through to netd's physical
     * IPv6 default and leak around the tunnel. Do not write ready in that
     * state: the supervisor falls back to another backend instead.
     */
    if (install_capture_rules(6)) {
        log_msg(v6_routed ? "IPv6 routing installed" : "IPv6 black-holed");
    } else {
        log_msg("IPv6 capture rules not installed; refusing to start");
        capture_ok = false;
    }
    /*
     * The policy rules select table 100, but if its default route was not
     * actually installed (a rejected or silently dropped replace), the
     * lookup finds no route in table 100 and the kernel continues to netd's
     * physical IPv6 default. Verify the selected default matches the path we
     * intended: the tunnel device, or unreachable for the black-hole.
     */
    if (g_access_range_count > 0) {
        char want[64];
        snprintf(want, sizeof(want), "dev %s", name);
        if (!ip_route_default_present(6, TABLE,
                                      v6_routed ? want : "unreachable")) {
            log_msg("IPv6 capture table has no usable default route; "
                    "refusing to start");
            capture_ok = false;
        }
    }

    /*
     * The in-tunnel fake DNS is the only reason the core answers queries
     * with fake-IPs. install_dns_chain() already probes the kernel because
     * some iptables builds accept the DNAT rules and drop them; ignoring
     * its result used to leave the helper "ready" with captured apps'
     * :53 still on the physical path (LAN resolvers hit the throw routes).
     * Refuse to start so the supervisor falls back to another backend.
     */
    bool dns_ok = true;
    if (dns != NULL && dns[0] != '\0') {
        if (!install_dns_chain(4, uid, dns)) {
            log_msg("TUN IPv4 DNS hijack incomplete; refusing to start");
            dns_ok = false;
        }
    }
    if (ipv6 != NULL && ipv6[0] != '\0' && dns6 != NULL && dns6[0] != '\0') {
        if (!install_dns_chain(6, uid, dns6)) {
            log_msg("TUN IPv6 DNS hijack incomplete; refusing to start");
            dns_ok = false;
        }
    }

    dump_routing_state(uid);
    return capture_ok && dns_ok;
}

static void monitor_app(pid_t app_pid) {
    while (!g_stop) {
        if (kill(app_pid, 0) != 0 && errno == ESRCH) {
            log_msg("app pid %d is gone", (int) app_pid);
            break;
        }
        sleep_ms(1000);
    }
}

static bool parse_int(const char *value, long min, long max, long *out) {
    char *end = NULL;
    errno = 0;
    long parsed = strtol(value, &end, 10);
    if (errno != 0 || end == value || *end != '\0' || parsed < min ||
        parsed > max) {
        return false;
    }
    *out = parsed;
    return true;
}

static bool valid_cidr(const char *cidr, int family) {
    char copy[INET6_ADDRSTRLEN + 8];
    snprintf(copy, sizeof(copy), "%s", cidr);
    char *slash = strchr(copy, '/');
    if (slash == NULL) {
        return false;
    }
    *slash = '\0';
    int prefix = atoi(slash + 1);
    if (family == 4) {
        struct in_addr addr;
        return inet_pton(AF_INET, copy, &addr) == 1 && prefix >= 0 &&
               prefix <= 32;
    }
    struct in6_addr addr6;
    return inet_pton(AF_INET6, copy, &addr6) == 1 && prefix >= 0 &&
           prefix <= 128;
}

static void open_log(void) {
    if (g_work[0] == '\0') {
        return;
    }
    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/root-tun.log", g_work);
    g_log = fopen(path, "a");
    if (g_log) {
        setvbuf(g_log, NULL, _IOLBF, 0);
    }
}

/* Checks /proc/net/tcp{,6} for a LISTEN socket on the port without connecting.
 * A probe connection would be accepted by the redir listener, which used to
 * dial it back into itself and spin forever. */
static bool proc_has_listen_port(const char *path, unsigned int port) {
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        return false;
    }
    char line[512];
    bool found = false;
    while (!found && fgets(line, sizeof(line), f) != NULL) {
        char sl[32];
        char local[160];
        unsigned int state = 0;
        if (sscanf(line, " %31s %159s %*s %x", sl, local, &state) != 3) {
            continue;
        }
        if (state != 0x0A) { /* TCP_LISTEN */
            continue;
        }
        char *colon = strrchr(local, ':');
        if (colon != NULL && strtoul(colon + 1, NULL, 16) == port) {
            found = true;
        }
    }
    fclose(f);
    return found;
}

static bool redir_port_listening(int port) {
    return proc_has_listen_port("/proc/net/tcp", (unsigned int) port) ||
           proc_has_listen_port("/proc/net/tcp6", (unsigned int) port);
}

static bool wait_for_redir_port(int port, int timeout_ms) {
    int waited = 0;
    while (!g_stop && waited < timeout_ms) {
        if (redir_port_listening(port)) {
            return true;
        }
        sleep_ms(100);
        waited += 100;
    }
    return redir_port_listening(port);
}

/*
 * The core DNS server may listen on a wildcard or dual-stack address
 * (0.0.0.0, [::], or a bare port), while the TUN backend passes the
 * in-tunnel fake DNS address without a port ("198.51.100.2",
 * "fdfe:dcba:9876::2"). A local DNAT must target a concrete address of the
 * chain's family, so wildcards are rewritten to the loopback address of that
 * family. An omitted port keeps the :53 matched by every caller.
 * Returns false when the value is unusable.
 */
static bool dns_destination(int family, const char *listen, char *out,
                            size_t out_size) {
    if (listen == NULL || listen[0] == '\0') {
        return false;
    }
    char copy[128];
    snprintf(copy, sizeof(copy), "%s", listen);
    char *host = copy;
    char *port = NULL;
    long port_value = 53;

    if (copy[0] == '[') {
        /* "[host]" (bare, TUN form) or the core's "[host]:port". */
        char *close = strchr(copy, ']');
        if (close == NULL) {
            return false;
        }
        *close = '\0';
        host = copy + 1;
        if (close[1] == ':') {
            port = close + 2;
        } else if (close[1] != '\0') {
            return false;
        }
    } else {
        /*
         * Parse a bare literal as a whole address before looking for a port:
         * the TUN fake-DNS address has no port, and an IPv6 literal contains
         * colons that must not be mistaken for one. The core reports a v6
         * host:port in the bracketed form handled above.
         */
        bool literal;
        if (family == 4) {
            struct in_addr v4;
            literal = inet_pton(AF_INET, copy, &v4) == 1;
        } else {
            struct in6_addr v6;
            literal = inet_pton(AF_INET6, copy, &v6) == 1;
        }
        if (!literal && strcmp(copy, "::") == 0) {
            /* Dual-stack wildcard without a port. */
            literal = family == 4;
        }
        if (!literal) {
            port = strrchr(copy, ':');
            if (port != NULL) {
                *port++ = '\0';
            }
        }
    }
    if (port != NULL && !parse_int(port, 1, 65535, &port_value)) {
        return false;
    }

    if (family == 4) {
        struct in_addr v4;
        if (strcmp(host, "0.0.0.0") == 0 || strcmp(host, "::") == 0 ||
            host[0] == '\0') {
            host = "127.0.0.1";
        } else if (inet_pton(AF_INET, host, &v4) != 1) {
            /* IPv6 listener: the IPv4 DNAT cannot target it. */
            return false;
        }
        snprintf(out, out_size, "%s:%ld", host, port_value);
        return true;
    }

    struct in6_addr v6;
    if (strcmp(host, "::") == 0 || host[0] == '\0') {
        host = "::1";
    } else if (inet_pton(AF_INET6, host, &v6) != 1) {
        /* IPv4 listener cannot receive the IPv6 DNAT. */
        return false;
    }
    snprintf(out, out_size, "[%s]:%ld", host, port_value);
    return true;
}

static bool ensure_hook(int family, const char *table, const char *chain) {
    const char *check[] = {"-t", table, "-C", "OUTPUT", "-j", chain, NULL};
    if (run_iptables(family, check) == 0) {
        return true;
    }
    const char *jump[] = {"-t", table, "-A", "OUTPUT", "-j", chain, NULL};
    if (run_iptables(family, jump) != 0) {
        log_msg("cannot hook %s into %s OUTPUT", chain, table);
        return false;
    }
    return true;
}

/*
 * Tether rules must run before Android's tethering chains: those chains
 * DNAT DNS and accept forwarded traffic for their own accounting. Inserting
 * our jump at the head of PREROUTING (and INPUT for the DNS guard) keeps the
 * capture in front of them.
 */
static bool ensure_pre_hook(int family, const char *table, const char *builtin,
                            const char *chain) {
    const char *check[] = {"-t", table, "-C", builtin, "-j", chain, NULL};
    if (run_iptables(family, check) == 0) {
        return true;
    }
    const char *jump[] = {"-t", table, "-I", builtin, "1", "-j", chain, NULL};
    if (run_iptables(family, jump) != 0) {
        log_msg("cannot hook %s into %s %s", chain, table, builtin);
        return false;
    }
    return true;
}

/*
 * Scope 00 in /proc/net/if_inet6 is a global address (including ULA). A
 * link-local fe80:: address exists on IPv4-only Wi-Fi too, so it must not
 * count: the IPv6 guard is only essential when this host can actually reach
 * IPv6. Loopback is skipped for the same reason.
 */
static bool host_has_ipv6(void) {
    FILE *file = fopen(IPV6_ADDR_PATH, "r");
    if (file == NULL) {
        return false;
    }
    char line[256];
    bool found = false;
    while (fgets(line, sizeof(line), file) != NULL) {
        char addr[33];
        char ifname[64];
        unsigned index;
        unsigned prefix;
        unsigned scope;
        unsigned flags;
        if (sscanf(line, "%32s %x %x %x %x %63s", addr, &index, &prefix,
                   &scope, &flags, ifname) != 6) {
            continue;
        }
        if (scope == 0 && strcmp(ifname, "lo") != 0) {
            found = true;
            break;
        }
    }
    fclose(file);
    return found;
}

/*
 * The REDIRECT listener binds 127.0.0.1, so IPv6 TCP cannot be proxied at
 * all. If IPv6 is left untouched, a browser that picks an IPv6 address
 * connects directly: the page loads, but the connection never reaches the
 * core and never shows up in the connections page. Reject non-exempt IPv6
 * TCP, QUIC (UDP 443) and DNS so clients fall back to IPv4, where the
 * REDIRECT chain can see them. Other IPv6 UDP is left alone so IMS/VoLTE
 * keeps working; TUN(ROOT) remains the backend for full IPv6 capture.
 *
 * The app-uid exemption is mandatory: without it the core's own IPv6
 * outbound dials would be rejected and the process would lose IPv6
 * upstream connectivity. If that rule cannot be installed, remove the chain
 * instead of leaving a guard that can break the core.
 */
static bool install_redir_ipv6_guard(const char *uid) {
    bool ok = true;

    const char *create[] = {"-t", "filter", "-N", REDIR6_CHAIN, NULL};
    run_iptables(6, create);
    const char *flush[] = {"-t", "filter", "-F", REDIR6_CHAIN, NULL};
    run_iptables(6, flush);

    const char *app_return[] = {"-t", "filter", "-A", REDIR6_CHAIN, "-m",
                                "owner", "--uid-owner", uid, "-j", "RETURN",
                                NULL};
    if (run_iptables(6, app_return) != 0) {
        log_msg("cannot exempt app uid %s from the IPv6 guard", uid);
        cleanup_output_chain(6, "filter", REDIR6_CHAIN);
        return false;
    }

    if (!ensure_hook(6, "filter", REDIR6_CHAIN)) {
        cleanup_output_chain(6, "filter", REDIR6_CHAIN);
        return false;
    }

    const char *root_return[] = {"-t", "filter", "-A", REDIR6_CHAIN, "-m",
                                 "owner", "--uid-owner", "0", "-j", "RETURN",
                                 NULL};
    const char *loop_return[] = {"-t", "filter", "-A", REDIR6_CHAIN, "-d",
                                 "::1/128", "-j", "RETURN", NULL};
    if (run_iptables(6, root_return) != 0 ||
        run_iptables(6, loop_return) != 0) {
        ok = false;
    }
    const char *link_return[] = {"-A", REDIR6_CHAIN, "-d", "fe80::/10", "-j",
                                 "RETURN", NULL};
    const char *ula_return[] = {"-A", REDIR6_CHAIN, "-d", "fc00::/7", "-j",
                                "RETURN", NULL};
    const char *mcast_return[] = {"-A", REDIR6_CHAIN, "-d", "ff00::/8", "-j",
                                  "RETURN", NULL};
    struct batch_file guard_batch;
    bool guard_batched = batch_open(&guard_batch, "iptables-guard");
    if (guard_batched) {
        fprintf(guard_batch.file, "*filter\n");
    }
    /*
     * Reject captured apps' UDP/53 and TCP/53 ahead of the LAN RETURNs.
     * Android resolves through the router, which lives in fe80::/10 or
     * fc00::/7: a RETURN installed first would let IPv6 DNS leave in
     * plaintext whenever no IPv6 DNS DNAT exists (root.75 fixed the IPv4
     * QUIC and mangle chains the same way). TCP matters after the UDP
     * reject forces the resolver to retry; the generic TCP reject is below
     * the RETURNs. Loopback is already above, so a query DNATed to ::1 is
     * still allowed.
     */
    for (size_t i = 0; i < g_access_range_count; i++) {
        char range[64];
        snprintf(range, sizeof(range), "%llu-%llu",
                 g_access_ranges[i].start, g_access_ranges[i].end);
        const char *dns_reject[] = {"-A", REDIR6_CHAIN, "-p",
                                    "udp", "--dport", "53", "-m", "owner",
                                    "--uid-owner", range, "-j", "REJECT",
                                    NULL};
        const char *dns_tcp_reject[] = {"-A", REDIR6_CHAIN, "-p",
                                        "tcp", "--dport", "53", "-m",
                                        "owner", "--uid-owner", range, "-j",
                                        "REJECT", NULL};
        if (guard_batched) {
            batch_add(&guard_batch, dns_reject);
            batch_add(&guard_batch, dns_tcp_reject);
        } else if (run_iptables(6, dns_reject) != 0 ||
                   run_iptables(6, dns_tcp_reject) != 0) {
            ok = false;
        }
    }
    /* LAN services and LAN UDP/443 stay direct: the destination RETURNs
     * precede the generic TCP and QUIC rejects. */
    if (guard_batched) {
        batch_add(&guard_batch, link_return);
        batch_add(&guard_batch, ula_return);
        batch_add(&guard_batch, mcast_return);
    } else if (run_iptables(6, link_return) != 0 ||
               run_iptables(6, ula_return) != 0 ||
               run_iptables(6, mcast_return) != 0) {
        ok = false;
    }
    for (size_t i = 0; i < g_access_range_count; i++) {
        char range[64];
        snprintf(range, sizeof(range), "%llu-%llu",
                 g_access_ranges[i].start, g_access_ranges[i].end);
        const char *tcp_reject[] = {"-A", REDIR6_CHAIN, "-p",
                                    "tcp", "-m", "owner", "--uid-owner",
                                    range, "-j", "REJECT", NULL};
        const char *quic_reject[] = {"-A", REDIR6_CHAIN,
                                     "-p", "udp", "--dport", "443", "-m",
                                     "owner", "--uid-owner", range, "-j",
                                     "REJECT", NULL};
        if (guard_batched) {
            batch_add(&guard_batch, tcp_reject);
            batch_add(&guard_batch, quic_reject);
        } else if (run_iptables(6, tcp_reject) != 0 ||
                   run_iptables(6, quic_reject) != 0) {
            ok = false;
        }
    }
    if (guard_batched &&
        run_iptables_batch(&guard_batch, 6, "filter") != 0) {
        ok = false;
    }

    /* Verify against the kernel, same as the IPv4 chains. */
    const char *check_hook[] = {"-t", "filter", "-C", "OUTPUT", "-j",
                                REDIR6_CHAIN, NULL};
    const char *check_app[] = {"-t", "filter", "-C", REDIR6_CHAIN, "-m",
                               "owner", "--uid-owner", uid, "-j", "RETURN",
                               NULL};
    bool verify_ok = run_iptables(6, check_hook) == 0 &&
                     run_iptables(6, check_app) == 0;
    if (g_access_range_count > 0) {
        verify_ok = verify_ok &&
                    reject_ranges_present(6, "filter", REDIR6_CHAIN,
                                          REJECT_RULE_TCP |
                                          REJECT_RULE_UDP443 |
                                          REJECT_RULE_UDP53 |
                                          REJECT_RULE_TCP53);
    }
    if (!verify_ok) {
        ok = false;
    }
    if (ok) {
        log_msg("ipv6 guard installed: tcp, udp/443, udp/tcp 53 -> REJECT");
    } else {
        log_msg("IPv6 guard verification failed; IPv6 may bypass the proxy");
        /* Do not leave a half-installed guard hooked: on an IPv4-only host we
         * keep REDIRECT, and the next network may carry IPv6. A partial chain
         * would reject only some families and look like a working guard. */
        cleanup_output_chain(6, "filter", REDIR6_CHAIN);
    }
    return ok;
}

/*
 * Local IPv6 TCP cannot reach a TPROXY listener: the kernel resolves the
 * connect() route before mangle OUTPUT runs, so the mark never applies and
 * the SYN leaves without a transparent owner. Pure TPROXY and hybrid proxy
 * IPv6 UDP through hev, but IPv6 TCP would just time out. Reject it for the
 * captured UIDs so Happy Eyeballs falls back to IPv4, where REDIRECT owns
 * TCP. Loopback, link-local, ULA and multicast destinations are exempt so
 * direct LAN/IPv6 services keep working, except TCP :53 when the IPv6 DNS
 * DNAT is unavailable: that must not fall back to the LAN resolver ahead of
 * the rejection. Best-effort: a failure must not prevent the IPv4/UDP
 * capture from starting.
 */
static bool install_tproxy6_tcp_guard(const char *uid, bool dns6_hijack) {
    bool ok = true;

    const char *create[] = {"-t", "filter", "-N", TPROXY6_GUARD, NULL};
    run_iptables(6, create);
    const char *flush[] = {"-t", "filter", "-F", TPROXY6_GUARD, NULL};
    run_iptables(6, flush);

    const char *app_return[] = {"-t", "filter", "-A", TPROXY6_GUARD, "-m",
                                "owner", "--uid-owner", uid, "-j", "RETURN",
                                NULL};
    if (run_iptables(6, app_return) != 0) {
        log_msg("cannot exempt app uid %s from the IPv6 TCP guard", uid);
        cleanup_output_chain(6, "filter", TPROXY6_GUARD);
        return false;
    }
    if (!ensure_hook(6, "filter", TPROXY6_GUARD)) {
        cleanup_output_chain(6, "filter", TPROXY6_GUARD);
        return false;
    }

    const char *root_return[] = {"-t", "filter", "-A", TPROXY6_GUARD, "-m",
                                 "owner", "--uid-owner", "0", "-j", "RETURN",
                                 NULL};
    const char *loop_return[] = {"-t", "filter", "-A", TPROXY6_GUARD, "-d",
                                 "::1/128", "-j", "RETURN", NULL};
    if (run_iptables(6, root_return) != 0 ||
        run_iptables(6, loop_return) != 0) {
        ok = false;
    }
    const char *link_return[] = {"-A", TPROXY6_GUARD, "-d", "fe80::/10", "-j",
                                 "RETURN", NULL};
    const char *ula_return[] = {"-A", TPROXY6_GUARD, "-d", "fc00::/7", "-j",
                                "RETURN", NULL};
    const char *mcast_return[] = {"-A", TPROXY6_GUARD, "-d", "ff00::/8", "-j",
                                  "RETURN", NULL};

    struct batch_file batch;
    bool batched = batch_open(&batch, "iptables-tproxy6-guard");
    if (batched) {
        fprintf(batch.file, "*filter\n");
    }
    /*
     * Without an IPv6 DNS DNAT, TCP :53 from a captured app to the router
     * (a link-local/ULA destination) would hit the LAN RETURNs before the
     * generic TCP reject and resolve in plaintext. Reject per-UID TCP :53
     * ahead of the RETURNs; with the DNAT active the query is rewritten to
     * ::1 and the loopback RETURN above already lets it through.
     */
    bool dns6_reject = !dns6_hijack && g_access_range_count > 0;
    if (dns6_reject) {
        for (size_t i = 0; i < g_access_range_count; i++) {
            char range[64];
            snprintf(range, sizeof(range), "%llu-%llu",
                     g_access_ranges[i].start, g_access_ranges[i].end);
            const char *dns_reject[] = {"-A", TPROXY6_GUARD, "-p", "tcp",
                                        "--dport", "53", "-m", "owner",
                                        "--uid-owner", range, "-j", "REJECT",
                                        NULL};
            if (batched) {
                batch_add(&batch, dns_reject);
            } else if (run_iptables(6, dns_reject) != 0) {
                ok = false;
            }
        }
    }
    if (batched) {
        batch_add(&batch, link_return);
        batch_add(&batch, ula_return);
        batch_add(&batch, mcast_return);
    } else if (run_iptables(6, link_return) != 0 ||
               run_iptables(6, ula_return) != 0 ||
               run_iptables(6, mcast_return) != 0) {
        ok = false;
    }
    for (size_t i = 0; i < g_access_range_count; i++) {
        char range[64];
        snprintf(range, sizeof(range), "%llu-%llu",
                 g_access_ranges[i].start, g_access_ranges[i].end);
        const char *tcp_reject[] = {"-A", TPROXY6_GUARD, "-p", "tcp", "-m",
                                    "owner", "--uid-owner", range, "-j",
                                    "REJECT", NULL};
        if (batched) {
            batch_add(&batch, tcp_reject);
        } else if (run_iptables(6, tcp_reject) != 0) {
            ok = false;
        }
    }
    if (batched && run_iptables_batch(&batch, 6, "filter") != 0) {
        ok = false;
    }

    const char *check_hook[] = {"-t", "filter", "-C", "OUTPUT", "-j",
                                TPROXY6_GUARD, NULL};
    const char *check_app[] = {"-t", "filter", "-C", TPROXY6_GUARD, "-m",
                               "owner", "--uid-owner", uid, "-j", "RETURN",
                               NULL};
    bool verify_ok = run_iptables(6, check_hook) == 0 &&
                     run_iptables(6, check_app) == 0;
    if (g_access_range_count > 0) {
        /*
         * Every captured range needs its generic TCP reject and, without an
         * IPv6 DNS DNAT, the earlier TCP :53 reject. The old first-range -C
         * probes passed while a later range accepted with exit 0 and
         * silently dropped kept using IPv6 TCP directly.
         */
        unsigned need = REJECT_RULE_TCP;
        if (dns6_reject) {
            need |= REJECT_RULE_TCP53;
        }
        verify_ok = verify_ok &&
                    reject_ranges_present(6, "filter", TPROXY6_GUARD, need);
    }
    if (!verify_ok) {
        ok = false;
    }
    if (ok) {
        log_msg("ipv6 tcp guard installed: tcp -> REJECT (fallback to IPv4)");
    } else {
        log_msg("IPv6 TCP guard verification failed; v6-only TCP may time out");
    }
    return ok;
}

static bool install_redir_rules(const char *port, const char *uid,
                                const char *dns_listen, bool quic_guard) {
    bool ok = true;
    bool dns_installed = false;
    load_access_config(uid);
    g_redir_dns_installed = false;

    const char *create[] = {"-t", "nat", "-N", REDIR_CHAIN, NULL};
    run_iptables(4, create);
    const char *flush[] = {"-t", "nat", "-F", REDIR_CHAIN, NULL};
    run_iptables(4, flush);
    if (!ensure_hook(4, "nat", REDIR_CHAIN)) {
        ok = false;
    }

    const char *app_return[] = {"-t", "nat", "-A", REDIR_CHAIN, "-m", "owner",
                                "--uid-owner", uid, "-j", "RETURN", NULL};
    if (run_iptables(4, app_return) != 0) {
        log_msg("cannot exempt app uid %s from REDIRECT", uid);
        ok = false;
    }
    /*
     * Capture-all mode must also hijack root-UID resolver queries: Android's
     * resolver and Google Play's download stack issue DNS from UID 0, and
     * returning them here lets those lookups bypass fake-IP (Play updates
     * stall in rule/global mode). Allow/deny mode keeps the historical root
     * exemption so only the selected apps are affected.
     */
    bool capture_root_dns = g_access_mode == 2;
    if (!capture_root_dns) {
        const char *root_return[] = {"-t", "nat", "-A", REDIR_CHAIN, "-m",
                                     "owner", "--uid-owner", "0", "-j",
                                     "RETURN", NULL};
        if (run_iptables(4, root_return) != 0) {
            log_msg("cannot exempt root from REDIRECT");
            ok = false;
        }
    }

    struct batch_file nat_batch;
    bool nat_batched = batch_open(&nat_batch, "iptables-redir");
    if (nat_batched) {
        fprintf(nat_batch.file, "*nat\n");
    }

    char dns[128] = {0};
    bool have_dns = dns_destination(4, dns_listen, dns, sizeof(dns));
    if (have_dns) {
        if (g_access_range_count == 0 && !capture_root_dns) {
            log_msg("access control: no UIDs for DNS redirect");
        }
        bool dns_ok = true;
        if (capture_root_dns) {
            const char *root_udp[] = {"-A", REDIR_CHAIN, "-p", "udp",
                                      "--dport", "53", "-m", "owner",
                                      "--uid-owner", "0", "-j", "DNAT",
                                      "--to-destination", dns, NULL};
            const char *root_tcp[] = {"-A", REDIR_CHAIN, "-p", "tcp",
                                      "--dport", "53", "-m", "owner",
                                      "--uid-owner", "0", "-j", "DNAT",
                                      "--to-destination", dns, NULL};
            if (nat_batched) {
                batch_add(&nat_batch, root_udp);
                batch_add(&nat_batch, root_tcp);
            } else if (run_iptables(4, root_udp) != 0 ||
                       run_iptables(4, root_tcp) != 0) {
                dns_ok = false;
            }
        }
        for (size_t i = 0; i < g_access_range_count; i++) {
            char range[64];
            snprintf(range, sizeof(range), "%llu-%llu",
                     g_access_ranges[i].start, g_access_ranges[i].end);
            const char *udp[] = {"-A", REDIR_CHAIN, "-p", "udp",
                                 "--dport", "53", "-m", "owner",
                                 "--uid-owner", range, "-j", "DNAT",
                                 "--to-destination", dns, NULL};
            const char *tcp[] = {"-A", REDIR_CHAIN, "-p", "tcp",
                                 "--dport", "53", "-m", "owner",
                                 "--uid-owner", range, "-j", "DNAT",
                                 "--to-destination", dns, NULL};
            /* DNS hijack is a connectivity nicety, not a reason to leave the
             * device with a half-installed TCP redirect. Report it loudly. */
            if (nat_batched) {
                batch_add(&nat_batch, udp);
                batch_add(&nat_batch, tcp);
            } else if (run_iptables(4, udp) != 0 ||
                       run_iptables(4, tcp) != 0) {
                dns_ok = false;
            }
        }
        if (!dns_ok) {
            log_msg("cannot install all DNS redirect rules");
        }
        /*
         * With no captured UIDs there is nothing to hijack. A non-empty
         * selection and a usable listener are both required before TPROXY
         * may return :53 to the physical network.
         */
        dns_installed =
            dns_ok && (g_access_range_count > 0 || capture_root_dns);
    } else {
        log_msg("DNS listen address unusable, DNS is not redirected: %s",
                dns_listen == NULL ? "(null)" : dns_listen);
    }

    /*
     * The DNS DNATs above must stay ahead of these RETURNs. Android's
     * resolver normally points at the router, which is a LAN destination:
     * if the RETURN ran first, :53 would go straight to the LAN and the
     * core's fake-IP/DNS rules would never see it. TCP REDIRECT is queued
     * after the RETURNs, so LAN data still bypasses the proxy.
     */
    add_lan_returns(4, "nat", REDIR_CHAIN, NULL,
                    nat_batched ? &nat_batch : NULL);

    if (g_access_range_count == 0) {
        log_msg("access control: no UIDs for TCP redirect");
    } else {
        for (size_t i = 0; i < g_access_range_count; i++) {
            char range[64];
            snprintf(range, sizeof(range), "%llu-%llu",
                     g_access_ranges[i].start, g_access_ranges[i].end);
            const char *tcp_redirect[] = {"-A", REDIR_CHAIN,
                                          "-p", "tcp", "-m", "owner",
                                          "--uid-owner", range, "-j",
                                          "REDIRECT", "--to-ports", port,
                                          NULL};
            if (nat_batched) {
                batch_add(&nat_batch, tcp_redirect);
            } else if (run_iptables(4, tcp_redirect) != 0) {
                log_msg("cannot install TCP redirect rule for %s", range);
                ok = false;
            }
        }
    }
    if (nat_batched && run_iptables_batch(&nat_batch, 4, "nat") != 0) {
        log_msg("cannot install REDIRECT rules");
        ok = false;
        dns_installed = false;
    }
    /*
     * Exit codes are not proof. Some iptables builds accept a DNAT rule and
     * report success while the rule never reaches the kernel; the TCP
     * verification at the end of this function exists for the same reason.
     * Verify every captured range in one chain listing: a first-range probe
     * would miss a later range dropped by the per-rule fallback. Only then
     * may dns_installed stay true; otherwise the filter-chain reject below
     * (or the TPROXY fallback) keeps :53 out of the physical network.
     */
    if (dns_installed && !dns_dnat_ranges_present(4, REDIR_CHAIN, dns)) {
        log_msg("DNS DNAT rule verification failed; :53 is not redirected");
        dns_installed = false;
    }
    g_redir_dns_installed = dns_installed;

    /* UDP 443 (QUIC) and the IPv6 fallback guard belong to pure REDIRECT.
     * The hybrid/TPROXY backends proxy UDP 443 through TPROXY, so a QUIC
     * reject here would break them; their IPv6 TCP reset comes from the
     * TPROXY helper instead. */
    if (quic_guard) {
        /* Reject UDP 443 (QUIC) so clients fall back to TCP instead of leaking
         * outside the tunnel. */
        bool quic_ok = true;
        const char *qcreate[] = {"-t", "filter", "-N", QUIC_CHAIN, NULL};
        run_iptables(4, qcreate);
        const char *qflush[] = {"-t", "filter", "-F", QUIC_CHAIN, NULL};
        run_iptables(4, qflush);
        if (!ensure_hook(4, "filter", QUIC_CHAIN)) {
            log_msg("QUIC reject chain unavailable; UDP 443 may leak");
            quic_ok = false;
        }

        const char *quic_app[] = {"-t", "filter", "-A", QUIC_CHAIN, "-m", "owner",
                                  "--uid-owner", uid, "-j", "RETURN", NULL};
        const char *quic_root[] = {"-t", "filter", "-A", QUIC_CHAIN, "-m",
                                   "owner", "--uid-owner", "0", "-j", "RETURN",
                                   NULL};
        if (run_iptables(4, quic_app) != 0 ||
            run_iptables(4, quic_root) != 0) {
            quic_ok = false;
        }
        /*
         * Pure REDIRECT has no UDP proxy. If the core DNS listener was not
         * usable, the nat :53 DNAT above is absent and captured apps' UDP
         * DNS would leave the device in plaintext. Reject it so resolvers
         * retry over TCP, which the REDIRECT chain still proxies. If this
         * guard cannot be verified, fail the start instead: the supervisor
         * then falls back to TUN2SOCKS, which proxies DNS through the tunnel.
         *
         * Reject per-UID DNS ahead of the LAN RETURNs: Android resolves
         * through the router (a LAN address), and a RETURN installed first
         * would let the query escape unproxied. LAN UDP/443 must stay direct,
         * so the QUIC REJECT rules are still queued after the RETURNs.
         */
        bool dns_reject = !dns_installed && g_access_range_count > 0;
        if (dns_reject) {
            struct batch_file dns_batch;
            bool dns_batched = batch_open(&dns_batch, "iptables-quic-dns");
            if (dns_batched) {
                fprintf(dns_batch.file, "*filter\n");
            }
            for (size_t i = 0; i < g_access_range_count; i++) {
                char range[64];
                snprintf(range, sizeof(range), "%llu-%llu",
                         g_access_ranges[i].start, g_access_ranges[i].end);
                const char *dns_reject_rule[] = {
                    "-A", QUIC_CHAIN, "-p", "udp", "--dport", "53", "-m",
                    "owner", "--uid-owner", range, "-j", "REJECT", NULL};
                if (dns_batched) {
                    batch_add(&dns_batch, dns_reject_rule);
                } else if (run_iptables(4, dns_reject_rule) != 0) {
                    quic_ok = false;
                }
            }
            if (dns_batched &&
                run_iptables_batch(&dns_batch, 4, "filter") != 0) {
                quic_ok = false;
            }
        }
        add_lan_returns(4, "filter", QUIC_CHAIN, NULL, NULL);
        struct batch_file quic_batch;
        bool quic_batched = batch_open(&quic_batch, "iptables-quic");
        if (quic_batched) {
            fprintf(quic_batch.file, "*filter\n");
        }
        for (size_t i = 0; i < g_access_range_count; i++) {
            char range[64];
            snprintf(range, sizeof(range), "%llu-%llu",
                     g_access_ranges[i].start, g_access_ranges[i].end);
            const char *quic_reject[] = {"-A", QUIC_CHAIN,
                                         "-p", "udp", "--dport", "443", "-m",
                                         "owner", "--uid-owner", range, "-j",
                                         "REJECT", NULL};
            if (quic_batched) {
                batch_add(&quic_batch, quic_reject);
            } else if (run_iptables(4, quic_reject) != 0) {
                quic_ok = false;
            }
        }
        if (quic_batched &&
            run_iptables_batch(&quic_batch, 4, "filter") != 0) {
            quic_ok = false;
        }

        /* The REDIRECT counters only cover the nat chain. Verify the filter
         * chain hook and every captured range's REJECT rules: a missing rule
         * means browser QUIC silently bypasses the proxy, which looks exactly
         * like "connections are missing" in the UI. */
        const char *check_quic_hook[] = {"-t", "filter", "-C", "OUTPUT", "-j",
                                         QUIC_CHAIN, NULL};
        if (run_iptables(4, check_quic_hook) != 0) {
            quic_ok = false;
        }
        unsigned need = REJECT_RULE_UDP443;
        if (dns_reject) {
            need |= REJECT_RULE_UDP53;
        }
        if (g_access_range_count > 0 &&
            !reject_ranges_present(4, "filter", QUIC_CHAIN, need)) {
            quic_ok = false;
        }
        if (quic_ok) {
            log_msg("quic rules installed: udp/443 -> REJECT");
        } else {
            log_msg("QUIC reject rule verification failed; UDP 443 may leak");
        }
        if (dns_reject) {
            if (quic_ok) {
                log_msg("DNS DNAT unavailable; udp/53 -> REJECT (TCP DNS via "
                        "the REDIRECT listener)");
            } else {
                log_msg("DNS reject guard incomplete; refusing to leak UDP/53");
                ok = false;
            }
        }
        /*
         * Pure REDIRECT has no UDP proxy. A missing or unverifiable UDP/443
         * reject means browser QUIC leaves the device directly: the page
         * loads outside the tunnel and never appears in the connections
         * page. Refuse to start instead; the supervisor then falls back to
         * TUN2SOCKS, which proxies UDP.
         */
        if (!quic_ok && g_access_range_count > 0) {
            log_msg("UDP reject guard incomplete; refusing to start REDIRECT");
            ok = false;
        }

        /* IPv4-only rules leave IPv6 untouched; browsers then choose IPv6 and
         * bypass the proxy. The guard is best-effort on IPv4-only networks,
         * where no global IPv6 address exists. If this host does have one, a
         * missing guard would leak captured app traffic: abort and let the
         * supervisor fall back to TUN2SOCKS, which carries IPv6. */
        if (!install_redir_ipv6_guard(uid)) {
            if (g_access_range_count > 0 && host_has_ipv6()) {
                log_msg("IPv6 guard incomplete; refusing to start REDIRECT "
                        "while IPv6 is present");
                ok = false;
            } else if (g_access_range_count > 0) {
                log_msg("IPv6 guard unavailable; no global IPv6 address");
            } else {
                log_msg("IPv6 guard unavailable (no captured UIDs)");
            }
        }
    }

    /* Trust the kernel, not the command exit codes: some iptables builds
     * report success while the rule is absent. */
    const char *check_hook[] = {"-t", "nat", "-C", "OUTPUT", "-j",
                                REDIR_CHAIN, NULL};
    const char *check_app[] = {"-t", "nat", "-C", REDIR_CHAIN, "-m", "owner",
                               "--uid-owner", uid, "-j", "RETURN", NULL};
    bool verify_ok = run_iptables(4, check_hook) == 0 &&
                     run_iptables(4, check_app) == 0;
    if (g_access_range_count > 0) {
        verify_ok = verify_ok &&
                    tcp_redirect_ranges_present(4, "nat", REDIR_CHAIN, port);
    }
    if (!verify_ok) {
        log_msg("REDIRECT rule verification failed");
        ok = false;
    }

    if (ok) {
        log_msg("redir rules installed: tcp->127.0.0.1:%s dns=%s", port,
                dns[0] != '\0' ? dns : "off");
    }
    return ok;
}

static void write_ready_file(const char *name) {
    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/%s", g_work, name);
    FILE *ready = fopen(path, "w");
    if (ready) {
        fclose(ready);
    }
}

static void write_owner_pid_file(const char *name) {
    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/%s", g_work, name);
    FILE *file = fopen(path, "w");
    if (file) {
        fprintf(file, "%d\n", (int) getpid());
        fclose(file);
        snprintf(g_pid_path, sizeof(g_pid_path), "%s", path);
        g_pid_written = true;
    }
}

static bool mkdir_p(const char *path) {
    char copy[PATH_MAX];
    snprintf(copy, sizeof(copy), "%s", path);
    size_t length = strlen(copy);
    while (length > 1 && copy[length - 1] == '/') {
        copy[--length] = '\0';
    }
    for (char *p = copy + 1; *p != '\0'; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(copy, 0755) != 0 && errno != EEXIST) {
                return false;
            }
            *p = '/';
        }
    }
    if (mkdir(copy, 0755) != 0 && errno != EEXIST) {
        return false;
    }
    return true;
}

static bool is_bpf_mount(const char *path) {
    FILE *file = fopen("/proc/mounts", "r");
    if (file == NULL) {
        return false;
    }
    char device[128];
    char mountpoint[PATH_MAX];
    char type[64];
    bool found = false;
    while (fscanf(file, " %127s %4095s %63s %*[^\n]", device, mountpoint,
                  type) == 3) {
        if (strcmp(type, "bpf") == 0 && strcmp(mountpoint, path) == 0) {
            found = true;
            break;
        }
    }
    fclose(file);
    return found;
}

/*
 * BPF object pinning needs a bpffs, not a tmpfs. Prefer the system mount; if
 * it is missing or read-only, mount a private bpffs under the app work dir.
 */
static bool ensure_bpf_dir(char *out, size_t out_size) {
    if (is_bpf_mount("/sys/fs/bpf")) {
        snprintf(out, out_size, "/sys/fs/bpf/bettbox-bpf2socks");
        if (mkdir_p(out)) {
            return true;
        }
        log_msg("cannot create %s, falling back to work dir", out);
    }
    snprintf(out, out_size, "%s/bpf2socks", g_work);
    if (!mkdir_p(out)) {
        log_msg("cannot create %s", out);
        return false;
    }
    if (is_bpf_mount(out)) {
        return true;
    }
    const char *args[] = {"-t", "bpf", "bpf", out, NULL};
    int code = runv("/system/bin/mount", args);
    if (code != 0) {
        code = runv("mount", args);
    }
    if (code == 0 && is_bpf_mount(out)) {
        log_msg("mounted bpffs at %s", out);
        return true;
    }
    log_msg("cannot mount bpffs at %s", out);
    return false;
}

static void write_tproxy_config(const char *path, long mixed_port, long port,
                                const char *uid_token) {
    char log_path[PATH_MAX];
    snprintf(log_path, sizeof(log_path), "%s/hev-tproxy.log", g_work);
    FILE *file = fopen(path, "w");
    if (file == NULL) {
        return;
    }
    fprintf(file,
            "main:\n"
            "  workers: 1\n"
            "\n"
            "socks5:\n"
            "  port: %ld\n"
            "  address: 127.0.0.1\n"
            "  udp: 'udp'\n",
            mixed_port);
    if (uid_token != NULL && uid_token[0] != '\0') {
        fprintf(file, "  uid-token-file: '%s/socks-uid-token'\n", g_work);
    }
    fprintf(file,
            "\n"
            "tcp:\n"
            "  port: %ld\n"
            "  address: '::'\n"
            "\n"
            "udp:\n"
            "  port: %ld\n"
            "  address: '::'\n"
            "\n"
            "misc:\n"
            "  log-file: '%s'\n"
            "  log-level: info\n",
            port, port, log_path);
    fclose(file);
}

static bool read_random_bytes(unsigned char *out, size_t len) {
    int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return false;
    }
    size_t got = 0;
    while (got < len) {
        ssize_t n = read(fd, out + got, len - got);
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n <= 0) {
            break;
        }
        got += (size_t)n;
    }
    close(fd);
    return got == len;
}

/*
 * A fresh token on every bpf2socks start. The bridge puts it into the SOCKS5
 * username as "uid:<n>:<token>"; the core only honours the UID when the token
 * matches this file, so another local app cannot spoof per-app attribution.
 * The work directory is app-private; the file itself must stay readable by
 * the app process (root creates it).
 */
static bool write_uid_token(const char *work, char *out, size_t out_size) {
    static const char hex[] = "0123456789abcdef";
    unsigned char raw[16];
    if (out_size < sizeof(raw) * 2 + 1 ||
        !read_random_bytes(raw, sizeof(raw))) {
        return false;
    }
    for (size_t i = 0; i < sizeof(raw); i++) {
        out[i * 2] = hex[raw[i] >> 4];
        out[i * 2 + 1] = hex[raw[i] & 0x0f];
    }
    out[sizeof(raw) * 2] = '\0';

    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/socks-uid-token", work);
    FILE *file = fopen(path, "w");
    if (file == NULL) {
        return false;
    }
    bool ok = fprintf(file, "%s\n", out) > 0;
    if (ok) {
        ok = fflush(file) == 0;
    }
    if (ok) {
        ok = fchmod(fileno(file), 0644) == 0;
    }
    if (fclose(file) != 0) {
        ok = false;
    }
    return ok;
}

/*
 * bpf2socks applies its UID policy in the cgroup hooks:
 *   mode 0 = blacklist (policy.uids bypass), 1 = whitelist, 2 = global.
 * The App UID is always in bypassUids so the core's own dials never loop
 * back through the hooks. An enable flag with an empty list (allow mode with
 * nothing selected) writes mode=1 and an empty uids array, which makes the
 * hooks proxy nothing; the old unconditional mode=2 would capture every app.
 */
static void write_bpf_policy(FILE *file, const char *uid) {
    unsigned long long app_uid = strtoull(uid, NULL, 10);
    size_t limit = g_access_uid_count;
    /*
     * The runtime sizes its UID map from uid_count + bypass_uid_count; keep
     * one slot for the App UID. 8192 is the helper's own guard, the kernel
     * rejects anything larger anyway.
     */
    if (limit >= MAX_ACCESS_UIDS) {
        limit = MAX_ACCESS_UIDS - 1;
    }
    fprintf(file, "  \"policy\": {\n    \"mode\": %d,\n    \"uids\": [",
            g_access_mode);
    bool first = true;
    for (size_t i = 0; i < limit; i++) {
        if (g_access_uids[i] == app_uid) {
            continue;
        }
        fprintf(file, "%s%llu", first ? "" : ", ", g_access_uids[i]);
        first = false;
    }
    fprintf(file, "],\n    \"bypassUids\": [%llu]\n  }\n}\n", app_uid);
}

static void write_cidr_list(FILE *file, const char *name,
                            const char *const *cidrs, size_t count) {
    fprintf(file, "  \"%s\": [", name);
    for (size_t i = 0; i < count; i++) {
        fprintf(file, "%s\"%s\"", i == 0 ? "" : ", ", cidrs[i]);
    }
    fprintf(file, "],\n");
}

static void write_bpf_config(const char *path, long mixed_port,
                             long bridge_port, const char *bpf_dir,
                             const char *uid, const char *uid_token,
                             bool ipv6) {
    load_access_config(uid);
    FILE *file = fopen(path, "w");
    if (file == NULL) {
        return;
    }
    fprintf(file,
            "{\n"
            "  \"version\": 1,\n"
            "  \"socksHost\": \"127.0.0.1\",\n"
            "  \"socksPort\": %ld,\n"
            "  \"bridgeListenAddress\": \"0.0.0.0\",\n"
            "  \"bridgePort\": %ld,\n"
            "  \"pinnedObjectDir\": \"%s\",\n"
            "  \"cgroupPath\": \"/sys/fs/cgroup\",\n"
            "  \"enableIpv6\": %s,\n"
            "  \"enableDnsHijack\": false,\n"
            "  \"socksUidAuth\": true,\n"
            "  \"socksUidToken\": \"%s\",\n"
            "  \"debugStats\": true,\n"
            "  \"workerCount\": 2,\n",
            mixed_port, bridge_port, bpf_dir,
            ipv6 ? "true" : "false", uid_token);
    write_cidr_list(file, "bypassPrivateCidrsV4",
                    g_lan_v4_dst, LAN_V4_COUNT);
    write_cidr_list(file, "bypassPrivateCidrsV6",
                    g_lan_v6_dst, LAN_V6_COUNT);
    write_bpf_policy(file, uid);
    fclose(file);
}

/*
 * Install the IPv6 DNS DNAT chain when the core exposes a relay.
 *
 * Returns whether the DNAT is really in place. Android kernels commonly lack
 * the ip6tables nat table, and a TPROXY mangle chain that returns :53 before
 * the mark rules would then let every IPv6 DNS query leave the device
 * unproxied. The caller uses the result to keep those queries inside its
 * capture path instead.
 */
static bool install_dns6_chain(const char *uid, const char *dns_listen,
                               const char *dns6_listen) {
    /*
     * Kotlin passes the core's IPv6 relay as the second value. When the core
     * only reports a dual-stack wildcard ("[::]:15353"), reuse it for the
     * IPv6 chain too: family-aware normalization maps it to [::1]:15353. A
     * v4-only listener fails to parse as IPv6 and is skipped.
     */
    const char *v6 = dns6_listen;
    if (v6 == NULL || v6[0] == '\0') {
        v6 = dns_listen;
    }
    if (v6 == NULL || v6[0] == '\0') {
        return false;
    }
    char dest[128];
    if (!dns_destination(6, v6, dest, sizeof(dest))) {
        if (dns6_listen != NULL && dns6_listen[0] != '\0') {
            log_msg("cannot use IPv6 DNS listen address: %s", dns6_listen);
        }
        return false;
    }
    if (!install_dns_chain(6, uid, v6)) {
        /*
         * All-or-nothing: a partially installed DNAT would send some ranges
         * to the core relay and leave the others to the TPROXY fallback for
         * the same chain.
         */
        const char *flush[] = {"-t", "nat", "-F", CHAIN_NAME, NULL};
        run_iptables(6, flush);
        return false;
    }
    return true;
}

/*
 * TPROXY owns the IPv4 DNS chain; hybrid already installed one in the
 * REDIRECT chain. IPv6 DNS is always installed here: IPv6 has no REDIRECT
 * path, and the core exposes a loopback relay for exactly this DNAT.
 *
 * [dns4_hijack]/[dns6_hijack] report whether the matching DNAT is really
 * active, so the caller can keep UDP/53 in its own capture path when the
 * chain could not be installed.
 */
static bool install_backend_dns(const char *uid, const char *dns_listen,
                                const char *dns6_listen, bool dns_chain,
                                bool *dns4_hijack, bool *dns6_hijack) {
    bool ok = true;
    bool v4_ok = false;
    if (dns4_hijack != NULL) {
        *dns4_hijack = false;
    }
    if (dns6_hijack != NULL) {
        *dns6_hijack = false;
    }
    if (dns_chain) {
        if (dns_listen != NULL && dns_listen[0] != '\0') {
            if (!install_dns_chain(4, uid, dns_listen)) {
                ok = false;
            } else {
                v4_ok = true;
            }
            /*
             * Pure TPROXY also ran install_redir_rules() for its TCP half,
             * which installs the same :53 DNAT in the REDIRECT chain. Either
             * chain is enough to keep IPv4 DNS out of the physical path.
             */
            v4_ok = v4_ok || g_redir_dns_installed;
        } else {
            log_msg("DNS listen address unusable, DNS is not redirected");
            ok = false;
        }
    } else {
        log_msg("DNS left to the REDIRECT chain");
        /*
         * The caller ran install_redir_rules() first. Only trust its DNS
         * DNAT when that call actually installed the per-UID rules.
         */
        v4_ok = g_redir_dns_installed;
    }
    if (dns4_hijack != NULL) {
        *dns4_hijack = v4_ok;
    }

    bool v6_ok = install_dns6_chain(uid, dns_listen, dns6_listen);
    if (dns6_hijack != NULL) {
        *dns6_hijack = v6_ok;
    }
    if (!v6_ok && dns6_listen != NULL && dns6_listen[0] != '\0') {
        ok = false;
    }
    return ok;
}

/*
 * Local output packets cannot be handed to a TPROXY listener from OUTPUT:
 * xt_TPROXY is only valid in mangle PREROUTING. The OUTPUT chain marks the
 * selected UIDs and policy-routes those packets to the loopback table; when
 * the packet re-enters PREROUTING on lo this chain must match the mark and
 * apply the TPROXY target, which assigns the transparent listener socket.
 * Without it hev starts and policy routing sends marked traffic to lo, but
 * no socket owns the foreign destination, so every proxied connection is
 * black-holed (root.40 on-device report: "tproxy 完全没有网").
 */
/*
 * Verify the PREROUTING TPROXY target for both protocols from one chain
 * listing. The old probes checked only IPv4 TCP and IPv6 UDP: a silently
 * dropped IPv4 UDP rule black-holed every proxied UDP flow (including the
 * fallback DNS MARK path) while the backend still reported ready, and the
 * missing IPv6 TCP rule was invisible too.
 */
static bool tproxy_pre_rules_present(int family, const char *port,
                                     const char *mark) {
    enum {
        PRE_TCP = 1u << 0,
        PRE_UDP = 1u << 1,
        PRE_ALL = PRE_TCP | PRE_UDP,
    };
    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/tproxy-pre.%d", g_work, (int) getpid());
    int fd = open(path, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) {
        log_msg("cannot create TPROXY target probe file: %s",
                strerror(errno));
        return false;
    }
    const char *argv[10];
    int n = 0;
    argv[n++] = iptables_path(family);
    argv[n++] = "-w";
    argv[n++] = "2";
    argv[n++] = "-t";
    argv[n++] = "mangle";
    argv[n++] = "-S";
    argv[n++] = TPROXY_PRE_CHAIN;
    argv[n] = NULL;
    int code = runv_to(fd, argv[0], argv);
    close(fd);
    if (code != 0) {
        log_msg("cannot list TPROXY target chain (family=%d)", family);
        unlink(path);
        return false;
    }
    unsigned seen = 0;
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        log_msg("cannot read TPROXY target listing (family=%d)", family);
        unlink(path);
        return false;
    }
    char line[1024];
    while (fgets(line, sizeof(line), file) != NULL) {
        if (!rule_arg_matches(line, "-m", "mark") ||
            !rule_arg_matches(line, "--mark", mark) ||
            !rule_arg_matches(line, "-j", "TPROXY") ||
            !rule_arg_matches(line, "--on-port", port) ||
            !rule_arg_matches(line, "--tproxy-mark", mark)) {
            continue;
        }
        if (strstr(line, " -p tcp ") != NULL) {
            seen |= PRE_TCP;
        } else if (strstr(line, " -p udp ") != NULL) {
            seen |= PRE_UDP;
        }
    }
    fclose(file);
    unlink(path);
    if ((PRE_ALL & ~seen) != 0) {
        log_msg("TPROXY target verification failed "
                "(family=%d missing=0x%x)", family, PRE_ALL & ~seen);
        return false;
    }
    return true;
}

static bool install_tproxy_pre_rules(int family, const char *port) {
    const char *create[] = {"-t", "mangle", "-N", TPROXY_PRE_CHAIN, NULL};
    run_iptables(family, create);
    const char *flush[] = {"-t", "mangle", "-F", TPROXY_PRE_CHAIN, NULL};
    run_iptables(family, flush);
    if (!ensure_pre_hook(family, "mangle", "PREROUTING", TPROXY_PRE_CHAIN)) {
        return false;
    }

    char mark[64];
    snprintf(mark, sizeof(mark), "%s/%s", TPROXY_MARK, TPROXY_MARK_MASK);
    const char *tcp[] = {"-t", "mangle", "-A", TPROXY_PRE_CHAIN, "-p", "tcp",
                         "-m", "mark", "--mark", mark, "-j", "TPROXY",
                         "--on-port", port, "--tproxy-mark", mark, NULL};
    const char *udp[] = {"-t", "mangle", "-A", TPROXY_PRE_CHAIN, "-p", "udp",
                         "-m", "mark", "--mark", mark, "-j", "TPROXY",
                         "--on-port", port, "--tproxy-mark", mark, NULL};
    if (run_iptables(family, tcp) != 0 ||
        run_iptables(family, udp) != 0) {
        log_msg("cannot install the TPROXY target for family %d", family);
        return false;
    }
    if (!tproxy_pre_rules_present(family, port, mark)) {
        return false;
    }
    return true;
}

/*
 * When the nat DNS DNAT is unavailable, UDP/53 must stay inside TPROXY so
 * hev proxies it instead of leaking to the physical network. The LAN RETURN
 * rules would otherwise return a query aimed at the router (a LAN address)
 * before it reaches the general per-UID MARK rules. Mark selected UIDs' :53
 * ahead of the LAN bypass, mirroring the rule order used when the DNAT is
 * present. TCP/53 is handled by the DNAT or the IPv6 TCP guard instead.
 */
static bool install_dns_fallback_marks(int family, const char *chain) {
    if (g_access_range_count == 0) {
        return true;
    }
    bool ok = true;
    struct batch_file batch;
    bool batched = batch_open(&batch, family == 6 ? "iptables-tproxy6-dns"
                                                  : "iptables-tproxy4-dns");
    if (batched) {
        fprintf(batch.file, "*mangle\n");
    }
    for (size_t i = 0; i < g_access_range_count; i++) {
        char range[64];
        snprintf(range, sizeof(range), "%llu-%llu",
                 g_access_ranges[i].start, g_access_ranges[i].end);
        const char *rule[] = {"-A", chain, "-p", "udp", "--dport", "53", "-m",
                              "owner", "--uid-owner", range, "-j", "MARK",
                              "--set-mark", TPROXY_MARK, NULL};
        if (batched) {
            batch_add(&batch, rule);
        } else if (run_iptables(family, rule) != 0) {
            ok = false;
        }
    }
    if (batched && run_iptables_batch(&batch, family, "mangle") != 0) {
        ok = false;
    }
    /*
     * Exit codes are not proof: some iptables builds accept a MARK rule and
     * report success while it never reaches the kernel. Without the fallback
     * mark, :53 to the router would hit the LAN RETURN installed next and
     * leave in plaintext. Probe the kernel for every captured range: the
     * per-rule fallback applies the marks one at a time, so a later range
     * accepted with exit 0 and silently dropped must not pass.
     */
    if (ok) {
        ok = mark_ranges_present(family, chain, true);
    }
    return ok;
}

static bool install_tproxy_rules(const char *uid, const char *port,
                                 const char *dns_listen,
                                 const char *dns6_listen, bool dns_chain) {
    bool ok = true;
    load_access_config(uid);

    /*
     * Resolve the DNS paths before the mangle chains are built. UDP/53 may
     * only be returned to the physical network when the matching nat DNAT
     * is really installed; otherwise the query would leave the device
     * unproxied. This applies to IPv4 (REDIRECT/BETTBOX_DNS chain) and IPv6
     * (kernels commonly lack the ip6tables nat table) alike.
     */
    bool dns4_hijack = false;
    bool dns6_hijack = false;
    install_backend_dns(uid, dns_listen, dns6_listen, dns_chain,
                        &dns4_hijack, &dns6_hijack);
    if (!dns4_hijack) {
        log_msg("IPv4 DNS DNAT unavailable; UDP/53 stays in TPROXY");
    }
    if (!dns6_hijack) {
        log_msg("IPv6 DNS DNAT unavailable; UDP/53 stays in TPROXY");
    }

    const char *create[] = {"-t", "mangle", "-N", TPROXY_CHAIN, NULL};
    run_iptables(4, create);
    const char *flush[] = {"-t", "mangle", "-F", TPROXY_CHAIN, NULL};
    run_iptables(4, flush);
    if (!ensure_hook(4, "mangle", TPROXY_CHAIN)) {
        ok = false;
    }

    const char *app_return[] = {"-t", "mangle", "-A", TPROXY_CHAIN, "-m",
                                "owner", "--uid-owner", uid, "-j", "RETURN",
                                NULL};
    const char *root_return[] = {"-t", "mangle", "-A", TPROXY_CHAIN, "-m",
                                 "owner", "--uid-owner", "0", "-j", "RETURN",
                                 NULL};
    if (run_iptables(4, app_return) != 0 ||
        run_iptables(4, root_return) != 0) {
        log_msg("cannot exempt app uid %s/root from TPROXY", uid);
        ok = false;
    }

    /* When the nat DNAT is active it owns IPv4 DNS; return :53 here so the
     * query is not also marked for the transparent listener. Without the
     * DNAT the query would leave the device directly, so mark it ahead of
     * the LAN RETURNs: the router is a LAN destination, and TPROXY must
     * proxy the query like any other UDP flow instead of leaking it. */
    if (dns4_hijack) {
        const char *dns_udp[] = {"-t", "mangle", "-A", TPROXY_CHAIN, "-p",
                                 "udp", "--dport", "53", "-j", "RETURN", NULL};
        const char *dns_tcp[] = {"-t", "mangle", "-A", TPROXY_CHAIN, "-p",
                                 "tcp", "--dport", "53", "-j", "RETURN", NULL};
        run_iptables(4, dns_udp);
        run_iptables(4, dns_tcp);
    } else if (!install_dns_fallback_marks(4, TPROXY_CHAIN)) {
        log_msg("cannot mark IPv4 fallback DNS ahead of the LAN bypass");
        ok = false;
    }
    add_lan_returns(4, "mangle", TPROXY_CHAIN, NULL, NULL);

    /*
     * Only the UIDs selected by access control are marked. A global mark
     * would pull every process into the transparent listener regardless of
     * the access list, and the kernel has no per-rule owner match on the
     * TPROXY lookup itself. IPv4 TCP is not marked: a local TCP connect()
     * resolves its route before mangle OUTPUT can mark it, so it can never
     * reach a transparent listener. TCP uses REDIRECT instead; only UDP is
     * handed to the transparent listener.
     */
    if (g_access_range_count == 0) {
        log_msg("access control: no UIDs for IPv4 TPROXY");
    }
    struct batch_file v4_batch;
    bool v4_batched = batch_open(&v4_batch, "iptables-tproxy4");
    if (v4_batched) {
        fprintf(v4_batch.file, "*mangle\n");
    }
    for (size_t i = 0; i < g_access_range_count; i++) {
        char range[64];
        snprintf(range, sizeof(range), "%llu-%llu", g_access_ranges[i].start,
                 g_access_ranges[i].end);
        const char *udp_mark[] = {"-A", TPROXY_CHAIN, "-p",
                                  "udp", "-m", "owner", "--uid-owner", range,
                                  "-j", "MARK", "--set-mark", TPROXY_MARK,
                                  NULL};
        if (v4_batched) {
            batch_add(&v4_batch, udp_mark);
        } else if (run_iptables(4, udp_mark) != 0) {
            ok = false;
        }
    }
    if (v4_batched &&
        run_iptables_batch(&v4_batch, 4, "mangle") != 0) {
        ok = false;
    }

    /* IPv6 must be captured too; otherwise it repeats the REDIRECT IPv6
     * bypass. Only UDP is marked: IPv6 TCP cannot reach a transparent
     * listener either and is reset by the guard below, so dual-stack clients
     * retry over IPv4. DNS is returned here so it stays out of TPROXY; the
     * nat chain DNATs it to the core's [::1] relay instead. */
    const char *create6[] = {"-t", "mangle", "-N", TPROXY_CHAIN, NULL};
    run_iptables(6, create6);
    const char *flush6[] = {"-t", "mangle", "-F", TPROXY_CHAIN, NULL};
    run_iptables(6, flush6);
    if (!ensure_hook(6, "mangle", TPROXY_CHAIN)) {
        ok = false;
    }
    const char *app_return6[] = {"-t", "mangle", "-A", TPROXY_CHAIN, "-m",
                                 "owner", "--uid-owner", uid, "-j", "RETURN",
                                 NULL};
    const char *root_return6[] = {"-t", "mangle", "-A", TPROXY_CHAIN, "-m",
                                  "owner", "--uid-owner", "0", "-j", "RETURN",
                                  NULL};
    if (run_iptables(6, app_return6) != 0 ||
        run_iptables(6, root_return6) != 0) {
        log_msg("cannot exempt app uid %s/root from IPv6 TPROXY", uid);
        ok = false;
    }
    /* When the nat DNAT is active it owns IPv6 DNS; return :53 here so the
     * query is not also marked and handed to the transparent listener. When
     * it is not (no ip6tables nat), mark :53 ahead of the LAN RETURNs: hev
     * then proxies the query like any other UDP flow instead of letting a
     * query to the router (a LAN destination) leave directly. The v6 TCP
     * guard below rejects TCP/53 for captured UIDs ahead of the LAN RETURNs
     * when this DNAT is unavailable. */
    if (dns6_hijack) {
        const char *dns_udp6[] = {"-t", "mangle", "-A", TPROXY_CHAIN, "-p",
                                  "udp", "--dport", "53", "-j", "RETURN",
                                  NULL};
        const char *dns_tcp6[] = {"-t", "mangle", "-A", TPROXY_CHAIN, "-p",
                                  "tcp", "--dport", "53", "-j", "RETURN",
                                  NULL};
        run_iptables(6, dns_udp6);
        run_iptables(6, dns_tcp6);
    } else if (!install_dns_fallback_marks(6, TPROXY_CHAIN)) {
        log_msg("cannot mark IPv6 fallback DNS ahead of the LAN bypass");
        ok = false;
    }
    add_lan_returns(6, "mangle", TPROXY_CHAIN, NULL, NULL);
    if (g_access_range_count == 0) {
        log_msg("access control: no UIDs for IPv6 TPROXY");
    }
    struct batch_file v6_batch;
    bool v6_batched = batch_open(&v6_batch, "iptables-tproxy6");
    if (v6_batched) {
        fprintf(v6_batch.file, "*mangle\n");
    }
    for (size_t i = 0; i < g_access_range_count; i++) {
        char range[64];
        snprintf(range, sizeof(range), "%llu-%llu", g_access_ranges[i].start,
                 g_access_ranges[i].end);
        const char *udp_mark6[] = {"-A", TPROXY_CHAIN, "-p",
                                   "udp", "-m", "owner", "--uid-owner", range,
                                   "-j", "MARK", "--set-mark", TPROXY_MARK,
                                   NULL};
        if (v6_batched) {
            batch_add(&v6_batch, udp_mark6);
        } else if (run_iptables(6, udp_mark6) != 0) {
            ok = false;
        }
    }
    if (v6_batched &&
        run_iptables_batch(&v6_batch, 6, "mangle") != 0) {
        ok = false;
    }

    /* Marked local packets are routed to the loopback table, where the
     * transparent listener can pick them up with their original destination. */
    char mark[64];
    snprintf(mark, sizeof(mark), "%s/%s", TPROXY_MARK, TPROXY_MARK_MASK);
    const char *rule4[] = {"rule", "add", "pref", PREF_TPROXY4, "fwmark", mark,
                           "lookup", TPROXY_TABLE, NULL};
    const char *route4[] = {"route", "add", "local", "default", "dev", "lo",
                            "table", TPROXY_TABLE, NULL};
    if (run_ip(4, rule4) != 0 || run_ip(4, route4) != 0) {
        log_msg("cannot install IPv4 TPROXY policy routing");
        ok = false;
    } else if (!tproxy_policy_routing_present(4, PREF_TPROXY4, mark)) {
        ok = false;
    }
    const char *rule6[] = {"rule", "add", "pref", PREF_TPROXY6, "fwmark", mark,
                           "lookup", TPROXY_TABLE, NULL};
    const char *route6[] = {"route", "add", "local", "default", "dev", "lo",
                            "table", TPROXY_TABLE, NULL};
    if (run_ip(6, rule6) != 0 || run_ip(6, route6) != 0) {
        log_msg("cannot install IPv6 TPROXY policy routing");
        ok = false;
    } else if (!tproxy_policy_routing_present(6, PREF_TPROXY6, mark)) {
        ok = false;
    }

    /* Marked local packets are rerouted to lo above; only a PREROUTING
     * TPROXY rule can assign them to the hev listener. */
    if (!install_tproxy_pre_rules(4, port) ||
        !install_tproxy_pre_rules(6, port)) {
        ok = false;
    }

    /* Hybrid and TPROXY install IPv4 DNS through the REDIRECT chain; the
     * IPv6 relay chain was already installed above, before the mangle rules
     * that depend on its result. */

    /* IPv6 TCP cannot use a transparent listener from a local socket; reset
     * it so dual-stack clients retry over IPv4. Without this guard, IPv6 TCP
     * is not marked and connects directly: the app still works, but outside
     * the proxy and without appearing in the connections page. */
    if (!install_tproxy6_tcp_guard(uid, dns6_hijack)) {
        if (g_access_range_count > 0) {
            log_msg("IPv6 TCP guard incomplete; refusing to let IPv6 TCP "
                    "bypass the tunnel");
            ok = false;
        } else {
            log_msg("IPv6 TCP guard unavailable (no captured UIDs)");
        }
    }

    /* Trust the kernel, not the command exit codes. */
    const char *check_hook[] = {"-t", "mangle", "-C", "OUTPUT", "-j",
                                TPROXY_CHAIN, NULL};
    const char *check_app[] = {"-t", "mangle", "-C", TPROXY_CHAIN, "-m",
                               "owner", "--uid-owner", uid, "-j", "RETURN",
                               NULL};
    const char *check_hook6[] = {"-t", "mangle", "-C", "OUTPUT", "-j",
                                 TPROXY_CHAIN, NULL};
    const char *check_pre[] = {"-t", "mangle", "-C", "PREROUTING", "-j",
                               TPROXY_PRE_CHAIN, NULL};
    bool verify_ok = run_iptables(4, check_hook) == 0 &&
                     run_iptables(4, check_app) == 0 &&
                     run_iptables(6, check_hook6) == 0 &&
                     run_iptables(4, check_pre) == 0 &&
                     run_iptables(6, check_pre) == 0;
    if (g_access_range_count > 0) {
        /*
         * Every captured range's general UDP MARK must be in the mangle
         * chain, for IPv4 and IPv6. The old probe only asked for the first
         * IPv4 range: a later range accepted with exit 0 and silently
         * dropped, or any missing IPv6 mark, left that app's UDP outside the
         * transparent listener.
         */
        verify_ok = verify_ok &&
                    mark_ranges_present(4, TPROXY_CHAIN, false) &&
                    mark_ranges_present(6, TPROXY_CHAIN, false);
    }
    if (!verify_ok) {
        log_msg("TPROXY rule verification failed");
        ok = false;
    }

    if (ok) {
        const char *dns_state;
        if (!dns_chain) {
            /* install_redir_rules() owns v4 DNS in this mode; IPv6 uses the
             * relay DNAT when it exists and otherwise stays in TPROXY. */
            if (dns4_hijack && dns6_hijack) {
                dns_state = "redirect";
            } else if (dns4_hijack) {
                dns_state = "redirect+v6tproxy";
            } else if (dns6_hijack) {
                dns_state = "redirect+v4tproxy";
            } else {
                dns_state = "redirect+v4/v6tproxy";
            }
        } else if (dns4_hijack && dns6_hijack) {
            dns_state = "on";
        } else if (dns4_hijack) {
            dns_state = "v6tproxy";
        } else if (dns6_hijack) {
            dns_state = "v4tproxy";
        } else {
            dns_state = "tproxy";
        }
        log_msg("tproxy rules installed: udp v4/v6, tcp v6 reset mark=%s "
                "port=%s pre=on dns=%s",
                TPROXY_MARK, port, dns_state);
    }
    return ok;
}

/*
 * Dump one chain with a single `iptables -S` call. Rule builders install
 * every pattern with the same sequence, so one listing is authoritative for
 * all of them; probing each rule with -C would hide per-pattern silent drops
 * and cost one kernel round trip per rule.
 */
static bool list_tether_chain(int family, const char *table,
                              const char *chain, const char *tag, char *path,
                              size_t path_size) {
    snprintf(path, path_size, "%s/tether-%s-%d.%d", g_work, tag, family,
             (int) getpid());
    int fd = open(path, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) {
        log_msg("cannot create tether rule probe file: %s", strerror(errno));
        return false;
    }
    const char *argv[10];
    int n = 0;
    argv[n++] = iptables_path(family);
    argv[n++] = "-w";
    argv[n++] = "2";
    argv[n++] = "-t";
    argv[n++] = table;
    argv[n++] = "-S";
    argv[n++] = chain;
    argv[n] = NULL;
    int code = runv_to(fd, argv[0], argv);
    close(fd);
    if (code != 0) {
        log_msg("cannot list tether chain (family=%d table=%s chain=%s)",
                family, table, chain);
        unlink(path);
        return false;
    }
    return true;
}

/*
 * DHCP, mDNS, the hotspot gateway and other local destinations must not
 * enter the proxy: they are reachable on the tether link itself. Returning
 * all private and link-local destinations also covers directed broadcasts
 * (for example 192.168.43.255), which never leave the phone.
 */
static void add_tether_bypasses(int family, const char *iface) {
    add_lan_returns(family, "mangle", TETHER_CHAIN, iface, NULL);
}

/*
 * MAC filtering happens before TPROXY and before the DNS DNAT. In deny mode
 * each listed client exits the chain; in allow mode one rule with negated
 * matches returns every unlisted client, so both modes mean "use the network
 * directly", not "drop".
 */
static size_t add_tether_mac_bypass(int family, const char *table,
                                    const char *chain, const char *mode,
                                    const char *list) {
    if (mode == NULL || list == NULL ||
        (strcmp(mode, "allow") != 0 && strcmp(mode, "deny") != 0)) {
        return 0;
    }
    char macs[MAX_TETHER_MACS][18];
    size_t count = parse_tether_macs(list, macs, MAX_TETHER_MACS);
    if (count == 0) {
        return 0;
    }
    if (strcmp(mode, "deny") == 0) {
        for (size_t i = 0; i < count; i++) {
            const char *args[] = {"-t", table, "-A", chain, "-m", "mac",
                                  "--mac-source", macs[i], "-j", "RETURN",
                                  NULL};
            run_iptables(family, args);
        }
        return count;
    }

    const char *args[8 + MAX_TETHER_MACS * 5];
    size_t n = 0;
    args[n++] = "-t";
    args[n++] = table;
    args[n++] = "-A";
    args[n++] = chain;
    for (size_t i = 0; i < count; i++) {
        args[n++] = "-m";
        args[n++] = "mac";
        args[n++] = "!";
        args[n++] = "--mac-source";
        args[n++] = macs[i];
    }
    args[n++] = "-j";
    args[n++] = "RETURN";
    args[n++] = NULL;
    run_iptables(family, args);
    return count;
}

/*
 * Verify the tether MAC bypass rules from one chain listing. The old code
 * ignored every iptables exit code and never looked at the kernel, so a
 * silently missing rule changed allow/deny semantics without any warning:
 * in allow mode unlisted clients were proxied, in deny mode listed clients
 * were proxied instead of bypassing.
 */
static bool tether_mac_rules_present(int family, const char *table,
                                     const char *chain, const char *mode,
                                     const char *list) {
    char macs[MAX_TETHER_MACS][18];
    size_t count = parse_tether_macs(list, macs, MAX_TETHER_MACS);
    if (count == 0) {
        return true;
    }
    char path[PATH_MAX];
    if (!list_tether_chain(family, table, chain, "mac", path, sizeof(path))) {
        return false;
    }
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        log_msg("cannot read tether MAC listing (family=%d chain=%s)",
                family, chain);
        unlink(path);
        return false;
    }
    bool deny = strcmp(mode, "deny") == 0;
    unsigned seen[MAX_TETHER_MACS];
    memset(seen, 0, sizeof(seen));
    char line[1024];
    while (fgets(line, sizeof(line), file) != NULL) {
        if (strstr(line, " -j RETURN") == NULL ||
            strstr(line, " -m mac ") == NULL) {
            continue;
        }
        if (!deny) {
            bool all = true;
            for (size_t i = 0; i < count; i++) {
                char want[64];
                snprintf(want, sizeof(want), " ! --mac-source %s", macs[i]);
                if (strstr(line, want) == NULL) {
                    all = false;
                    break;
                }
            }
            if (all) {
                fclose(file);
                unlink(path);
                return true;
            }
            continue;
        }
        for (size_t i = 0; i < count; i++) {
            char want[64];
            snprintf(want, sizeof(want), " --mac-source %s", macs[i]);
            if (strstr(line, want) == NULL || seen[i] != 0) {
                continue;
            }
            char negated[64];
            snprintf(negated, sizeof(negated), " ! --mac-source %s", macs[i]);
            if (strstr(line, negated) == NULL) {
                seen[i] = 1;
            }
        }
    }
    fclose(file);
    unlink(path);
    if (!deny) {
        log_msg("tether MAC bypass verification failed "
                "(family=%d chain=%s mode=allow)", family, chain);
        return false;
    }
    for (size_t i = 0; i < count; i++) {
        if (!seen[i]) {
            log_msg("tether MAC bypass verification failed "
                    "(family=%d chain=%s missing=%s)", family, chain,
                    macs[i]);
            return false;
        }
    }
    return true;
}

static bool install_tether_family(int family, const char *port,
                                  bool dns_hijack, const char *mac_mode,
                                  const char *mac_list) {
    bool ok = true;
    const char *create[] = {"-t", "mangle", "-N", TETHER_CHAIN, NULL};
    run_iptables(family, create);
    const char *flush[] = {"-t", "mangle", "-F", TETHER_CHAIN, NULL};
    run_iptables(family, flush);
    if (!ensure_pre_hook(family, "mangle", "PREROUTING", TETHER_CHAIN)) {
        ok = false;
    }
    size_t mac_count = add_tether_mac_bypass(family, "mangle", TETHER_CHAIN,
                                             mac_mode, mac_list);
    if (mac_count > 0) {
        log_msg("tether: %s MAC filter on %zu address(es) (family=%d)",
                mac_mode, mac_count, family);
        if (!tether_mac_rules_present(family, "mangle", TETHER_CHAIN,
                                      mac_mode, mac_list)) {
            ok = false;
        }
    }

    char mark[64];
    snprintf(mark, sizeof(mark), "%s/%s", TETHER_MARK, TETHER_MARK_MASK);
    for (size_t i = 0;
         i < sizeof(g_tether_patterns) / sizeof(g_tether_patterns[0]); i++) {
        const char *iface = g_tether_patterns[i];
        /*
         * DNS comes before the LAN bypass. When the nat DNAT is installed,
         * return :53 so the DNAT owns it; otherwise hand :53 to TPROXY here,
         * because the router is a LAN destination and the LAN RETURN would
         * otherwise let the query leave unproxied. This matters most for
         * IPv6, where the nat table is commonly unavailable.
         */
        if (dns_hijack) {
            const char *dns_udp[] = {"-t", "mangle", "-A", TETHER_CHAIN, "-i",
                                     iface, "-p", "udp", "--dport", "53", "-j",
                                     "RETURN", NULL};
            const char *dns_tcp[] = {"-t", "mangle", "-A", TETHER_CHAIN, "-i",
                                     iface, "-p", "tcp", "--dport", "53", "-j",
                                     "RETURN", NULL};
            if (run_iptables(family, dns_udp) != 0 ||
                run_iptables(family, dns_tcp) != 0) {
                log_msg("cannot exempt tether DNS for %s (family=%d)", iface,
                        family);
                ok = false;
            }
        } else {
            const char *dns_udp[] = {
                "-t", "mangle", "-A", TETHER_CHAIN, "-i", iface, "-p", "udp",
                "--dport", "53", "-j", "TPROXY", "--on-port", port,
                "--tproxy-mark", mark, NULL};
            const char *dns_tcp[] = {
                "-t", "mangle", "-A", TETHER_CHAIN, "-i", iface, "-p", "tcp",
                "--dport", "53", "-j", "TPROXY", "--on-port", port,
                "--tproxy-mark", mark, NULL};
            if (run_iptables(family, dns_udp) != 0 ||
                run_iptables(family, dns_tcp) != 0) {
                log_msg("cannot proxy tether fallback DNS for %s (family=%d)",
                        iface, family);
                ok = false;
            }
        }
        add_tether_bypasses(family, iface);
        const char *tcp[] = {"-t", "mangle", "-A", TETHER_CHAIN, "-i", iface,
                             "-p", "tcp", "-j", "TPROXY", "--on-port", port,
                             "--tproxy-mark", mark, NULL};
        const char *udp[] = {"-t", "mangle", "-A", TETHER_CHAIN, "-i", iface,
                             "-p", "udp", "-j", "TPROXY", "--on-port", port,
                             "--tproxy-mark", mark, NULL};
        if (run_iptables(family, tcp) != 0 ||
            run_iptables(family, udp) != 0) {
            log_msg("cannot add tether TPROXY rules for %s (family=%d)",
                    iface, family);
            ok = false;
        }
    }
    return ok;
}

/*
 * Map an `iptables -S` line to an interface pattern index. Lines without
 * `-i` (MAC filters, chain policy) do not belong to any pattern.
 */
static size_t tether_pattern_index(const char *line) {
    const char *in = strstr(line, " -i ");
    if (in == NULL) {
        return (size_t) -1;
    }
    in += strlen(" -i ");
    char value[64];
    size_t len = 0;
    while (in[len] != '\0' && in[len] != ' ' && in[len] != '\t' &&
           in[len] != '\n' && len + 1 < sizeof(value)) {
        value[len] = in[len];
        len++;
    }
    value[len] = '\0';
    size_t pattern_count =
        sizeof(g_tether_patterns) / sizeof(g_tether_patterns[0]);
    for (size_t i = 0; i < pattern_count; i++) {
        if (strcmp(value, g_tether_patterns[i]) == 0) {
            return i;
        }
    }
    return (size_t) -1;
}

/*
 * Verify the tether DNS guard for every interface pattern with two chain
 * listings. The old probe asked only about g_tether_patterns[0]'s DNAT: a
 * later interface whose DNAT was accepted with exit 0 and silently dropped
 * kept returning :53 to the network in plaintext, and the INPUT ACCEPT/DROP
 * rules were never checked at all.
 */
static bool tether_dns_guard_rules_present(const char *dest,
                                           const char *cidr,
                                           const char *port) {
    enum {
        GUARD_DNAT_UDP = 1u << 0,
        GUARD_DNAT_TCP = 1u << 1,
        GUARD_DNAT_ALL = GUARD_DNAT_UDP | GUARD_DNAT_TCP,
    };
    enum {
        GUARD_INPUT_UDP = 1u << 0,
        GUARD_INPUT_TCP = 1u << 1,
        GUARD_INPUT_DROP = 1u << 2,
        GUARD_INPUT_ALL =
            GUARD_INPUT_UDP | GUARD_INPUT_TCP | GUARD_INPUT_DROP,
    };
    size_t pattern_count =
        sizeof(g_tether_patterns) / sizeof(g_tether_patterns[0]);
    unsigned seen_dnat[sizeof(g_tether_patterns) /
                       sizeof(g_tether_patterns[0])];
    unsigned seen_input[sizeof(g_tether_patterns) /
                        sizeof(g_tether_patterns[0])];
    memset(seen_dnat, 0, sizeof(seen_dnat));
    memset(seen_input, 0, sizeof(seen_input));

    char to[192];
    snprintf(to, sizeof(to), " -j DNAT --to-destination %s", dest);
    char accept[128];
    snprintf(accept, sizeof(accept), " --dport %s -j ACCEPT", port);
    char subnet[96];
    snprintf(subnet, sizeof(subnet), " -d %s ", cidr);

    char path[PATH_MAX];
    if (!list_tether_chain(4, "nat", TETHER_DNS_CHAIN, "dnat", path,
                           sizeof(path))) {
        return false;
    }
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        log_msg("cannot read tether DNS DNAT listing");
        unlink(path);
        return false;
    }
    char line[1024];
    while (fgets(line, sizeof(line), file) != NULL) {
        size_t index = tether_pattern_index(line);
        if (index == (size_t) -1) {
            continue;
        }
        if (strstr(line, " --dport 53 ") == NULL ||
            strstr(line, to) == NULL) {
            continue;
        }
        bool udp = strstr(line, " -p udp ") != NULL;
        bool tcp = strstr(line, " -p tcp ") != NULL;
        if (udp) {
            seen_dnat[index] |= GUARD_DNAT_UDP;
        } else if (tcp) {
            seen_dnat[index] |= GUARD_DNAT_TCP;
        }
    }
    fclose(file);
    unlink(path);

    if (!list_tether_chain(4, "filter", TETHER_IN_CHAIN, "input", path,
                           sizeof(path))) {
        return false;
    }
    file = fopen(path, "r");
    if (file == NULL) {
        log_msg("cannot read tether INPUT guard listing");
        unlink(path);
        return false;
    }
    while (fgets(line, sizeof(line), file) != NULL) {
        size_t index = tether_pattern_index(line);
        if (index == (size_t) -1) {
            continue;
        }
        if (rule_arg_matches(line, "-d", "127.0.0.0/8") &&
            rule_arg_matches(line, "-j", "DROP")) {
            seen_input[index] |= GUARD_INPUT_DROP;
            continue;
        }
        if (strstr(line, subnet) == NULL || strstr(line, accept) == NULL) {
            continue;
        }
        bool udp = strstr(line, " -p udp ") != NULL;
        bool tcp = strstr(line, " -p tcp ") != NULL;
        if (udp) {
            seen_input[index] |= GUARD_INPUT_UDP;
        } else if (tcp) {
            seen_input[index] |= GUARD_INPUT_TCP;
        }
    }
    fclose(file);
    unlink(path);

    for (size_t i = 0; i < pattern_count; i++) {
        unsigned missing = GUARD_DNAT_ALL & ~seen_dnat[i];
        if (missing != 0) {
            log_msg("tether DNS DNAT verification failed "
                    "(iface=%s missing=0x%x)", g_tether_patterns[i],
                    missing);
            return false;
        }
    }
    for (size_t i = 0; i < pattern_count; i++) {
        unsigned missing = GUARD_INPUT_ALL & ~seen_input[i];
        if (missing != 0) {
            log_msg("tether DNS INPUT guard verification failed "
                    "(iface=%s missing=0x%x)", g_tether_patterns[i],
                    missing);
            return false;
        }
    }
    return true;
}

/*
 * Tethered DNS cannot use the loopback listener unless the kernel accepts
 * 127.0.0.0/8 on a non-loopback interface. DNAT the queries to the core's
 * listener and guard INPUT: only traffic to that listener is accepted, every
 * other attempt to reach loopback from a tether client is dropped.
 */
static bool install_tether_dns_guard(const char *dest, const char *mac_mode,
                                     const char *mac_list) {
    const char *colon = strrchr(dest, ':');
    if (colon == NULL || colon == dest || colon[1] == '\0') {
        log_msg("tether: unusable DNS destination %s", dest);
        return false;
    }
    char host[64];
    size_t host_len = (size_t) (colon - dest);
    if (host_len >= sizeof(host)) {
        return false;
    }
    memcpy(host, dest, host_len);
    host[host_len] = '\0';
    const char *port = colon + 1;

    bool ok = true;
    const char *create[] = {"-t", "nat", "-N", TETHER_DNS_CHAIN, NULL};
    run_iptables(4, create);
    const char *flush[] = {"-t", "nat", "-F", TETHER_DNS_CHAIN, NULL};
    run_iptables(4, flush);
    if (!ensure_pre_hook(4, "nat", "PREROUTING", TETHER_DNS_CHAIN)) {
        ok = false;
    }
    size_t mac_count = add_tether_mac_bypass(4, "nat", TETHER_DNS_CHAIN,
                                             mac_mode, mac_list);
    if (mac_count > 0) {
        log_msg("tether: %s MAC filter installed on tether DNS", mac_mode);
        if (!tether_mac_rules_present(4, "nat", TETHER_DNS_CHAIN, mac_mode,
                                      mac_list)) {
            ok = false;
        }
    }

    const char *input_create[] = {"-t", "filter", "-N", TETHER_IN_CHAIN, NULL};
    run_iptables(4, input_create);
    const char *input_flush[] = {"-t", "filter", "-F", TETHER_IN_CHAIN, NULL};
    run_iptables(4, input_flush);
    if (!ensure_pre_hook(4, "filter", "INPUT", TETHER_IN_CHAIN)) {
        ok = false;
    }

    char cidr[80];
    snprintf(cidr, sizeof(cidr), "%s/32", host);
    for (size_t i = 0;
         i < sizeof(g_tether_patterns) / sizeof(g_tether_patterns[0]); i++) {
        const char *iface = g_tether_patterns[i];
        const char *dnat_udp[] = {"-t", "nat", "-A", TETHER_DNS_CHAIN, "-i",
                                  iface, "-p", "udp", "--dport", "53", "-j",
                                  "DNAT", "--to-destination", dest, NULL};
        const char *dnat_tcp[] = {"-t", "nat", "-A", TETHER_DNS_CHAIN, "-i",
                                  iface, "-p", "tcp", "--dport", "53", "-j",
                                  "DNAT", "--to-destination", dest, NULL};
        if (run_iptables(4, dnat_udp) != 0 ||
            run_iptables(4, dnat_tcp) != 0) {
            log_msg("cannot DNAT tether DNS for %s", iface);
            ok = false;
        }
        const char *accept_udp[] = {"-t", "filter", "-A", TETHER_IN_CHAIN,
                                    "-i", iface, "-d", cidr, "-p", "udp",
                                    "--dport", port, "-j", "ACCEPT", NULL};
        const char *accept_tcp[] = {"-t", "filter", "-A", TETHER_IN_CHAIN,
                                    "-i", iface, "-d", cidr, "-p", "tcp",
                                    "--dport", port, "-j", "ACCEPT", NULL};
        const char *drop_loop[] = {"-t", "filter", "-A", TETHER_IN_CHAIN, "-i",
                                   iface, "-d", "127.0.0.0/8", "-j", "DROP",
                                   NULL};
        if (run_iptables(4, accept_udp) != 0 ||
            run_iptables(4, accept_tcp) != 0 ||
            run_iptables(4, drop_loop) != 0) {
            log_msg("cannot install tether DNS INPUT guard for %s", iface);
            ok = false;
        }
    }
    /*
     * The mangle chain already returns :53 before TPROXY because the DNAT is
     * supposed to own it. Exit codes are not proof: if an iptables build
     * accepts a per-interface DNAT or INPUT rule without installing it, that
     * interface's DNS either leaves in plaintext or misses the loopback
     * listener. Verify every pattern from the chain listings in one shot.
     */
    if (ok && !tether_dns_guard_rules_present(dest, cidr, port)) {
        log_msg("tether DNS guard incomplete; refusing to bypass DNS");
        ok = false;
    }
    if (ok) {
        log_msg("tether DNS hijack installed: -> %s", dest);
    }
    return ok;
}

/*
 * Verify every tether interface pattern's mangle rules with a single
 * `iptables -S` listing. The old probe asked only about g_tether_patterns[0]
 * and only its IPv4 TCP rule: a later interface (swlan+/softap+/...) whose
 * TPROXY or DNS rule was accepted with exit 0 and silently dropped still
 * passed, and its clients left the device unproxied. General TCP/UDP and the
 * DNS RETURN (or fallback TPROXY) rules are all required per pattern.
 */
static bool tether_mangle_rules_present(int family, const char *chain,
                                        const char *port, const char *mark,
                                        bool dns_hijack) {
    enum {
        TETHER_RULE_TCP = 1u << 0,
        TETHER_RULE_UDP = 1u << 1,
        TETHER_RULE_DNS_TCP = 1u << 2,
        TETHER_RULE_DNS_UDP = 1u << 3,
        TETHER_RULE_ALL = TETHER_RULE_TCP | TETHER_RULE_UDP |
                          TETHER_RULE_DNS_TCP | TETHER_RULE_DNS_UDP,
    };
    char path[PATH_MAX];
    if (!list_tether_chain(family, "mangle", chain, "mangle", path,
                           sizeof(path))) {
        return false;
    }
    size_t pattern_count =
        sizeof(g_tether_patterns) / sizeof(g_tether_patterns[0]);
    unsigned seen[sizeof(g_tether_patterns) / sizeof(g_tether_patterns[0])];
    memset(seen, 0, sizeof(seen));
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        log_msg("cannot read tether rule listing (family=%d chain=%s)",
                family, chain);
        unlink(path);
        return false;
    }
    char line[1024];
    while (fgets(line, sizeof(line), file) != NULL) {
        size_t index = tether_pattern_index(line);
        if (index == (size_t) -1) {
            continue;
        }
        bool udp = strstr(line, " -p udp ") != NULL;
        bool tcp = strstr(line, " -p tcp ") != NULL;
        if (!udp && !tcp) {
            continue;
        }
        bool tproxy_target = rule_arg_matches(line, "-j", "TPROXY") &&
                             rule_arg_matches(line, "--on-port", port) &&
                             rule_arg_matches(line, "--tproxy-mark", mark);
        if (strstr(line, " --dport 53 ") != NULL) {
            if (dns_hijack) {
                if (!rule_arg_matches(line, "-j", "RETURN")) {
                    continue;
                }
            } else if (!tproxy_target) {
                continue;
            }
            seen[index] |= udp ? TETHER_RULE_DNS_UDP
                               : TETHER_RULE_DNS_TCP;
        } else {
            if (strstr(line, " --dport ") != NULL || !tproxy_target) {
                continue;
            }
            seen[index] |= udp ? TETHER_RULE_UDP : TETHER_RULE_TCP;
        }
    }
    fclose(file);
    unlink(path);
    for (size_t i = 0; i < pattern_count; i++) {
        unsigned missing = TETHER_RULE_ALL & ~seen[i];
        if (missing != 0) {
            log_msg("tether mangle rule verification failed "
                    "(family=%d iface=%s missing=0x%x)",
                    family, g_tether_patterns[i], missing);
            return false;
        }
    }
    return true;
}

static bool install_tether_rules(const char *port, const char *dns,
                                 const char *mac_mode, const char *mac_list) {
    bool ok = true;
    char dest[128] = {0};
    bool dns_hijack = dns_destination(4, dns, dest, sizeof(dest));
    if (!dns_hijack) {
        log_msg("tether: core DNS listener unavailable, DNS goes through TPROXY");
    }

    if (!install_tether_family(4, port, dns_hijack, mac_mode, mac_list)) {
        ok = false;
    }
    if (!install_tether_family(6, port, false, mac_mode, mac_list)) {
        ok = false;
    }

    /* Marked forwarded packets are looked up in a dedicated table that
     * resolves everything to loopback, where the transparent listener
     * accepts them with their original destination. */
    char mark[64];
    snprintf(mark, sizeof(mark), "%s/%s", TETHER_MARK, TETHER_MARK_MASK);
    const char *rule4[] = {"rule", "add", "pref", PREF_TETHER4, "fwmark", mark,
                           "lookup", TETHER_TABLE, NULL};
    const char *route4[] = {"route", "add", "local", "default", "dev", "lo",
                            "table", TETHER_TABLE, NULL};
    if (run_ip(4, rule4) != 0 || run_ip(4, route4) != 0) {
        log_msg("cannot install IPv4 tether policy routing");
        ok = false;
    }
    const char *rule6[] = {"rule", "add", "pref", PREF_TETHER6, "fwmark", mark,
                           "lookup", TETHER_TABLE, NULL};
    const char *route6[] = {"route", "add", "local", "default", "dev", "lo",
                            "table", TETHER_TABLE, NULL};
    if (run_ip(6, rule6) != 0 || run_ip(6, route6) != 0) {
        log_msg("cannot install IPv6 tether policy routing");
        ok = false;
    }

    if (dns_hijack && !install_tether_dns_guard(dest, mac_mode, mac_list)) {
        ok = false;
    }

    /* Trust the kernel, not the command exit codes. */
    const char *check4[] = {"-t", "mangle", "-C", "PREROUTING", "-j",
                            TETHER_CHAIN, NULL};
    const char *check6[] = {"-t", "mangle", "-C", "PREROUTING", "-j",
                            TETHER_CHAIN, NULL};
    bool verify_ok = run_iptables(4, check4) == 0 &&
                     run_iptables(6, check6) == 0;
    verify_ok = verify_ok &&
                tether_mangle_rules_present(4, TETHER_CHAIN, port, mark,
                                            dns_hijack) &&
                tether_mangle_rules_present(6, TETHER_CHAIN, port, mark,
                                            false);
    if (dns_hijack) {
        const char *check_dns[] = {"-t", "nat", "-C", "PREROUTING", "-j",
                                   TETHER_DNS_CHAIN, NULL};
        const char *check_input[] = {"-t", "filter", "-C", "INPUT", "-j",
                                     TETHER_IN_CHAIN, NULL};
        verify_ok = verify_ok && run_iptables(4, check_dns) == 0 &&
                    run_iptables(4, check_input) == 0;
    }
    if (!verify_ok) {
        log_msg("tether rule verification failed");
        ok = false;
    }
    /*
     * Exit codes are not proof for the DNS fallback either. When the IPv4
     * DNAT is unavailable, :53 is proxied by TPROXY ahead of the LAN RETURN;
     * IPv6 always uses that fallback because it has no tether DNAT. A
     * silently dropped rule would let clients resolve through the router in
     * plaintext, so confirm both families in the kernel before starting.
     */
    if (!dns_hijack) {
        const char *check_dns4_udp[] = {
            "-t", "mangle", "-C", TETHER_CHAIN, "-i", g_tether_patterns[0],
            "-p", "udp", "--dport", "53", "-j", "TPROXY", "--on-port", port,
            "--tproxy-mark", mark, NULL};
        const char *check_dns4_tcp[] = {
            "-t", "mangle", "-C", TETHER_CHAIN, "-i", g_tether_patterns[0],
            "-p", "tcp", "--dport", "53", "-j", "TPROXY", "--on-port", port,
            "--tproxy-mark", mark, NULL};
        if (run_iptables(4, check_dns4_udp) != 0 ||
            run_iptables(4, check_dns4_tcp) != 0) {
            log_msg("tether IPv4 DNS fallback verification failed; refusing "
                    "to bypass DNS");
            ok = false;
        }
    }
    const char *check_dns6_udp[] = {
        "-t", "mangle", "-C", TETHER_CHAIN, "-i", g_tether_patterns[0], "-p",
        "udp", "--dport", "53", "-j", "TPROXY", "--on-port", port,
        "--tproxy-mark", mark, NULL};
    const char *check_dns6_tcp[] = {
        "-t", "mangle", "-C", TETHER_CHAIN, "-i", g_tether_patterns[0], "-p",
        "tcp", "--dport", "53", "-j", "TPROXY", "--on-port", port,
        "--tproxy-mark", mark, NULL};
    if (run_iptables(6, check_dns6_udp) != 0 ||
        run_iptables(6, check_dns6_tcp) != 0) {
        log_msg("tether IPv6 DNS fallback verification failed; refusing to "
                "bypass DNS");
        ok = false;
    }
    if (ok) {
        log_msg("tether rules installed: port=%s dns=%s filter=%s", port,
                dns_hijack ? dest : "tproxy",
                (mac_mode != NULL && mac_mode[0] != '\0') ? mac_mode : "off");
    }
    return ok;
}

static bool wait_for_child_port(int port, int timeout_ms) {
    int waited = 0;
    while (!g_stop && waited < timeout_ms) {
        if (!child_alive()) {
            return false;
        }
        if (redir_port_listening(port)) {
            return true;
        }
        sleep_ms(100);
        waited += 100;
    }
    return child_alive() && redir_port_listening(port);
}

static void monitor_app_child(pid_t app_pid) {
    while (!g_stop) {
        if (kill(app_pid, 0) != 0 && errno == ESRCH) {
            log_msg("app pid %d is gone", (int) app_pid);
            break;
        }
        if (!child_alive()) {
            write_error("proxy child exited; see the backend log");
            break;
        }
        sleep_ms(1000);
    }
}

/*
 * The hotspot interface can be created after this helper starts, so the
 * route_localnet scan has to run periodically; a new AP would otherwise
 * DNAT its DNS to a loopback address the kernel refuses to deliver.
 */
static void monitor_tether(pid_t app_pid) {
    int ticks = 0;
    while (!g_stop) {
        if (kill(app_pid, 0) != 0 && errno == ESRCH) {
            log_msg("app pid %d is gone", (int) app_pid);
            break;
        }
        if (!child_alive()) {
            write_error("tether proxy child exited; see hev-tproxy.log");
            break;
        }
        if (ticks % 5 == 0) {
            refresh_tether_sysctls();
        }
        ticks++;
        sleep_ms(1000);
    }
}

static int cmd_tether(int argc, char **argv) {
    if (argc < 8) {
        fprintf(stderr,
                "usage: %s tether <work> <mixed> <port> <uid> <pid> "
                "<hev-tproxy-binary> [dns] [mac-mode] [mac-list]\n",
                argv[0]);
        return 2;
    }

    const char *work = argv[2];
    const char *mixed_text = argv[3];
    const char *port_text = argv[4];
    const char *uid = argv[5];
    const char *pid_text = argv[6];
    const char *binary = argv[7];
    const char *dns = argc > 8 ? argv[8] : "";
    const char *mac_mode = argc > 9 ? argv[9] : "";
    const char *mac_list = argc > 10 ? argv[10] : "";

    g_scope = CLEAN_TETHER;
    snprintf(g_work, sizeof(g_work), "%s", work);
    open_log();
    install_signals();

    long mixed_port;
    long port_value;
    long uid_value;
    long pid_value;
    if (!parse_int(mixed_text, 1, 65535, &mixed_port)) {
        fail("invalid mixed port: %s", mixed_text);
    }
    if (!parse_int(port_text, 1, 65535, &port_value)) {
        fail("invalid tether port: %s", port_text);
    }
    if (!parse_int(uid, 1, 2147483646L, &uid_value)) {
        fail("invalid app uid: %s", uid);
    }
    if (!parse_int(pid_text, 2, 4194304, &pid_value)) {
        fail("invalid app pid: %s", pid_text);
    }
    if (access(binary, X_OK) != 0) {
        fail("tether binary is not executable: %s", binary);
    }

    /* The tether work dir has its own pid files, so a stale helper from the
     * previous run only affects the tether rules; never touch the main
     * backend's chains here. */
    char child_pid_path[PATH_MAX];
    snprintf(child_pid_path, sizeof(child_pid_path),
             "%s/root-tether-child.pid", g_work);
    kill_pid_file(child_pid_path, TPROXY_CHILD_MARKER);
    unlink(child_pid_path);
    /* A pid file may be gone (older release deleted it) or point at a
     * recycled pid. Sweep the executable path before binding the same port. */
    kill_stale_binary(binary);
    cleanup_rules(CLEAN_TETHER);

    char config_path[PATH_MAX];
    snprintf(config_path, sizeof(config_path), "%s/hev-tproxy.yml", g_work);
    write_tproxy_config(config_path, mixed_port, port_value, "");
    write_owner_pid_file("root-tether.pid");

    char log_path[PATH_MAX];
    snprintf(log_path, sizeof(log_path), "%s/hev-tproxy.log", g_work);
    char *child_argv[] = {(char *) binary, config_path, NULL};
    log_msg("starting tether listener on port %ld (socks 127.0.0.1:%ld)",
            port_value, mixed_port);
    pid_t child = spawn_child(child_argv, log_path);
    if (child < 0) {
        log_file_tail(log_path, 6);
        fail("cannot start tether listener");
    }
    FILE *child_file = fopen(child_pid_path, "w");
    if (child_file) {
        fprintf(child_file, "%d\n", (int) child);
        fclose(child_file);
    }

    if (!wait_for_child_port((int) port_value, 20000)) {
        log_file_tail(log_path, 6);
        fail("tether listener did not listen on port %ld", port_value);
    }
    if (!install_tether_rules(port_text, dns, mac_mode, mac_list)) {
        fail("cannot install essential tether rules; see root-tun.log");
    }
    refresh_tether_sysctls();

    write_ready_file("root-tether.ready");
    log_msg("ready (tether)");
    monitor_tether((pid_t) pid_value);

    cleanup_all();
    return 0;
}

static int cmd_redir(int argc, char **argv) {
    if (argc < 7) {
        fprintf(stderr, "usage: %s redir <work> <port> <uid> <pid> <dns>\n",
                argv[0]);
        return 2;
    }

    const char *work = argv[2];
    const char *port_text = argv[3];
    const char *uid = argv[4];
    const char *pid_text = argv[5];
    const char *dns = argv[6];

    g_scope = CLEAN_REDIR;
    snprintf(g_work, sizeof(g_work), "%s", work);
    open_log();
    install_signals();

    long port_value;
    long uid_value;
    long pid_value;
    if (!parse_int(port_text, 1, 65535, &port_value)) {
        fail("invalid redir port: %s", port_text);
    }
    /* Work-profile / multi-user app uids exceed 99999 (e.g. 1010403).
     * 2147483646 keeps app_uid + 1 inside signed 32-bit arithmetic. */
    if (!parse_int(uid, 1, 2147483646L, &uid_value)) {
        fail("invalid app uid: %s", uid);
    }
    if (!parse_int(pid_text, 2, 4194304, &pid_value)) {
        fail("invalid app pid: %s", pid_text);
    }

    /* A stale chain could survive a killed helper; reset it first. */
    cleanup_output_chain(4, "nat", REDIR_CHAIN);
    cleanup_output_chain(4, "filter", QUIC_CHAIN);
    cleanup_output_chain(6, "filter", REDIR6_CHAIN);

    log_msg("waiting for redir listener on 127.0.0.1:%ld", port_value);
    if (!wait_for_redir_port((int) port_value, 20000)) {
        fail("redir listener did not appear");
    }

    char pid_path[PATH_MAX];
    snprintf(pid_path, sizeof(pid_path), "%s/root-redir.pid", g_work);
    FILE *pid_file = fopen(pid_path, "w");
    if (pid_file) {
        fprintf(pid_file, "%d\n", (int) getpid());
        fclose(pid_file);
        snprintf(g_pid_path, sizeof(g_pid_path), "%s", pid_path);
        g_pid_written = true;
    }

    if (!install_redir_rules(port_text, uid, dns, true)) {
        fail("cannot install essential REDIRECT rules; see root-tun.log");
    }

    char ready_path[PATH_MAX];
    snprintf(ready_path, sizeof(ready_path), "%s/root-redir.ready", g_work);
    FILE *ready = fopen(ready_path, "w");
    if (ready) {
        fclose(ready);
    }
    log_msg("ready (redir)");

    monitor_app((pid_t) pid_value);

    cleanup_all();
    return 0;
}

static int cmd_tproxy(int argc, char **argv) {
    if (argc < 10) {
        fprintf(stderr,
                "usage: %s tproxy <work> <redir-port> <mixed> <port> <uid> "
                "<pid> <dns> <bin> [dns6]\n",
                argv[0]);
        return 2;
    }

    const char *work = argv[2];
    const char *redir_text = argv[3];
    const char *mixed_text = argv[4];
    const char *port_text = argv[5];
    const char *uid = argv[6];
    const char *pid_text = argv[7];
    const char *dns = argv[8];
    const char *binary = argv[9];
    const char *dns6 = argc > 10 ? argv[10] : "";

    g_scope = CLEAN_TPROXY;
    snprintf(g_work, sizeof(g_work), "%s", work);
    open_log();
    install_signals();

    long redir_port;
    long mixed_port;
    long port_value;
    long uid_value;
    long pid_value;
    if (!parse_int(redir_text, 1, 65535, &redir_port)) {
        fail("invalid redir port: %s", redir_text);
    }
    if (!parse_int(mixed_text, 1, 65535, &mixed_port)) {
        fail("invalid mixed port: %s", mixed_text);
    }
    if (!parse_int(port_text, 1, 65535, &port_value)) {
        fail("invalid tproxy port: %s", port_text);
    }
    if (!parse_int(uid, 1, 2147483646L, &uid_value)) {
        fail("invalid app uid: %s", uid);
    }
    if (!parse_int(pid_text, 2, 4194304, &pid_value)) {
        fail("invalid app pid: %s", pid_text);
    }
    if (access(binary, X_OK) != 0) {
        fail("tproxy binary is not executable: %s", binary);
    }

    /* Reset anything a killed helper left behind. Kill the old listener
     * first: it holds port 7895 and would make the new child fail to bind. */
    char child_pid_path[PATH_MAX];
    snprintf(child_pid_path, sizeof(child_pid_path),
             "%s/root-tproxy-child.pid", g_work);
    kill_pid_file(child_pid_path, TPROXY_CHILD_MARKER);
    unlink(child_pid_path);
    /* A pid file may be gone (older release deleted it) or point at a
     * recycled pid. Sweep the executable path before binding the same port. */
    kill_stale_binary(binary);
    cleanup_rules(CLEAN_TPROXY);

    log_msg("waiting for redir listener on 127.0.0.1:%ld", redir_port);
    if (!wait_for_redir_port((int) redir_port, 20000)) {
        fail("redir listener did not appear");
    }

    char config_path[PATH_MAX];
    snprintf(config_path, sizeof(config_path), "%s/hev-tproxy.yml", g_work);
    char uid_token[33];
    if (!write_uid_token(work, uid_token, sizeof(uid_token))) {
        log_msg("cannot create the SOCKS UID token; TPROXY attribution disabled");
        uid_token[0] = '\0';
    }
    write_tproxy_config(config_path, mixed_port, port_value, uid_token);

    write_owner_pid_file("root-tproxy.pid");

    char log_path[PATH_MAX];
    snprintf(log_path, sizeof(log_path), "%s/hev-tproxy.log", g_work);
    char *child_argv[] = {(char *) binary, config_path, NULL};
    log_msg("starting hev-socks5-tproxy on port %ld (socks 127.0.0.1:%ld)",
            port_value, mixed_port);
    pid_t child = spawn_child(child_argv, log_path);
    if (child < 0) {
        log_file_tail(log_path, 6);
        fail("cannot start hev-socks5-tproxy");
    }
    FILE *child_file = fopen(child_pid_path, "w");
    if (child_file) {
        fprintf(child_file, "%d\n", (int) child);
        fclose(child_file);
    }

    if (!wait_for_child_port((int) port_value, 20000)) {
        log_file_tail(log_path, 6);
        fail("hev-socks5-tproxy did not listen on port %ld", port_value);
    }

    if (!install_redir_rules(redir_text, uid, dns, false)) {
        fail("cannot install TPROXY TCP redirect rules; see root-tun.log");
    }
    if (!install_tproxy_rules(uid, port_text, dns, dns6, false)) {
        fail("cannot install essential TPROXY rules; see root-tun.log");
    }

    write_ready_file("root-tproxy.ready");
    log_msg("ready (tproxy: tcp->redir %ld, udp/v6->tproxy %ld)", redir_port,
            port_value);
    monitor_app_child((pid_t) pid_value);

    cleanup_all();
    return 0;
}

/*
 * Hybrid: IPv4 TCP stays on the core's REDIRECT listener, so the original
 * client tuple (and therefore RootUidResolver) keeps working; IPv4 UDP and
 * IPv6 UDP are handed to hev-socks5-tproxy through mangle marks and table
 * 1088. The QUIC reject of pure REDIRECT is omitted because UDP 443 must
 * reach the transparent listener. IPv6 TCP cannot use TPROXY from a local
 * socket either, so the shared v6 guard resets it for selected UIDs and
 * clients fall back to the IPv4 REDIRECT path.
 */
static int cmd_hybrid(int argc, char **argv) {
    if (argc < 10) {
        fprintf(stderr,
                "usage: %s hybrid <work> <redir-port> <mixed> <tproxy-port> "
                "<uid> <pid> <dns> <bin> [dns6]\n",
                argv[0]);
        return 2;
    }

    const char *work = argv[2];
    const char *redir_text = argv[3];
    const char *mixed_text = argv[4];
    const char *tproxy_text = argv[5];
    const char *uid = argv[6];
    const char *pid_text = argv[7];
    const char *dns = argv[8];
    const char *binary = argv[9];
    const char *dns6 = argc > 10 ? argv[10] : "";

    g_scope = CLEAN_HYBRID;
    snprintf(g_work, sizeof(g_work), "%s", work);
    open_log();
    install_signals();

    long redir_port;
    long mixed_port;
    long tproxy_port;
    long uid_value;
    long pid_value;
    if (!parse_int(redir_text, 1, 65535, &redir_port)) {
        fail("invalid redir port: %s", redir_text);
    }
    if (!parse_int(mixed_text, 1, 65535, &mixed_port)) {
        fail("invalid mixed port: %s", mixed_text);
    }
    if (!parse_int(tproxy_text, 1, 65535, &tproxy_port)) {
        fail("invalid tproxy port: %s", tproxy_text);
    }
    if (!parse_int(uid, 1, 2147483646L, &uid_value)) {
        fail("invalid app uid: %s", uid);
    }
    if (!parse_int(pid_text, 2, 4194304, &pid_value)) {
        fail("invalid app pid: %s", pid_text);
    }
    if (access(binary, X_OK) != 0) {
        fail("tproxy binary is not executable: %s", binary);
    }

    /* Reset both rule sets and the old listener before installing anything:
     * hev holds the tproxy port and a stale hook would shadow the new mark. */
    char child_pid_path[PATH_MAX];
    snprintf(child_pid_path, sizeof(child_pid_path),
             "%s/root-hybrid-child.pid", g_work);
    kill_pid_file(child_pid_path, TPROXY_CHILD_MARKER);
    unlink(child_pid_path);
    /* A pid file may be gone (older release deleted it) or point at a
     * recycled pid. Sweep the executable path before binding the same port. */
    kill_stale_binary(binary);
    cleanup_rules(CLEAN_HYBRID);

    write_owner_pid_file("root-hybrid.pid");

    log_msg("waiting for redir listener on 127.0.0.1:%ld", redir_port);
    if (!wait_for_redir_port((int) redir_port, 20000)) {
        fail("redir listener did not appear");
    }

    char config_path[PATH_MAX];
    snprintf(config_path, sizeof(config_path), "%s/hev-tproxy.yml", g_work);
    char uid_token[33];
    if (!write_uid_token(work, uid_token, sizeof(uid_token))) {
        log_msg("cannot create the SOCKS UID token; hybrid attribution disabled");
        uid_token[0] = '\0';
    }
    write_tproxy_config(config_path, mixed_port, tproxy_port, uid_token);

    char log_path[PATH_MAX];
    snprintf(log_path, sizeof(log_path), "%s/hev-tproxy.log", g_work);
    char *child_argv[] = {(char *) binary, config_path, NULL};
    log_msg("starting hev-socks5-tproxy on port %ld (socks 127.0.0.1:%ld)",
            tproxy_port, mixed_port);
    pid_t child = spawn_child(child_argv, log_path);
    if (child < 0) {
        log_file_tail(log_path, 6);
        fail("cannot start hev-socks5-tproxy");
    }
    FILE *child_file = fopen(child_pid_path, "w");
    if (child_file) {
        fprintf(child_file, "%d\n", (int) child);
        fclose(child_file);
    }

    if (!wait_for_child_port((int) tproxy_port, 20000)) {
        log_file_tail(log_path, 6);
        fail("hev-socks5-tproxy did not listen on port %ld", tproxy_port);
    }

    if (!install_redir_rules(redir_text, uid, dns, false)) {
        fail("cannot install hybrid REDIRECT rules; see root-tun.log");
    }
    if (!install_tproxy_rules(uid, tproxy_text, dns, dns6, false)) {
        fail("cannot install hybrid TPROXY rules; see root-tun.log");
    }

    write_ready_file("root-hybrid.ready");
    log_msg("ready (hybrid: tcp->redir %ld, udp->tproxy %ld)", redir_port,
            tproxy_port);
    monitor_app_child((pid_t) pid_value);

    cleanup_all();
    return 0;
}

static int cmd_bpf2socks(int argc, char **argv) {
    if (argc < 8) {
        fprintf(stderr,
                "usage: %s bpf2socks <work> <mixed> <bridge> <uid> <pid> "
                "<bin>\n",
                argv[0]);
        return 2;
    }

    const char *work = argv[2];
    const char *mixed_text = argv[3];
    const char *bridge_text = argv[4];
    const char *uid = argv[5];
    const char *pid_text = argv[6];
    const char *binary = argv[7];

    g_scope = CLEAN_BPF;
    snprintf(g_work, sizeof(g_work), "%s", work);
    open_log();
    install_signals();

    long mixed_port;
    long bridge_port;
    long uid_value;
    long pid_value;
    if (!parse_int(mixed_text, 1, 65535, &mixed_port)) {
        fail("invalid mixed port: %s", mixed_text);
    }
    if (!parse_int(bridge_text, 1, 65535, &bridge_port)) {
        fail("invalid bridge port: %s", bridge_text);
    }
    if (!parse_int(uid, 1, 2147483646L, &uid_value)) {
        fail("invalid app uid: %s", uid);
    }
    if (!parse_int(pid_text, 2, 4194304, &pid_value)) {
        fail("invalid app pid: %s", pid_text);
    }
    if (access(binary, X_OK) != 0) {
        fail("bpf2socks binary is not executable: %s", binary);
    }

    char config_path[PATH_MAX];
    char child_pid_path[PATH_MAX];
    char log_path[PATH_MAX];
    snprintf(config_path, sizeof(config_path), "%s/bpf2socks.json", g_work);
    snprintf(child_pid_path, sizeof(child_pid_path),
             "%s/root-bpf2socks-child.pid", g_work);
    snprintf(log_path, sizeof(log_path), "%s/bpf2socks.log", g_work);

    kill_pid_file(child_pid_path, "bpf2socks");
    unlink(child_pid_path);
    if (access(config_path, F_OK) == 0) {
        stop_bpf2socks_recorded();
        unlink(config_path);
    }
    cleanup_rules(CLEAN_BPF);

    char bpf_dir[PATH_MAX];
    if (!ensure_bpf_dir(bpf_dir, sizeof(bpf_dir))) {
        fail("no bpffs available for bpf2socks");
    }

    char uid_token[33];
    if (!write_uid_token(work, uid_token, sizeof(uid_token))) {
        fail("cannot create the SOCKS UID token");
    }

    write_bpf_config(config_path, mixed_port, bridge_port, bpf_dir, uid,
                     uid_token, true);
    char *probe_argv[] = {(char *) binary, "--probe", "--config", config_path,
                          NULL};
    int code = run_timed(probe_argv, 30000, log_path);
    if (code != 0) {
        log_file_tail(log_path, 6);
        log_msg("bpf2socks IPv6 probe failed (exit=%d); retrying with "
                "enableIpv6=false",
                code);
        write_bpf_config(config_path, mixed_port, bridge_port, bpf_dir, uid,
                         uid_token, false);
        code = run_timed(probe_argv, 30000, log_path);
        if (code != 0) {
            log_file_tail(log_path, 6);
            fail("bpf2socks probe failed; the kernel may lack cgroup BPF "
                 "support");
        }
    }

    write_owner_pid_file("root-bpf2socks.pid");

    char *child_argv[] = {(char *) binary, "--start", "--config", config_path,
                          "--pid", child_pid_path, NULL};
    log_msg("starting bpf2socks (socks 127.0.0.1:%ld, bridge 127.0.0.1:%ld)",
            mixed_port, bridge_port);
    pid_t child = spawn_child(child_argv, log_path);
    if (child < 0) {
        log_file_tail(log_path, 6);
        fail("cannot start bpf2socks");
    }

    if (!wait_for_child_port((int) bridge_port, 30000)) {
        log_file_tail(log_path, 6);
        fail("bpf2socks bridge did not listen on port %ld", bridge_port);
    }

    write_ready_file("root-bpf2socks.ready");
    log_msg("ready (bpf2socks)");
    monitor_app_child((pid_t) pid_value);

    cleanup_all();
    return 0;
}

static int cmd_run(int argc, char **argv) {
    if (argc < 10) {
        fprintf(stderr, "usage: %s run <socket> <tun> <cidr> <mtu> <uid> "
                        "<pid> <work> <dns> [ipv6] [dns6]\n", argv[0]);
        return 2;
    }

    const char *socket_name = argv[2];
    const char *tun_name = argv[3];
    const char *ipv4 = argv[4];
    const char *mtu_text = argv[5];
    const char *uid = argv[6];
    const char *pid_text = argv[7];
    const char *work = argv[8];
    const char *dns = argv[9];
    const char *ipv6 = argc > 10 ? argv[10] : "-";
    const char *dns6 = argc > 11 ? argv[11] : "-";

    g_scope = CLEAN_TUN;
    if (strcmp(ipv6, "-") == 0) {
        ipv6 = "";
    }
    if (strcmp(dns6, "-") == 0) {
        dns6 = "";
    }
    snprintf(g_work, sizeof(g_work), "%s", work);
    open_log();
    install_signals();

    long mtu_value;
    long uid_value;
    long pid_value;
    if (!parse_int(mtu_text, 1280, 65535, &mtu_value)) {
        fail("invalid MTU: %s", mtu_text);
    }
    /* Work-profile / multi-user app uids exceed 99999 (e.g. 1010403).
     * 2147483646 keeps app_uid + 1 inside signed 32-bit arithmetic. */
    if (!parse_int(uid, 1, 2147483646L, &uid_value)) {
        fail("invalid app uid: %s", uid);
    }
    if (!parse_int(pid_text, 2, 4194304, &pid_value)) {
        fail("invalid app pid: %s", pid_text);
    }
    if (!valid_cidr(ipv4, 4)) {
        fail("invalid IPv4 prefix: %s", ipv4);
    }
    if (ipv6[0] != '\0' && !valid_cidr(ipv6, 6)) {
        fail("invalid IPv6 prefix: %s", ipv6);
    }
    if (strlen(socket_name) < 2 || strlen(socket_name) > 100) {
        fail("invalid socket name");
    }
    if (strlen(tun_name) < 2 || strlen(tun_name) >= IFNAMSIZ) {
        fail("invalid tun name: %s", tun_name);
    }
    struct in_addr dns_addr;
    if (dns[0] != '\0' && inet_pton(AF_INET, dns, &dns_addr) != 1) {
        fail("invalid DNS address: %s", dns);
    }
    struct in6_addr dns6_addr;
    if (dns6[0] != '\0' && inet_pton(AF_INET6, dns6, &dns6_addr) != 1) {
        fail("invalid IPv6 DNS address: %s", dns6);
    }

    log_msg("starting tun=%s ipv4=%s mtu=%s uid=%s pid=%s dns=%s dns6=%s "
            "ipv6=%s",
            tun_name, ipv4, mtu_text, uid, pid_text, dns,
            dns6[0] != '\0' ? dns6 : "off",
            ipv6[0] != '\0' ? ipv6 : "off");

    /* Startup: remove rules left behind by any backend that was killed.
     * Load access control afterwards: cleanup consumes access-prefs, and the
     * new helper may only overwrite it once the old rules are gone. */
    cleanup_rules(CLEAN_ALL);
    load_access_config(uid);

    g_tun_fd = open_tun(tun_name);
    if (g_tun_fd < 0) {
        fail("cannot open /dev/net/tun: %s", strerror(errno));
    }
    configure_link(tun_name, ipv4, mtu_text, ipv6);

    char pid_path[PATH_MAX];
    snprintf(pid_path, sizeof(pid_path), "%s/root-tun.pid", g_work);
    FILE *pid_file = fopen(pid_path, "w");
    if (pid_file) {
        fprintf(pid_file, "%d\n", (int) getpid());
        fclose(pid_file);
        snprintf(g_pid_path, sizeof(g_pid_path), "%s", pid_path);
        g_pid_written = true;
    }

    int client = connect_abstract(socket_name);
    if (client < 0) {
        fail("cannot connect to app socket %s: %s", socket_name,
             strerror(errno));
    }
    bool sent = send_fd(client, g_tun_fd);
    close(client);
    if (!sent) {
        fail("cannot send tun descriptor: %s", strerror(errno));
    }
    log_msg("tun descriptor sent, waiting for core");

    if (!wait_for_go(30000)) {
        fail("timed out waiting for the core to start");
    }

    if (!install_routes(tun_name, ipv6, uid, dns, dns6)) {
        fail("cannot install or verify TUN capture rules; refusing to start");
    }

    char ready_path[PATH_MAX];
    snprintf(ready_path, sizeof(ready_path), "%s/root-tun.ready", g_work);
    FILE *ready = fopen(ready_path, "w");
    if (ready) {
        fclose(ready);
    }
    log_msg("ready on %s", tun_name);

    monitor_app((pid_t) pid_value);

    cleanup_all();
    return 0;
}

static int cmd_cleanup(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: %s cleanup <work> [tether]\n", argv[0]);
        return 2;
    }
    snprintf(g_work, sizeof(g_work), "%s", argv[2]);
    g_scope = argc > 3 && strcmp(argv[3], "tether") == 0 ? CLEAN_TETHER
                                                          : CLEAN_ALL;
    open_log();
    install_signals();
    cleanup_all();
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s run|cleanup ...\n", argv[0]);
        return 2;
    }
    if (strcmp(argv[1], "run") == 0) {
        return cmd_run(argc, argv);
    }
    if (strcmp(argv[1], "redir") == 0) {
        return cmd_redir(argc, argv);
    }
    if (strcmp(argv[1], "tproxy") == 0) {
        return cmd_tproxy(argc, argv);
    }
    if (strcmp(argv[1], "hybrid") == 0) {
        return cmd_hybrid(argc, argv);
    }
    if (strcmp(argv[1], "tether") == 0) {
        return cmd_tether(argc, argv);
    }
    if (strcmp(argv[1], "bpf2socks") == 0) {
        return cmd_bpf2socks(argc, argv);
    }
    if (strcmp(argv[1], "cleanup") == 0) {
        return cmd_cleanup(argc, argv);
    }
    fprintf(stderr, "unknown mode: %s\n", argv[1]);
    return 2;
}
