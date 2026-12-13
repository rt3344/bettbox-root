/*
 * Host regression for stale TPROXY listener recovery.
 *
 * Includes the helper source and drives the real pid-file marker check and
 * the /proc sweep against child processes whose argv[0] is the installed
 * listener path. No root, device or network is needed.
 */
#define main root_tun_helper_main
#include "../root-tun.c"
#undef main

static void reap_children(int signal_number) {
    (void) signal_number;
    int status;
    while (waitpid(-1, &status, WNOHANG) > 0) {
    }
}

static bool process_alive(pid_t pid) {
    return kill(pid, 0) == 0 || errno != ESRCH;
}

static pid_t spawn_with_argv0(const char *argv0) {
    pid_t pid = fork();
    if (pid < 0) {
        return -1;
    }
    if (pid == 0) {
        execl("/bin/sleep", argv0, "60", (char *) NULL);
        _exit(127);
    }
    for (int attempt = 0; attempt < 100; attempt++) {
        char path[64];
        snprintf(path, sizeof(path), "/proc/%d/cmdline", (int) pid);
        FILE *file = fopen(path, "r");
        if (file != NULL) {
            char buffer[PATH_MAX];
            size_t n = fread(buffer, 1, sizeof(buffer) - 1, file);
            fclose(file);
            if (n > 0 && strncmp(buffer, argv0, strlen(argv0)) == 0) {
                return pid;
            }
        }
        sleep_ms(20);
    }
    kill(pid, SIGKILL);
    return -1;
}

int main(void) {
    char work[] = "/tmp/bettbox-stale-XXXXXX";
    if (mkdtemp(work) == NULL) {
        perror("mkdtemp");
        return 1;
    }
    snprintf(g_work, sizeof(g_work), "%s", work);
    signal(SIGCHLD, reap_children);

    const char *binary = "/data/local/tmp/bettbox-hev-tproxy";
    char pid_path[PATH_MAX];
    snprintf(pid_path, sizeof(pid_path), "%s/root-tproxy-child.pid", work);

    /* 1. A pid file whose process still has the installed argv[0] must be
     *    accepted by the marker check. The old "hev-socks5-tproxy" marker
     *    never matched and the listener survived. */
    pid_t recorded = spawn_with_argv0(binary);
    if (recorded <= 0) {
        fprintf(stderr, "stale-listener-test: cannot spawn recorded child\n");
        return 1;
    }
    FILE *pid_file = fopen(pid_path, "w");
    if (pid_file == NULL) {
        perror(pid_path);
        return 1;
    }
    fprintf(pid_file, "%d\n", (int) recorded);
    fclose(pid_file);
    kill_pid_file(pid_path, TPROXY_CHILD_MARKER);
    if (process_alive(recorded)) {
        fprintf(stderr, "stale-listener-test: marker did not kill pid %d\n",
                (int) recorded);
        kill(recorded, SIGKILL);
        return 1;
    }
    unlink(pid_path);

    /* 2. Without a pid file, the /proc sweep by argv[0] must still reap the
     *    orphan so the next child can bind 7895. */
    pid_t orphan = spawn_with_argv0(binary);
    if (orphan <= 0) {
        fprintf(stderr, "stale-listener-test: cannot spawn orphan\n");
        return 1;
    }
    if (kill_stale_binary(binary) < 1) {
        fprintf(stderr, "stale-listener-test: sweep found no listener\n");
        kill(orphan, SIGKILL);
        return 1;
    }
    if (process_alive(orphan)) {
        fprintf(stderr, "stale-listener-test: sweep did not kill %d\n",
                (int) orphan);
        kill(orphan, SIGKILL);
        return 1;
    }

    /* 3. An unrelated argv[0] must survive the same sweep. */
    pid_t unrelated = spawn_with_argv0("/bin/sleep");
    if (unrelated <= 0) {
        fprintf(stderr, "stale-listener-test: cannot spawn control child\n");
        return 1;
    }
    kill_stale_binary(binary);
    if (!process_alive(unrelated)) {
        fprintf(stderr, "stale-listener-test: sweep killed unrelated pid %d\n",
                (int) unrelated);
        return 1;
    }
    kill(unrelated, SIGTERM);

    unlink(pid_path);
    rmdir(work);
    printf("stale-listener-test: all checks passed\n");
    return 0;
}
