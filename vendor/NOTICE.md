# Vendored root-mode CLI helpers

All nine files are ELF PIE executables for Android API 26, one set per ABI
under `arm64-v8a/`, `armeabi-v7a/` and `x86_64/`. They are committed under
`vendor/` because the upstream Bettbox source tree does not ship them and the
Android build needs them in `jniLibs` (that directory is gitignored upstream).
The arm64/armeabi-v7a/x86_64 split APKs and the universal APK all package
their matching helper set.

`scripts/build.sh` compiles the fourth helper, `libbettbox-root-tunfd.so`,
from `helper/root-tun.c` for every selected ABI at build time.

## hev-socks5-tunnel

`<abi>/libhev-socks5-tunnel-cli.so` is cross-compiled from
https://github.com/heiher/hev-socks5-tunnel at release 2.21.0
(`74a76b9eca60f34b72f333f8664d353a0c9adf20`; submodules: core
`d9c3901151692cd890f4a441f84d7c9cdb84540a`, hev-task-system `9d9ecaed`,
lwIP `8115cd61`, yaml `0c82efd1`), using Android NDK r30
(`30.0.16248370`) with `APP_ABI=<abi> APP_PLATFORM=android-26`, then
stripped. The source is MIT licensed; see the repository's `LICENSE`.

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

| ABI | bytes | sha256 | sha256 without build-id |
|-----|-------|--------|-------------------------|
| arm64-v8a | 259016 | `09376ab2e308f38c09947c42e056340f627a109c9b2cc72fbf6a8a0f0de457d9` | `caec8c60143bd9947549a26c14a4fb472aa34c4f571b2757c44b8f46d6a5df7f` |
| armeabi-v7a | 175848 | `1a7d35c4e587bc8b73ae3cd3dd4cd812ddd794a7937ef350edc3a305276b51bb` | `d2134c19e38272e06ca6cdc2f9adbfc862b97dd3186baaa563a89329bb14e890` |
| x86_64 | 257520 | `1e91e523fc11ed6019580382b7337e99a0141fd66e31347e1d157a609a795acc` | `587c3e4ed4735ab1f51d6ea149add90756a421d1d2f99f08e9bcaeff9de4876a` |

It can be rebuilt with `scripts/build-hev-tunnel.sh`: the script clones
`https://github.com/heiher/hev-socks5-tunnel` at
`74a76b9eca60f34b72f333f8664d353a0c9adf20` with the submodules pinned above,
applies the patch, and builds the ABI selected by `HEV_ABI` for `android-26`
with NDK r30 (`30.0.16248370`). A fresh build is byte-identical except for
the 20-byte GNU build-id note; after removing that note the script checks the
normalized sha256 above. Pass `--install` to replace the vendored file.
`scripts/test-hev-tunnel.sh` prepares the patched tree and runs the host
UID/token tests, including the `uid:<n>:<token>` formatter.

## hev-socks5-tproxy

`<abi>/libhev-socks5-tproxy-cli.so` is cross-compiled from
https://github.com/heiher/hev-socks5-tproxy at commit
`6533b3dc216c0e751e7bad336834bb93de04a182` (submodules: core
`d9c3901151692cd890f4a441f84d7c9cdb84540a`, hev-task-system `9d9ecaed`,
yaml `0c82efd1`), using Android NDK r29 (`29.0.14206865`) with
`APP_ABI=<abi> APP_PLATFORM=android-26` and `llvm-strip`. The source is MIT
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

| ABI | bytes | sha256 | sha256 without build-id |
|-----|-------|--------|-------------------------|
| arm64-v8a | 152584 | `5fbb5c3d8f95198842d9ccd69020b60bae5675781a6bd3cbc4e095799d36efa4` | `5c94d6a74354d1582f6a4e7284e35d59526243f0c042edbc9b1ef9685444da53` |
| armeabi-v7a | 103848 | `adfa5563d7aa5dc189dadb481ef59319c40c091f35d8fb9d4daf4c654d4862c8` | `8677e5195fe3ca52b205fe92fc1569749e4839b7e2e48b29353c1af98ceee814` |
| x86_64 | 156784 | `8e09517b0234d174e13007f974211ebe434d3b90a11fa4b06bd9c875f26e5290` | `7187f4f50b3d0ad1044aa6c14ec0681b144e1718699261dcf77a63088ea9b5d3` |

`scripts/test-hev-tproxy.sh` compiles the host regression tests against the
patched tree. Each binary can be rebuilt with `scripts/build-hev-tproxy.sh`
for `HEV_ABI=<abi>`: the script clones
`https://github.com/heiher/hev-socks5-tproxy` at
`6533b3dc216c0e751e7bad336834bb93de04a182` with `src/core`
`d9c3901151692cd890f4a441f84d7c9cdb84540a`, applies all three patches, and
builds `android-26` with NDK r29 (`29.0.14206865`). A fresh build is
byte-identical except for the 20-byte GNU build-id note; after removing that
note the script checks the normalized sha256 above. Pass `--install` to
replace the vendored file. The script also requires PIE with a nonzero entry
and `PT_INTERP`, since the root helper execs it directly.

## bpf2socks

`<abi>/libbpf2socks.so` is cross-compiled from
https://github.com/Asterisk4Magisk/bpf2socks at commit
`2515e9af9f122b7953a943acd7cd4f9fbf0eadd3` with
`make android ABI=<abi> ANDROID_API=26` and NDK r28.2.13676358 (arm64-v8a)
or NDK r29.0.14206865 (armeabi-v7a, x86_64), then stripped with
`llvm-strip`. The source is GPL-3.0 licensed; see the repository's
`LICENSE`.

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

| ABI | bytes | sha256 |
|-----|-------|--------|
| arm64-v8a | 274168 | `06473025ceb2044fab8062b369dde565e7e4776260e8486af6f579a3bb3b6e79` |
| armeabi-v7a | 257012 | `ccfd3352181c0945b4d233ca3b596812e3a1d023fd5caaf70dbc306e4e1f44b4` |
| x86_64 | 278136 | `0ba6b6c79b31d48e9c11e08054010a74002b7101a28855191af79bc49f16e20f` |

If you redistribute an APK built from this repository, keep this notice and
provide the corresponding source (or a written offer) for the GPL-3.0
components as required by that license. The rest of the patch stack remains
under Bettbox's license.
