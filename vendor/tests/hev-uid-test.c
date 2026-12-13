/*
 * Host regression tests for the hev UID/token helpers.
 *
 * Build and run through scripts/test-hev-tproxy.sh, which prepares the
 * patched upstream tree first. It tests the two failure-prone pieces of
 * the root.22 attribution patch without a device:
 *
 *   - hev_uid_token_load: exact 32 lowercase hex, whitespace trimming,
 *     rejection of malformed/short/long/missing input.
 *   - hev_uid_lookup: NETLINK_SOCK_DIAG lookup of the local owner for
 *     TCP/UDP IPv4 and IPv6 (including wildcard binds and IPv4-mapped)
 *     sockets.
 */

#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "hev-uid.h"

static int failures;

static void fail(const char *what)
{
    printf("FAIL: %s\n", what);
    failures++;
}

static void write_all(int fd, const char *buf, size_t len)
{
    while (len > 0) {
        ssize_t n = write(fd, buf, len);
        if (n < 0) {
            perror("write");
            exit(2);
        }
        buf += n;
        len -= (size_t)n;
    }
}

static void token_case(const char *name, const char *content, size_t len,
                       int want_ok, const char *want_out)
{
    char path[] = "/tmp/hev-token-XXXXXX";
    char out[64];
    int fd = mkstemp(path);
    int rc;

    if (fd < 0) {
        perror("mkstemp");
        exit(2);
    }
    write_all(fd, content, len);
    close(fd);

    memset(out, 'X', sizeof(out));
    rc = hev_uid_token_load(path, out, sizeof(out));
    unlink(path);

    if ((rc == 0) != want_ok) {
        printf("FAIL: token %s: rc=%d want_ok=%d\n", name, rc, want_ok);
        failures++;
        return;
    }
    if (want_ok && strcmp(out, want_out) != 0) {
        printf("FAIL: token %s: got '%s' want '%s'\n", name, out, want_out);
        failures++;
        return;
    }
    if (!want_ok && out[0] != '\0') {
        printf("FAIL: token %s: output not cleared on reject\n", name);
        failures++;
        return;
    }
    printf("ok: token %s\n", name);
}

static void token_missing_case(void)
{
    char out[64] = "junk";
    int rc = hev_uid_token_load("/tmp/hev-token-does-not-exist", out,
                                sizeof(out));
    if (rc == 0 || out[0] != '\0') {
        fail("token missing file");
        return;
    }
    printf("ok: token missing file\n");
}

static void token_small_buffer_case(void)
{
    char path[] = "/tmp/hev-token-XXXXXX";
    char out[32];
    const char *tok = "0123456789abcdef0123456789abcdef";
    int fd = mkstemp(path);
    int rc;

    if (fd < 0) {
        perror("mkstemp");
        exit(2);
    }
    write_all(fd, tok, strlen(tok));
    close(fd);

    rc = hev_uid_token_load(path, out, sizeof(out));
    unlink(path);
    if (rc == 0) {
        fail("token small buffer accepted");
        return;
    }
    printf("ok: token small buffer\n");
}

static int udp4_test(void)
{
    struct sockaddr_in addr;
    socklen_t len = sizeof(addr);
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    int uid;

    if (fd < 0) {
        perror("udp4 socket");
        return 1;
    }
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0 ||
        getsockname(fd, (struct sockaddr *)&addr, &len) < 0) {
        perror("udp4 bind");
        close(fd);
        return 1;
    }
    uid = hev_uid_lookup((struct sockaddr *)&addr, IPPROTO_UDP);
    printf("%s: udp4 port=%u uid=%d expected=%d\n",
           uid == (int)getuid() ? "ok" : "FAIL", ntohs(addr.sin_port), uid,
           (int)getuid());
    close(fd);
    return uid == (int)getuid() ? 0 : 1;
}

static int tcp4_test(void)
{
    struct sockaddr_in addr, peer;
    socklen_t len = sizeof(addr), plen = sizeof(peer);
    int srv = socket(AF_INET, SOCK_STREAM, 0);
    int cli, acc, uid, rc = 1;

    if (srv < 0) {
        perror("tcp4 socket");
        return 1;
    }
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(srv, (struct sockaddr *)&addr, sizeof(addr)) < 0 ||
        listen(srv, 1) < 0 || getsockname(srv, (struct sockaddr *)&addr, &len) < 0) {
        perror("tcp4 setup");
        close(srv);
        return 1;
    }
    cli = socket(AF_INET, SOCK_STREAM, 0);
    if (cli < 0 || connect(cli, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("tcp4 connect");
        close(cli);
        close(srv);
        return 1;
    }
    acc = accept(srv, (struct sockaddr *)&peer, &plen);
    if (acc < 0) {
        perror("tcp4 accept");
    } else {
        uid = hev_uid_lookup((struct sockaddr *)&peer, IPPROTO_TCP);
        printf("%s: tcp4 peer=%s:%u uid=%d expected=%d\n",
               uid == (int)getuid() ? "ok" : "FAIL", inet_ntoa(peer.sin_addr),
               ntohs(peer.sin_port), uid, (int)getuid());
        rc = uid == (int)getuid() ? 0 : 1;
        close(acc);
    }
    close(cli);
    close(srv);
    return rc;
}

static int udp4_wildcard_test(void)
{
    struct sockaddr_in bindaddr, recvaddr, src;
    socklen_t rlen = sizeof(recvaddr);
    socklen_t slen = sizeof(src);
    char sbuf[INET_ADDRSTRLEN];
    int fd, rfd, uid;
    char c = 'w';

    fd = socket(AF_INET, SOCK_DGRAM, 0);
    rfd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0 || rfd < 0) {
        perror("udp4 wildcard socket");
        if (fd >= 0)
            close(fd);
        if (rfd >= 0)
            close(rfd);
        return 1;
    }
    memset(&bindaddr, 0, sizeof(bindaddr));
    bindaddr.sin_family = AF_INET;
    bindaddr.sin_addr.s_addr = htonl(INADDR_ANY);
    memset(&recvaddr, 0, sizeof(recvaddr));
    recvaddr.sin_family = AF_INET;
    recvaddr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(fd, (struct sockaddr *)&bindaddr, sizeof(bindaddr)) < 0 ||
        bind(rfd, (struct sockaddr *)&recvaddr, sizeof(recvaddr)) < 0 ||
        getsockname(rfd, (struct sockaddr *)&recvaddr, &rlen) < 0 ||
        sendto(fd, &c, 1, 0, (struct sockaddr *)&recvaddr,
               sizeof(recvaddr)) < 0 ||
        recvfrom(rfd, &c, 1, 0, (struct sockaddr *)&src, &slen) < 0) {
        perror("udp4 wildcard io");
        close(fd);
        close(rfd);
        return 1;
    }
    uid = hev_uid_lookup((struct sockaddr *)&src, IPPROTO_UDP);
    inet_ntop(AF_INET, &src.sin_addr, sbuf, sizeof(sbuf));
    printf("%s: udp4 wildcard src=%s:%u uid=%d expected=%d\n",
           uid == (int)getuid() ? "ok" : "FAIL", sbuf, ntohs(src.sin_port),
           uid, (int)getuid());
    close(fd);
    close(rfd);
    return uid == (int)getuid() ? 0 : 1;
}

static int udp6_wildcard_test(void)
{
    struct sockaddr_in6 bindaddr, recvaddr, src;
    socklen_t rlen = sizeof(recvaddr);
    socklen_t slen = sizeof(src);
    char sbuf[INET6_ADDRSTRLEN];
    int fd, rfd, uid;
    char c = '6';

    fd = socket(AF_INET6, SOCK_DGRAM, 0);
    rfd = socket(AF_INET6, SOCK_DGRAM, 0);
    if (fd < 0 || rfd < 0) {
        printf("skip: udp6 wildcard socket unavailable (%s)\n",
               strerror(errno));
        if (fd >= 0)
            close(fd);
        if (rfd >= 0)
            close(rfd);
        return 0;
    }
    memset(&bindaddr, 0, sizeof(bindaddr));
    bindaddr.sin6_family = AF_INET6;
    bindaddr.sin6_addr = in6addr_any;
    memset(&recvaddr, 0, sizeof(recvaddr));
    recvaddr.sin6_family = AF_INET6;
    recvaddr.sin6_addr = in6addr_loopback;
    if (bind(fd, (struct sockaddr *)&bindaddr, sizeof(bindaddr)) < 0 ||
        bind(rfd, (struct sockaddr *)&recvaddr, sizeof(recvaddr)) < 0 ||
        getsockname(rfd, (struct sockaddr *)&recvaddr, &rlen) < 0 ||
        sendto(fd, &c, 1, 0, (struct sockaddr *)&recvaddr,
               sizeof(recvaddr)) < 0 ||
        recvfrom(rfd, &c, 1, 0, (struct sockaddr *)&src, &slen) < 0) {
        printf("skip: udp6 wildcard io unavailable (%s)\n", strerror(errno));
        close(fd);
        close(rfd);
        return 0;
    }
    uid = hev_uid_lookup((struct sockaddr *)&src, IPPROTO_UDP);
    inet_ntop(AF_INET6, &src.sin6_addr, sbuf, sizeof(sbuf));
    printf("%s: udp6 wildcard src=%s:%u uid=%d expected=%d\n",
           uid == (int)getuid() ? "ok" : "FAIL", sbuf, ntohs(src.sin6_port),
           uid, (int)getuid());
    close(fd);
    close(rfd);
    return uid == (int)getuid() ? 0 : 1;
}

static int udp6_mapped_wildcard_test(void)
{
    struct sockaddr_in6 bind6, mapped;
    struct sockaddr_in recv4, src4;
    socklen_t rlen = sizeof(recv4);
    socklen_t slen = sizeof(src4);
    char sbuf[INET6_ADDRSTRLEN];
    int fd, rfd, uid, zero = 0;
    char c = 'm';

    fd = socket(AF_INET6, SOCK_DGRAM, 0);
    rfd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0 || rfd < 0) {
        printf("skip: mapped wildcard socket unavailable (%s)\n",
               strerror(errno));
        if (fd >= 0)
            close(fd);
        if (rfd >= 0)
            close(rfd);
        return 0;
    }
    setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, &zero, sizeof(zero));
    memset(&bind6, 0, sizeof(bind6));
    bind6.sin6_family = AF_INET6;
    bind6.sin6_addr = in6addr_any;
    memset(&recv4, 0, sizeof(recv4));
    recv4.sin_family = AF_INET;
    recv4.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(fd, (struct sockaddr *)&bind6, sizeof(bind6)) < 0 ||
        bind(rfd, (struct sockaddr *)&recv4, sizeof(recv4)) < 0 ||
        getsockname(rfd, (struct sockaddr *)&recv4, &rlen) < 0 ||
        sendto(fd, &c, 1, 0, (struct sockaddr *)&recv4, sizeof(recv4)) < 0 ||
        recvfrom(rfd, &c, 1, 0, (struct sockaddr *)&src4, &slen) < 0) {
        printf("skip: mapped wildcard io unavailable (%s)\n", strerror(errno));
        close(fd);
        close(rfd);
        return 0;
    }
    /* TPROXY sees IPv4 datagrams arriving on its AF_INET6 socket as
     * ::ffff:a.b.c.d; present the same shape to the lookup. */
    memset(&mapped, 0, sizeof(mapped));
    mapped.sin6_family = AF_INET6;
    mapped.sin6_port = src4.sin_port;
    mapped.sin6_addr.s6_addr[10] = 0xff;
    mapped.sin6_addr.s6_addr[11] = 0xff;
    memcpy(&mapped.sin6_addr.s6_addr[12], &src4.sin_addr, 4);
    uid = hev_uid_lookup((struct sockaddr *)&mapped, IPPROTO_UDP);
    inet_ntop(AF_INET6, &mapped.sin6_addr, sbuf, sizeof(sbuf));
    printf("%s: udp6 mapped wildcard src=%s uid=%d expected=%d\n",
           uid == (int)getuid() ? "ok" : "FAIL", sbuf, uid, (int)getuid());
    close(fd);
    close(rfd);
    return uid == (int)getuid() ? 0 : 1;
}

static int udp6_test(void)
{
    struct sockaddr_in6 addr;
    socklen_t len = sizeof(addr);
    int fd = socket(AF_INET6, SOCK_DGRAM, 0);
    int uid;

    if (fd < 0) {
        printf("skip: udp6 socket unavailable (%s)\n", strerror(errno));
        return 0;
    }
    memset(&addr, 0, sizeof(addr));
    addr.sin6_family = AF_INET6;
    addr.sin6_addr = in6addr_loopback;
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0 ||
        getsockname(fd, (struct sockaddr *)&addr, &len) < 0) {
        printf("skip: udp6 bind unavailable (%s)\n", strerror(errno));
        close(fd);
        return 0;
    }
    uid = hev_uid_lookup((struct sockaddr *)&addr, IPPROTO_UDP);
    printf("%s: udp6 uid=%d expected=%d\n",
           uid == (int)getuid() ? "ok" : "FAIL", uid, (int)getuid());
    close(fd);
    return uid == (int)getuid() ? 0 : 1;
}

static int mapped_tcp_test(void)
{
    struct sockaddr_in6 addr6, peer6;
    struct sockaddr_in addr4;
    socklen_t len6 = sizeof(addr6), plen = sizeof(peer6);
    int srv, cli, acc, uid, zero = 0, rc = 1;
    char buf[64];

    srv = socket(AF_INET6, SOCK_STREAM, 0);
    if (srv < 0) {
        printf("skip: mapped tcp unavailable (%s)\n", strerror(errno));
        return 0;
    }
    setsockopt(srv, IPPROTO_IPV6, IPV6_V6ONLY, &zero, sizeof(zero));
    memset(&addr6, 0, sizeof(addr6));
    addr6.sin6_family = AF_INET6;
    addr6.sin6_addr = in6addr_any;
    if (bind(srv, (struct sockaddr *)&addr6, sizeof(addr6)) < 0 ||
        listen(srv, 1) < 0 || getsockname(srv, (struct sockaddr *)&addr6, &len6) < 0) {
        printf("skip: mapped tcp bind unavailable (%s)\n", strerror(errno));
        close(srv);
        return 0;
    }

    memset(&addr4, 0, sizeof(addr4));
    addr4.sin_family = AF_INET;
    addr4.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr4.sin_port = addr6.sin6_port;
    cli = socket(AF_INET, SOCK_STREAM, 0);
    if (cli < 0 || connect(cli, (struct sockaddr *)&addr4, sizeof(addr4)) < 0) {
        printf("skip: mapped tcp connect unavailable (%s)\n", strerror(errno));
        close(cli);
        close(srv);
        return 0;
    }
    acc = accept(srv, (struct sockaddr *)&peer6, &plen);
    if (acc < 0) {
        perror("mapped tcp accept");
    } else {
        uid = hev_uid_lookup((struct sockaddr *)&peer6, IPPROTO_TCP);
        inet_ntop(AF_INET6, &peer6.sin6_addr, buf, sizeof(buf));
        printf("%s: mapped tcp peer=%s uid=%d expected=%d\n",
               uid == (int)getuid() ? "ok" : "FAIL", buf, uid, (int)getuid());
        rc = uid == (int)getuid() ? 0 : 1;
        close(acc);
    }
    close(cli);
    close(srv);
    return rc;
}

int main(void)
{
    const char *tok = "0123456789abcdef0123456789abcdef";
    char padded[64];
    char upper[33];
    char longtok[34];

    printf("== token loader ==\n");
    token_case("exact", tok, strlen(tok), 1, tok);
    token_case("trailing newline", "0123456789abcdef0123456789abcdef\n",
               33, 1, tok);
    snprintf(padded, sizeof(padded), " \t%s\r\n", tok);
    token_case("padded whitespace", padded, strlen(padded), 1, tok);
    snprintf(upper, sizeof(upper), "0123456789ABCDEF0123456789ABCDEF");
    token_case("uppercase", upper, strlen(upper), 0, NULL);
    token_case("31 chars", "0123456789abcdef0123456789abcde", 31, 0, NULL);
    snprintf(longtok, sizeof(longtok), "%s0", tok);
    token_case("33 hex chars", longtok, strlen(longtok), 0, NULL);
    token_case("non-hex", "g123456789abcdef0123456789abcdef", 32, 0, NULL);
    token_case("empty", "", 0, 0, NULL);
    token_case("trailing junk", "0123456789abcdef0123456789abcdefx", 33, 0,
               NULL);
    token_missing_case();
    token_small_buffer_case();

    printf("== uid lookup ==\n");
    failures += udp4_test();
    failures += udp4_wildcard_test();
    failures += tcp4_test();
    failures += udp6_test();
    failures += udp6_wildcard_test();
    failures += udp6_mapped_wildcard_test();
    failures += mapped_tcp_test();

    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all hev UID/token tests passed\n");
    return 0;
}
