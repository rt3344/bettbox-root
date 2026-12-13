# Vendored root-mode CLI helpers

All three files are ELF aarch64 PIE executables for Android API 26. They are
committed under `vendor/` because the upstream Bettbox source tree does not
ship them and the Android build needs them in `jniLibs` (that directory is
gitignored upstream).

## hev-socks5-tunnel

`arm64-v8a/libhev-socks5-tunnel-cli.so` is cross-compiled from
https://github.com/heiher/hev-socks5-tunnel at release 2.21.0
(`74a76b9eca60f34b72f333f8664d353a0c9adf20`; submodules: core
`d9c3901151692cd890f4a441f84d7c9cdb84540a`, hev-task-system `9d9ecaed`,
lwIP `8115cd61`, yaml `0c82efd1`), using the Android NDK r30
(`30.0.16248370`) `aarch64-linux-android26-clang`, then stripped. The source
is MIT licensed; see the repository's `LICENSE`.

The binary carries a local modification,
`vendor/patches/hev-socks5-tunnel-uid-auth.patch`: when the
`socks5.uid-token-file` config option names the root helper's per-run token,
each TCP connection and UDP association looks up the UID that owns the
original client socket through `NETLINK_SOCK_DIAG` and authenticates with
`uid:<n>:<token>`. IPv4 packet sources are also retried as IPv4-mapped
`AF_INET6`, so dual-stack sockets are attributed too. A missing, malformed
or unreadable token simply leaves sessions unattributed instead of aborting
the proxy. The patch is released under the same MIT terms as the upstream
source.

The vendored binary (259,016 bytes) has sha256
`09376ab2e308f38c09947c42e056340f627a109c9b2cc72fbf6a8a0f0de457d9`
(GNU build-id `263679f3…`). It can be rebuilt with
`scripts/build-hev-tunnel.sh`: the script clones
`https://github.com/heiher/hev-socks5-tunnel` at
`74a76b9eca60f34b72f333f8664d353a0c9adf20` with the submodules pinned above,
applies the patch, and builds `arm64-v8a` for `android-26` with NDK r30
(`30.0.16248370`). A fresh build is byte-identical except for the 20-byte
GNU build-id note; after removing that note the sha256 is
`caec8c60143bd9947549a26c14a4fb472aa34c4f571b2757c44b8f46d6a5df7f`,
which the script checks. Pass `--install` to replace the vendored file.
`scripts/test-hev-tunnel.sh` prepares the patched tree and runs the host
UID/token tests, including the `uid:<n>:<token>` formatter.

## hev-socks5-tproxy

`arm64-v8a/libhev-socks5-tproxy-cli.so` is cross-compiled from
https://github.com/heiher/hev-socks5-tproxy at commit
`6533b3dc216c0e751e7bad336834bb93de04a182` (submodules: core
`d9c3901151692cd890f4a441f84d7c9cdb84540a`, hev-task-system `9d9ecaed`,
yaml `0c82efd1`), using the Android NDK r29 (`29.0.14206865`)
`aarch64-linux-android26-clang` and `llvm-strip`. The source is MIT
licensed; see the repository's `LICENSE`.

The binary carries a local modification, split across
`vendor/patches/hev-tproxy-uid-auth.patch` (the parent tree) and
`vendor/patches/hev-tproxy-uid-auth-core.patch` (the `src/core` submodule):
when the `socks5.uid-token-file` config option names the root helper's
per-run token, each TCP connection and UDP association looks up the UID
that owns the original client socket through `NETLINK_SOCK_DIAG` and
authenticates with `uid:<n>:<token>`. The UDP relay socket is bound before
the ASSOCIATE request and its port is written into the request, so the
core can keep the username for every datagram. Wildcard-bound UDP sockets
and IPv4-mapped dual-stack sockets are resolved too: an unconnected
wildcard socket is used only when no exact address match exists, and a
`::ffff:` source is looked up as IPv4 first, then as `AF_INET6`.
Attribution is best-effort: an unresolved UID or unreadable token simply
leaves that session unattributed. The patch is released under the same MIT
terms as the upstream source.

The vendored binary (208,712 bytes) has sha256
`7b4348dcffe465b6040b945263c238a5d3f5b83b36deebcdd8385f0930104256`
(GNU build-id `48f617e4…`). `scripts/test-hev-tproxy.sh` compiles the host
regression tests against the patched tree. It can be rebuilt with
`scripts/build-hev-tproxy.sh`: the script clones
`https://github.com/heiher/hev-socks5-tproxy` at
`6533b3dc216c0e751e7bad336834bb93de04a182` with `src/core`
`d9c3901151692cd890f4a441f84d7c9cdb84540a`, applies both patches, and
builds `arm64-v8a` for `android-26` with NDK r29
(`29.0.14206865`). A fresh build is byte-identical except for the
20-byte GNU build-id note; after removing that note the sha256 is
`d92fe0e2a09fcb1a4d48d2563c0b368b0d93ded23194fea269d94d545eea4ddb`,
which the script checks. Pass `--install` to replace the vendored file.

## bpf2socks

`arm64-v8a/libbpf2socks.so` is cross-compiled from
https://github.com/Asterisk4Magisk/bpf2socks at commit
`2515e9af9f122b7953a943acd7cd4f9fbf0eadd3` with
`make android ABI=arm64-v8a ANDROID_API=26` and NDK r28.2.13676358, then
stripped with `llvm-strip`. The source is GPL-3.0 licensed; see the
repository's `LICENSE`.

The binary carries a local modification, `vendor/patches/bpf2socks-uid-auth.patch`:
the optional `socksUidAuth` config field makes the SOCKS5 client authenticate
with a `uid:<numeric-uid>` username. When `socksUidToken` is also set (the
root helper writes a fresh 128-bit token on every start), the username becomes
`uid:<numeric-uid>:<token>` and the core only honours the UID claim when the
token matches the app-private token file. For UDP the patch also binds the
relay socket before the ASSOCIATE request and names that port, so datagrams
from the same port keep the username and the core can attribute them to the
app. The patch is released under the same GPL-3.0 terms as the upstream
source.

If you redistribute an APK built from this repository, keep this notice and
provide the corresponding source (or a written offer) for the GPL-3.0
components as required by that license. The rest of the patch stack remains
under Bettbox's license.
