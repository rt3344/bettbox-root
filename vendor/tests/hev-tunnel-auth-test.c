/*
 * Host regression tests for the TUN2SOCKS UID auth formatter.
 *
 * The patched hev-socks5-tunnel turns a resolved UID plus the root helper's
 * per-run token into the SOCKS5 credentials the core accepts on loopback.
 * The formatting is pure, so it is tested without a device or the NDK:
 *
 *   - exact "uid:<n>:<token>" username and token password,
 *   - rejection of uid 0, malformed/uppercase/short/long tokens and
 *     buffers that are too small,
 *   - both outputs are cleared on every rejection so a stale credential
 *     can never be reused.
 */

#include <stdio.h>
#include <string.h>

#include "hev-uid-auth.h"

static int failures;

static void expect_ok(const char *name, unsigned int uid, const char *token)
{
    char user[64];
    char pass[33];
    char want[64];
    int rc;

    snprintf(want, sizeof(want), "uid:%u:%s", uid, token);
    memset(user, 'X', sizeof(user));
    memset(pass, 'X', sizeof(pass));
    rc = hev_uid_auth_format(uid, token, user, sizeof(user), pass,
                             sizeof(pass));
    if (rc != 0) {
        printf("FAIL: %s: rc=%d\n", name, rc);
        failures++;
        return;
    }
    if (strcmp(user, want) != 0) {
        printf("FAIL: %s: user='%s' want '%s'\n", name, user, want);
        failures++;
        return;
    }
    if (strcmp(pass, token) != 0) {
        printf("FAIL: %s: pass='%s' want '%s'\n", name, pass, token);
        failures++;
        return;
    }
    printf("ok: %s\n", name);
}

static void expect_fail(const char *name, unsigned int uid, const char *token,
                        size_t user_size, size_t pass_size)
{
    char user[64];
    char pass[33];

    memset(user, 'X', sizeof(user));
    memset(pass, 'X', sizeof(pass));
    if (hev_uid_auth_format(uid, token, user, user_size, pass, pass_size) == 0) {
        printf("FAIL: %s: accepted\n", name);
        failures++;
        return;
    }
    if ((user_size > 0 && user[0] != '\0') ||
        (pass_size > 0 && pass[0] != '\0')) {
        printf("FAIL: %s: output not cleared on reject\n", name);
        failures++;
        return;
    }
    printf("ok: %s\n", name);
}

int main(void)
{
    const char *token = "0123456789abcdef0123456789abcdef";

    printf("== uid auth format ==\n");
    expect_ok("uid 1001", 1001, token);
    expect_ok("uid 1", 1, token);
    expect_ok("uid 2147483647", 2147483647U, token);

    expect_fail("uid 0", 0, token, 64, 33);
    expect_fail("uppercase token", 1001,
                "0123456789ABCDEF0123456789ABCDEF", 64, 33);
    expect_fail("short token", 1001, "0123456789abcdef0123456789abcde", 64,
                33);
    expect_fail("long token", 1001, "0123456789abcdef0123456789abcdef0", 64,
                33);
    expect_fail("non-hex token", 1001,
                "g123456789abcdef0123456789abcdef", 64, 33);
    expect_fail("empty token", 1001, "", 64, 33);
    expect_fail("null token", 1001, NULL, 64, 33);
    expect_fail("small user buffer", 1001, token, 40, 33);
    expect_fail("small pass buffer", 1001, token, 64, 32);

    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all hev TUN2SOCKS UID auth tests passed\n");
    return 0;
}
