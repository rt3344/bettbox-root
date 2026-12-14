/*
 * Host regression for the tether route_localnet re-arm.
 *
 * Includes the helper source and drives the real /proc/net/dev scan and
 * sysctl writer against a temporary tree. The regression: an interface is
 * deleted when the hotspot/USB/Bluetooth link stops, taking its per-device
 * sysctl with it, and Android reuses the same name when the link starts
 * again. Remembering only the name left route_localnet at the kernel default,
 * so every DNS query DNATed to 127.0.0.1 was dropped until the helper was
 * restarted.
 *
 * No root, device or network is needed.
 */
#define main root_tun_helper_main
#include "../root-tun.c"
#undef main

static void test_fail(const char *what) {
    fprintf(stderr, "FAIL: %s\n", what);
    exit(1);
}

static void make_dir(const char *path) {
    if (mkdir(path, 0700) != 0 && errno != EEXIST) {
        perror(path);
        exit(1);
    }
}

static void write_text(const char *path, const char *text) {
    FILE *file = fopen(path, "w");
    if (file == NULL) {
        perror(path);
        exit(1);
    }
    fputs(text, file);
    fclose(file);
}

static int read_int(const char *path) {
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        return -1;
    }
    int value = -1;
    if (fscanf(file, "%d", &value) != 1) {
        value = -1;
    }
    fclose(file);
    return value;
}

static void expect_value(const char *label, const char *path, int want) {
    int got = read_int(path);
    if (got != want) {
        fprintf(stderr, "FAIL: %s: %s = %d, want %d\n", label, path, got,
                want);
        exit(1);
    }
}

int main(void) {
    char work[] = "/tmp/bettbox-tether-sysctl-XXXXXX";
    if (mkdtemp(work) == NULL) {
        perror("mkdtemp");
        return 1;
    }

    char conf[PATH_MAX];
    snprintf(conf, sizeof(conf), "%s/conf", work);
    make_dir(conf);
    snprintf(g_work, sizeof(g_work), "%s", work);

    char proc_net_dev[PATH_MAX];
    snprintf(proc_net_dev, sizeof(proc_net_dev), "%s/proc-net-dev", work);
    g_proc_net_dev = proc_net_dev;
    g_sysctl_conf = conf;

    char iface_dir[PATH_MAX];
    char sysctl[PATH_MAX];
    snprintf(iface_dir, sizeof(iface_dir), "%s/ap0", conf);
    make_dir(iface_dir);
    snprintf(sysctl, sizeof(sysctl), "%s/ap0/route_localnet", conf);
    write_text(sysctl, "0\n");

    /* lo/eth0 do not match a tether prefix and must be left alone. */
    write_text(proc_net_dev,
               "Inter-|   Receive |  Transmit\n"
               " face |bytes packets errs drop fifo frame compressed multicast|"
               "bytes packets errs drop fifo colls carrier compressed\n"
               "    lo: 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n"
               "  eth0: 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n"
               "   ap0: 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n");

    /* First scan arms the interface. */
    refresh_tether_sysctls();
    expect_value("initial scan", sysctl, 1);

    /* An already-armed interface stays armed (no rewrite surprises). */
    refresh_tether_sysctls();
    expect_value("repeat scan", sysctl, 1);

    char eth0_dir[PATH_MAX];
    snprintf(eth0_dir, sizeof(eth0_dir), "%s/eth0", conf);
    if (access(eth0_dir, F_OK) == 0) {
        test_fail("non-tether interface was touched");
    }

    /*
     * The netdev was deleted (its sysctl went with it) and re-created under
     * the same name: the value is back to the kernel default 0 and the next
     * scan must arm it again.
     */
    write_text(sysctl, "0\n");
    refresh_tether_sysctls();
    expect_value("re-created interface", sysctl, 1);

    /* A value that is not "1" (garbage read) is treated as unarmed. */
    write_text(sysctl, "nonsense\n");
    refresh_tether_sysctls();
    expect_value("unparsable value", sysctl, 1);

    /*
     * The netdev is gone but still listed in the scan (a race): arming fails
     * without crashing; the next scan after re-creation succeeds.
     */
    unlink(sysctl);
    rmdir(iface_dir);
    refresh_tether_sysctls();
    if (access(sysctl, F_OK) == 0) {
        test_fail("sysctl appeared for a missing netdev");
    }
    make_dir(iface_dir);
    write_text(sysctl, "0\n");
    refresh_tether_sysctls();
    expect_value("interface back after race", sysctl, 1);

    /* Cleanup restores the kernel default for every live tether interface. */
    restore_tether_sysctls();
    expect_value("cleanup", sysctl, 0);

    printf("test-tether-sysctl: all checks passed\n");
    return 0;
}
