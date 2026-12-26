# Bettbox root line — durable copy

This directory is the durable `BettboxRoot` build repo. It was reconstructed on
2026-12-11 and became the source of truth on 2026-12-12 after the CI runner
reset wiped `/home/runner/work/targets/BettboxRoot`. Delivery builds moved to
GitHub Actions on 2026-12-14; the local flow below still works as a fallback.

On 2026-12-13 the repo moved back to
`/home/runner/work/targets/BettboxRoot` and was put under git; the old path
`/home/runner/.config/opencode/bettbox-root` is a symlink to it. Every delivery
gets a commit and an annotated `root.N` tag; see `VERSIONS.md` for the version
rules and patch index, and `history/` for the 28 pre-import source commits.
`work/` and `dist/` are rebuildable and stay untracked.

- Build location (2026-12-14; mirror rotated 2026-12-15 and again later):
  delivery APKs are built by GitHub Actions in the public `bettbox-root` CI
  mirror (`.github/workflows/build.yml`). The original `Good-Day857` account
  was suspended by GitHub on 2026-12-15 and its repositories disappeared; the
  mirror was recreated as `Hi0721yep/bettbox-root` for the root.93 release,
  then as `rt3344/bettbox-root` after the runner account rotated again. Treat
  the account-specific URL as transient; the durable source is this local
  repo. Public-repo runners are free, so the schedule does not consume
  private-repo minutes. Dispatch with `tag=v1.20.5` (or a prerelease such as
  `tag=v1.20.5-pre2`) and `root_rev=<n>`; the run applies `patches/0001-…`
  to a clean upstream checkout, runs host and source-tree regressions, builds
  and verifies all 8 upstream Android matrix APKs, and publishes the
  `root-<tag>-r<n>` release with those APKs, their `.sha256` sidecars and
  `sha256sums.txt` (marking it `--prerelease` when upstream is a prerelease).
  The 30-minute schedule follows the newest published upstream release,
  including prereleases, reuses the current patch revision `root.N` (only the
  upstream version in front changes on an upstream release), and skips an
  upstream tag that already has a release.
  Required repo secrets: `ANDROID_KEYSTORE_BASE64`,
  `ANDROID_KEYSTORE_PASSWORD`, `ANDROID_KEY_ALIAS`, `ANDROID_KEY_PASSWORD`
  (the independent release key described below; missing any of them fails
  the build). Telegram delivery stays manual: download the release, re-run
  `verify-apk.sh` on the APKs to deliver, send files individually (Bot API
  caps one document at 50 MiB), then record sizes/hashes here and tag
  `root.N`. Runner notes learned on root.58: do not use
  `android-actions/setup-android` (it still tries to install the retired
  `tools` package), and pass `GH_REPO` to `gh release` calls in `check`
  because that job has no checkout. root.103 removed the slim build; each
  matrix job now builds exactly one variant.

- `patches/0001-root-root-mode-patch-stack.patch` is a single cumulative
  patch (TUN(ROOT) + TUN2SOCKS + REDIRECT + the uidrange capture fix).
  `patches/0002-root-fakeip-dns-hijack.patch` is the root.4 fake-IP fix
  (DNS gating + `:15353`, TUN2SOCKS DNS DNAT, TUN IPv6 DNS, unique TUN
  names). `patches/0003-root-resolve-process-owner.patch` is the root.5
  process-lookup fix. The full 72-patch stack (0001–0088) is based on
  appshubcc/Bettbox v1.20.6 (`95850991`) and verified with
  `git am --3way` on a clean v1.20.6 tree; it was previously verified on
  v1.20.5-pre2 (`0574c713`) and v1.20.5 stable (`1424c808`).
- `helper/root-tun.c` is compiled by `scripts/build.sh` into
  `libbettbox-root-tunfd.so` for each selected ABI.
- `vendor/<abi>/libhev-socks5-tunnel-cli.so`, `libhev-socks5-tproxy-cli.so`
  and `libbpf2socks.so` are the vendored helpers for `arm64-v8a`,
  `armeabi-v7a` and `x86_64`; the universal APK packages all three sets.
- CI builds the complete upstream Android matrix (8 variants: `android` and
  `android-standard` × `arm64-v8a`, `armeabi-v7a`, `x86_64`, `universal`)
  in separate jobs. root.103 removed the arm64 slim package and its build
  step; APK names follow upstream with the root revision segment:
  `Bettbox-<version>-root.<N>-android[-standard]-<abi>.apk`; the release
  also carries the per-APK `.sha256` sidecars and a `sha256sums.txt`.
- Signing: root.103 switched from the old debug key (cert SHA-256
  `857b5056…1278b9`) to an independent 4096-bit RSA release key
  (alias `bettbox-release`, certificate SHA-256
  `d7602d9794a27dc7a7b0a7eec20f3a1099930d0dae5b3864f7385d621ba8201d`,
  valid until 2054-05-12). The local keystore and password live outside the
  repository under `~/.config/bettbox-release/`; the CI mirror stores them
  only in the four `ANDROID_*` repository secrets. The private key and
  password must never be committed or printed. `scripts/build.sh` and
  `android/app/build.gradle.kts` have no debug-signing fallback: release
  builds fail when any secret/keystore input is missing, and
  `scripts/verify-apk.sh` rejects any certificate other than the release
  certificate above. Because the certificate changed, `root.102` and older
  builds cannot be upgraded in place; users must uninstall them first and
  lose the app's local data.
- Build:
  ```
  export PATH=/home/runner/tools/flutter-sdk/bin:$PATH \
    JAVA_HOME=/usr/lib/jvm/temurin-21-jdk-amd64 \
    ANDROID_HOME=/usr/local/lib/android/sdk \
    ANDROID_NDK=/usr/local/lib/android/sdk/ndk/28.2.13676358 \
    ANDROID_KEYSTORE_BASE64="$(base64 -w0 ~/.config/bettbox-release/bettbox-release.jks)" \
    ANDROID_KEYSTORE_PASSWORD="$(cat ~/.config/bettbox-release/keystore.password)" \
    ANDROID_KEY_ALIAS=bettbox-release \
    ANDROID_KEY_PASSWORD="$(cat ~/.config/bettbox-release/keystore.password)"
  ROOT_REV=103 TAG=v1.20.5-pre2 CORE_VERSION=1.20.5-pre2 \
    WORK=$PWD/work/Bettbox-v1.20.5-pre2 DIST=$PWD/dist bash scripts/build.sh
  ```
  Flutter must be 3.47.9 (Dart 3.13.7).
  Note: the `ANDROID_KEYSTORE_*` injection block writes `android/local.properties`
  (fixed 2026-12-11; earlier it wrote the repo-root file, so it was ignored).
  It also removes its own `storePassword`/`keyAlias`/`keyPassword` lines and
  starts on a fresh line (fixed 2026-12-14; Flutter can leave the file without
  a trailing newline, so a blind append glued `storePassword` onto the old
  value and Gradle rejected the keystore password).
- Patch stack: `scripts/build.sh` stores the sha256 of `patches/*.patch` in
  `.git/bettbox-root-applied` and resets the WORK tree to the upstream tag
  when the hash changes. A reused root.3 checkout can therefore not silently
  build root.4 while missing `patches/0002-…`.
- Kotlin note: `RootPlugin.stop()` is a suspend function. Never call it
  inside `GlobalState.runLock.withLock { ... }`; the Kotlin 2.x compiler
  rejects the suspend point ("inside a critical section"). From such a
  non-suspending path use `RootPlugin.stopAsync()`; `RootPlugin.start()`
  joins the pending job before installing new rules.
- Telegram size: root.103 removed `scripts/slim-apk.sh`; the regular
  arm64-v8a matrix APK is ~49 MiB and fits the Bot API 50 MiB single-document
  limit, while `standard` (~57 MiB) and `universal` (~115 MiB) exceed it.
  Historical slim details for root.102 and earlier remain in their sections
  below. Send multiple files one at a time, never as a media group.
- Durability: `work/` is a disposable upstream checkout (~1.9 GB after a
  build). It is removed from the durable copy after delivery and recreated
  by `scripts/build.sh`; only `dist/` (artifacts) and the source of truth
  here are kept.
- Delivered APKs (2026-12-11):
  - full: `Bettbox-1.20.4-root.3-arm64-v8a.apk`, 54911606 bytes,
    sha256 42c00e6315ff6d55f20aaf4cb32a278f5b2d61161c11c8cbda04d62a22978084
  - sent via Telegram (bot 50 MB limit): the same APK with unused
    `lib/armeabi-v7a` and `lib/x86_64` removed, re-zipaligned with
    `zipalign -P 16 -f 4`, re-signed with the debug key
    (`apksigner sign --ks ~/.config/.android/debug.keystore --ks-pass
    pass:android --ks-key-alias androiddebugkey`), 50509407 bytes,
    sha256 eb7e53819f170986328b89409b8bd8c12f04441171522c75548872fa7a799e73,
    v2+v3 signature, cert SHA-256 857b5056…1278b9.
  - identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.3`,
    versionCode `2026120904`; `assets/root/tun2socks.sh` and
    `libbettbox-root-tunfd.so` both contain the split `uidrange` rules.

## root.4 — fake-IP fix (2026-12-11)

Root cause from `20261211-171610-...-Bettbox_2026-12-12.log`:

- The core could not bind its DNS listener: `listen tcp 0.0.0.0:1053:
  bind: address already in use` (official Bettbox or a stale root core).
- root.3 still reported `dns.listen` as usable, so REDIRECT/TUN2SOCKS
  DNATed :53 to :1053. DNS was answered by the *other* process (real IPs),
  so fake-IP never applied even though TCP capture and process matching
  worked.
- The fixed-name TUN interface caused `cannot open /dev/net/tun: Device or
  resource busy` after restart.

Changes (patch `0002-root-fakeip-dns-hijack.patch`, commit d473ade):

- `core/patch.go`: Android DNS listen defaults to `127.0.0.1:15353` when
  empty; the stock `0.0.0.0:1053` / `127.0.0.1:1053` moves to `:15353`.
- `core/Clash.Meta/dns/server.go` + `core/lib_android.go`:
  `IsServerRunning()`; `getDnsListen()` returns empty unless DNS is enabled
  and at least one listener actually bound, so helpers skip the :53 DNAT
  instead of black-holing DNS.
- `android/.../tun2socks.sh`: `BETTBOX_T2S_DNS` nat OUTPUT chain DNATs
  UDP/TCP :53 to the core DNS listener, excluding app UID/root/loopback.
- `core/tun/tun.go` + `core/state/state.go`: TUN (ROOT) also hijacks IPv6
  :53 to `fdfe:dcba:9876::2`; helper installs the same DNAT for family 6.
- `RootPlugin.kt`: unique `bbt2s…` / `bbtun…` interface names;
  `waitForDnsListen()` before installing the hijack; logs the handoff.
- Tests: `go test ./...` under `core` passes; `go test ./dns` passes when
  run alone (`TestDoQCancelKeepsConnection` is timing-flaky in the full
  package run, unrelated).

Delivered APK (2026-12-11):

- full: `Bettbox-1.20.4-root.4-arm64-v8a.apk`, 54912730 bytes,
  sha256 89009bb3fa3c82e2940ff6c1533e39aaf090734de1d993dfa58841cf5de0c2e6
- slim (sent): `Bettbox-1.20.4-root.4-arm64-v8a-slim.apk`, 50509407 bytes,
  sha256 ecad11d73d241d7b2abe39a3aaf5156009018d2b3d1d730f396a5f4c487b81ec,
  v2+v3 signature, cert SHA-256 857b5056…1278b9, 16 KB aligned,
  native-code only `arm64-v8a`.
- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.4`,
  versionCode `2026120905`; `libbettbox-root-tunfd.so` contains the `dns6`
  and `BETTBOX_T2S_DNS` changes, `libmeta.so` contains
  `127.0.0.1:15353`.

### How to verify root.4 on device

- Core log must show `DNS server(UDP) listening at: …:15353` (or a custom
  non-stock port). A restart loop with `0.0.0.0:1053: bind: address already
  in use` means an older core is still running.
- TUN2SOCKS: `iptables -t nat -L BETTBOX_T2S_DNS -n -v` has
  `udp/tcp dpt:53 DNAT to 127.0.0.1:15353`.
- REDIRECT: `iptables -t nat -L BETTBOX_REDIR -n -v` has the same DNAT
  before the TCP `REDIRECT` line.
- TUN (ROOT): `iptables -t nat -L BETTBOX_TUN -n -v` has `dpt:53` DNAT to
  the helper DNS address; IPv6 uses `fdfe:dcba:9876::2`.
- From another app, `nslookup example.com` must return `198.18.0.0/16`
  (fake-IP). If it returns a real address, the hijack did not install:
  check the `Root TUN2SOCKS DNS listener:` log line (it must not be empty)
  and whether the profile sets a non-default `dns.listen`.

## root.5 — process lookup in root mode (2026-12-11)

Symptom: with `查找进程` enabled (`find-process-mode: always`), connection
cards in root mode never showed the app icon/name.

Root cause: root capture is not an active VpnService, so Android's
`ConnectivityManager.getConnectionOwnerUid()` throws `SecurityException`
and the stock resolver returned `""` for every connection. In addition,
`handleStartTun()` released the JNI callback when `fd == 0`, so the
REDIRECT backend never installed Go's package resolver at all, and
REDIRECT metadata only carries `SrcIP/SrcPort` (no `RawSrcAddr`).

Changes (patch `0003-root-resolve-process-owner.patch`, commit 41e40be):

- `RootUidResolver.kt`: one persistent `su -c` shell answers on-demand
  `/proc/net/{tcp,tcp6}` (TCP) or `{udp,udp6}` (UDP) dumps; local
  address:port → uid (little-endian 32-bit words, IPv4-mapped IPv6
  collapsed to IPv4, zone ids stripped). On-demand is required because the
  core resolves the process right after `connect()`, so a periodic
  snapshot would usually predate the socket. One request/reply costs a few
  ms; a 400 ms timeout restarts a wedged shell.
- `VpnPlugin.kt`: root TUN/REDIRECT resolve through that map (no
  `getConnectionOwnerUid` call at all); the shell starts after the root
  backend is up and stops on stop/smart-stop/failure. TUN2SOCKS is
  excluded because hev only exposes its own loopback socket.
- `core/lib_android.go`: root REDIRECT keeps the JNI callback and installs
  the process hook with `fd == 0`; `initTunHook()` rebuilds source and
  destination from `SrcIP/SrcPort` when `RawSrcAddr` is absent; the
  "listener == nil" guard is gone (REDIRECT has no sing-tun listener).

Limits: TUN2SOCKS cannot attribute app connections. A socket that closes
before the lookup reaches it returns no name (best effort). System/isolated
UIDs without a package still map to an empty name.

Delivered APK (2026-12-11):

- full: `Bettbox-1.20.4-root.5-arm64-v8a.apk`, 54914638 bytes,
  sha256 defebf1aafc24e1b34e3628e33471528818b6384d40ca87c9736ee8ffaae3bf9
- slim (sent): `Bettbox-1.20.4-root.5-arm64-v8a-slim.apk`, 50509407 bytes,
  sha256 8fc525f519c70ed00aabc4aa78ab04454f6b2adcd1f599b426ec4eb9c2e957bf,
  v2+v3 signature, cert SHA-256 857b5056…1278b9, 16 KB aligned,
  native-code only `arm64-v8a`; `classes.dex` contains `RootUidResolver`,
  `libmeta.so` still contains `127.0.0.1:15353`.
- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.5`,
  versionCode `2026120906`.

### How to verify root.5 on device

- Set 设置 → 通用 → 查找进程 = 总是 (the app default), then open a site in
  another app. Connection cards should show that app's icon and package.
- REDIRECT backend: only TCP is proxied; DNS is still DNATed to the core
  DNS listener. UDP-based apps stay without app attribution by design.
- If icons stay empty, check `adb logcat -s RootUidResolver` for
  `cannot start root uid shell` / `root uid query failed`. A successful
  query logs nothing.


## root.6 — backend lifecycle and hev hook fix (2026-12-11)

Symptoms reported after root.4: intermittent connection drops; TUN2SOCKS
and TUN(ROOT) could log "started" but carry no traffic; file
upload/download and FCM status failed; only the ordinary VpnService TUN
worked. Logs showed `Root REDIRECT started` and `Root TUN2SOCKS started`
8 ms apart, plus a `root.ready` file that did not belong to the running
backend.

Root causes:

1. hev runs lifecycle scripts as `execl(script, script, tun_name,
   tun_index)` (`src/misc/hev-exec.c`) — there is no `up`/`down` verb.
   The script's `case "$1"` only knew `run|up|down`, so the post-up hook
   fell into the usage branch and exited 2. `do_up` never ran, no policy
   routing was installed and no ready file was produced.
2. Every backend shared `root.ready`. A concurrent REDIRECT helper wrote
   it first, so TUN2SOCKS and TUN(ROOT) reported success without their
   own rules. This also made status/cleanup act on the wrong backend and
   left the DNS DNAT missing (the ping screenshot resolved a real,
   poisoned IP and every TCP attempt was reset).
3. `RootPlugin.stop()` was launched fire-and-forget from VpnPlugin. A
   stop that started before a restart could finish its cleanup after the
   new backend installed rules, deleting the new tunnel.
4. Helper teardown was global: any helper removed chains/rules of every
   backend, including a newer helper's rules.

Changes (patch `0004-root-backend-lifecycle.patch`, original commit
a507430, re-applied as 7904aa0 by build.sh):

- `tun2socks.sh`: keep the exported `BB_*` environment for the hev
  post-up child; treat any non-verb first argument as the post-up hook
  (`BB_HOOK=1`) and call `do_up`; remove `pre-down-script` (hev cannot
  distinguish it from post-up); write `root-t2s.ready`; add
  `root-t2s.owner` so a superseded run never removes a newer run's
  rules; explicit `down <uid> <work>` force-cleans.
- `helper/root-tun.c`: write `root-tun.pid` / `root-redir.pid` before
  installing rules; `cleanup_all()` only removes rules when the pid file
  still names this process; cleanup scope is TUN-only, REDIR-only or ALL.
  Ready files are per backend (`root-tun.ready`, `root-redir.ready`).
- `RootPlugin.kt`: `lifecycle` Mutex serializes start/stop; `start()`
  joins every pending `stopAsync()` job before touching the backend;
  `stopAsync()` chains jobs so the newest waits for all older teardowns;
  `activate()`/`start*()` use per-backend ready files.
- `VpnPlugin.kt`: non-suspending teardown paths call `stopAsync()`.

Verification done here:

- `sh -n` on the script, plus a stubbed root shell test: a non-verb hook
  call installs the policy rules and writes `root-t2s.ready`; a stale
  hook with a foreign owner is a no-op; `run` cleans on exit only while
  it owns the owner file; `down <uid> <work>` force-cleans and removes
  the owner file.
- `:app:compileReleaseKotlin` passes with JDK 21.
- `helper/root-tun.c` compiles with NDK 28.2.13676358
  (`aarch64-linux-android26-clang -O2 -Wall -Wextra`); only the two
  pre-existing unused-function warnings remain.

On-device checks:

- TUN2SOCKS: `root.log` must contain `ready on bbt2s…`; connection cards
  and file transfer/FCM should work without a VpnService TUN.
- TUN(ROOT): after `Root TUN started`, switching profiles must not show
  TUN2SOCKS/REDIRECT starting at the same time; stop then start must not
  black-hole traffic.
- REDIRECT remains TCP-only by design (DNS DNATed, QUIC rejected); UDP
  apps and FCM need TUN(ROOT) or TUN2SOCKS.

Delivered APK (2026-12-12, slim, sent before the runner snapshot rollback):

- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.6`,
  versionCode `2026120907`.
- Delivery confirmed by the device log: `[app/WebUI] Upgrading
  v1.20.4-root.4 to v1.20.4-root.6` / `Extracted v1.20.4-root.6`
  (2026-12-12 09:23 +08).
- Exact full/slim size and sha256 were not recorded in the rolled-back
  workspace; rebuild from patch 0004 to reproduce.

## root.7 — TUN2SOCKS explicit `up` + readable diagnostics (2026-12-12)

Symptom from `20261212-014750-...-Bettbox_2026-12-12 (2).log` (root.6,
09:23–09:27 +08):

- 09:23:34 `Root TUN started` (TUN(ROOT) works on this device).
- 09:26:27 `Restarting core`; backend was switched to TUN2SOCKS.
- 09:26:55 `Root helper did not become ready in time` (25 s), then
  `Start root capture failed`; the app did not fall back to TUN(ROOT).
- No `Root helper failed: ...` line, although root.6 fails such starts
  through `root.status`.

Root causes found while reading the code:

1. `tun2socks.sh` ran with `umask 077`, so `root.status`, `hev.log` and
   `root.log` were root-only inside the app's files dir. The app could
   stat `root-t2s.ready` (so success worked) but **could not read any
   error**: every rule/DNS failure looked like a silent 25 s timeout.
2. The policy rules were installed by hev's `post-up-script`. hev executes
   that hook as a detached `fork()+execl()` child with no exit-status
   channel; when the exec or a rule command failed, hev stayed alive, the
   run script kept waiting, and the app only saw the timeout. root.6 fixed
   the hook's argument parsing, but the design still cannot report a
   failure to the app.
3. `stopTun2Socks`/`stopTunCapture` killed whatever PID was in the pid file.
   Android reuses PIDs; a stale file could make the app SIGKILL an
   unrelated process as root.
4. When TUN2SOCKS failed, the app stopped entirely even though TUN(ROOT)
   was known to work on the same device.

Changes (patch `0005-root-t2s-explicit-up.patch`):

- `tun2socks.sh`: drop `post-up-script` from the generated `hev.yml`; the
  app now invokes `up <tun>` explicitly. `do_up` waits for the link to be
  UP, deletes existing prefs before adding (idempotent retry), and writes
  `root-t2s.ready` only after the rules are in place. Global `umask 022`
  keeps the control files readable by the app (the directory is already
  0700/app-owned). All `iptables` calls use `-w 2` so a held xtables lock
  cannot hang the hook forever.
- `RootPlugin.kt`: after starting hev, poll `/sys/class/net/<tun>` and run
  the script's `up` as root; read its exit status, `root.status` and
  `hev.log`/`root.log` tails, and put them in the app log. If hev never
  creates the device within 18 s, fail with the same diagnostics. PID
  files are only signalled after `/proc/<pid>/cmdline` confirms the
  expected helper (`hev-socks5-tunnel` / `bettbox-root-tun`).
- `VpnPlugin.kt`: try every backend once (`preferred → tun2socks → tun →
  redir`) instead of stopping at the first failure. Root.6's log shows
  TUN(ROOT) working while TUN2SOCKS timed out; the connection no longer
  dies in that case.

Verification done here:

- `sh -n tun2socks.sh`; stub test: explicit `up` writes ready only after
  `ip link` reports UP, a second `up` succeeds (no EEXIST), a missing
  interface writes `root.status` ("TUN interface ... did not come up") and
  exits 1, and the owner-scoped `down` still cleans up.
- Fresh clone of v1.20.4 + `git am` of patches 0001–0005 applies cleanly.
- Full APK build from patch 0005 (see delivery block below).

Expected on-device checks for root.7:

- TUN2SOCKS: `root.log` ends with `ready on bbt2s…`; if it fails, the app
  log now contains `Root helper failed…; iface=…; hev=[…]; root=[…]`.
- Switching TUN(ROOT) → TUN2SOCKS with "Restarting core" must end in
  `Root TUN2SOCKS started` or an explicit rule error, not a bare timeout.
- REDIRECT remains TCP-only by design.

### root.7 addendum — REDIRECT hardening (2026-12-12)

User report after root.6: "REDIRECT 还是不能用". The root.6 log shows the
fallback ending in `Root REDIRECT started`, but the app never verified that
the nat rules were actually installed; the helper wrote `root-redir.ready`
even when `iptables` failed. The core's `Failed to start Redir UDP Listener:
operation not permitted` line is expected (the app process has no
CAP_NET_ADMIN for `IP_TRANSPARENT`) and does not affect the TCP redir
listener.

Changes in this build:

- `root-tun.c` now locates `iptables`/`ip6tables` under `/system/bin`,
  `/vendor/bin` and `/system/xbin`, falls back to `PATH` via `execvp`, and
  passes `-w 2` to every invocation so a held xtables lock cannot hang the
  helper.
- `install_redir_rules` is no longer fire-and-forget: it fails the backend
  if the OUTPUT hook, the app/root UID exemptions or the TCP REDIRECT rule
  cannot be installed, and re-checks them with `iptables -C` before writing
  `root-redir.ready`. A failure now writes `root.status` and is visible in
  the app log as `Root REDIRECT helper failed: ...`, instead of a fake
  success.
- The app logs the tail of `root-tun.log` after a successful start, so the
  next report contains the helper's own `redir rules installed` line or the
  exact iptables error.
- Six seconds after a successful start the app dumps
  `iptables -t nat -L BETTBOX_REDIR -n -v` into the app log as
  `Root REDIRECT counters: ...`. Zero packets while browsing means the nat
  chain is not seeing traffic (rule/namespace problem); non-zero packets
  move the diagnosis to DNS, the core, or the node.

### root.8 — capture-layer backend hot swap (2026-12-12)

Before this build, changing ROOT backend while the proxy was running only
wrote the setting: `VpnPlugin.handleStart()` picks the backend from
`rootModeType` at start, so the settings screen had to show the restart tip
and the user went through `restartCore()` (stop proxy, close core, init,
start again).

root.8 adds `switchRootBackend` (service MethodChannel -> `VpnPlugin`):

- Only the capture layer is replaced. The core keeps its config, fake-IP/DNS
  cache and mixed listeners; traffic stats restart because
  `handleStopTun()` clears `runTime`.
- `backendSwitchLock` serializes swaps and the old backend is fully torn
  down (`Core.stopTun`, `RootUidResolver.stop`, `RootPlugin.stop`) before
  the new one starts, because a TUN device, hev's TUN and nat rules cannot
  coexist.
- The new backend is attached with `Core.startTun(fd)`; TUN(ROOT) also runs
  `RootPlugin.activate()`. Failure rolls back to the previous backend, and
  only if both fail does the proxy stop with a "start failed" notification.
- The settings screen calls the new path when the proxy is running. It
  persists the new mode only after the swap reports success, so a failed
  swap that rolled back leaves the old backend selected instead of showing
  a backend that is not capturing traffic. Choosing a backend while stopped
  still just saves the setting.
- Expected gap: 1-3 s of dropped packets and connection reconnects. No
  zero-gap switch is possible without running two capture paths at once.

Verification done here:

- `git am` of patches 0001–0006 applies cleanly on a fresh v1.20.4
  checkout; the new API is present after apply.
- `dart analyze` on `controller.dart`, `views/config/network.dart`,
  `plugins/service.dart`: no issues.
- `:app:compileReleaseKotlin` passes. The first attempt caught a stray
  `TAG` reference in the new `switchRootBackend` logging; the literal
  `"VpnPlugin"` is used like the rest of the class.

Expected on-device checks for root.8:

- With the proxy running, changing ROOT backend logs
  `Switching root backend: <old> -> <new>` and ends with
  `Root backend switched to <new>`; the core is not restarted and the
  "需要重启" tip does not appear.
- If the new backend fails, the log shows the failure followed by
  `Root backend <new> failed, rolling back to <old>`; browsing resumes
  on the old backend. Only when the rollback also fails does the proxy
  stop with the start-failed notification.
- Traffic counters reset after each swap (`handleStopTun` clears
  `runTime`), so a stats jump is expected, not a bug.

Delivered APK (2026-12-12 03:38 UTC, slim, bridge log
`tg outbox sent (name=Bettbox-1.20.4-root.8-arm64-v8a-slim.apk,
bytes=50517599)`):

- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.8`,
  versionCode `2026120909` (upstream 2026120901 + 8), minSdk 24,
  targetSdk 36, native-code `arm64-v8a` only.
- signature: same debug cert as root.6/root.7, cert SHA-256
  `857b50567c1c95dfccb7f1c4468c2d930c769accc99eec03de90349f0b1278b9`,
  so it updates in place.
- full APK 54,921,802 bytes, sha256
  `daa7414e8f3585028312a020430d9e9d4ec016e4db3375dfe2b1dc03646c189d`.
- slim APK 50,517,599 bytes (48.2 MiB, under the 50 MiB Telegram bot
  limit), sha256
  `cffffa5e7cf539cf7d021e539a54062eea6e5d87ab67a04c1af32cfa5ca46629`.
  Slim removes only `lib/armeabi-v7a` and `lib/x86_64`, then zipalign +
  apksigner with the same debug key.
- `zipalign -c 4` passes; `apksigner verify` passes (v3 scheme).
- patch stack verified on a fresh `v1.20.4` clone before the build:
  patches 0001–0006 apply cleanly and contain the final
  `return@withLock false` rollback semantics.

## root.9 — TUN2SOCKS interface detection without sysfs (2026-12-12)

Symptom from `Bettbox_2026-12-12 (3).log` (root.7, 11:13 +08):

- 11:13:35 `Proxy started in rule mode`; 11:13:54
  `hev did not create bbt2s6861b0 in time; iface=absent`; 11:13:56
  `Root capture unavailable, trying tun fallback`; TUN(ROOT) then worked.
- The device log's `hev.log` has `[11:13:37] socks5 tunnel offload:
  +tso -uso +jumbo` as its last line and no `socks5 tunnel open/mtu/
  ipv4/state` error. In hev's `tunnel_init`, that offload line is printed
  immediately after `hev_tunnel_open()` returns a valid descriptor, so
  `TUNSETIFF` succeeded and `bbt2s6861b0` did exist.

Root cause: `RootPlugin.startTun2Socks()` decided the interface was ready
with `File("/sys/class/net/$tunName").exists()`. Android SELinux labels
`/sys/class/net` as `sysfs_net`; untrusted apps have no allow rule for it
and `app_neverallows.te` has
`neverallow all_untrusted_apps sysfs_net:file no_rw_file_perms`. The stat
therefore fails with EACCES and `exists()` is always false in a release
build. The app never ran the supervised `up` step, waited the 18 s grace
period, killed hev and fell back to TUN(ROOT).

Fix (patch 0007): `interfaceExists()` uses `NetworkInterface.getByName()`
(getifaddrs, netlink-backed) and falls back to `/proc/net/dev`, both
readable by untrusted apps. It replaces the sysfs check in the start loop
and in `t2sDiag()` so the `iface=` field is truthful.

REDIRECT note from the same log:

- 11:17:37 `Failed to start Redir UDP Listener: operation not permitted`
  comes from `tproxy.NewUDP()` needing `IP_TRANSPARENT`; the app process is
  not root. TCP redir is up (the 11:17:44 counter shows 14 TCP REDIRECT
  hits / 840 bytes) and DNS still works through the helper's :53 DNAT.
- The following `Start Redir server error: operation not permitted` is a
  mihomo logging artifact: `ReCreateRedir`'s deferred error handler sees
  the stale `err` left by the failed UDP listener even though the TCP
  listener was created. It does not mean the whole redir server failed.
- REDIRECT is therefore TCP-only on this device. UDP entries (QUIC, FCM,
  app UDP) appear only with TUN(ROOT) or TUN2SOCKS.

Delivered APK (2026-12-12 04:07 UTC, slim, bridge log
`tg outbox sent (name=Bettbox-1.20.4-root.9-arm64-v8a-slim.apk,
bytes=50517599)`; the bridge claimed the file a moment before the caption
sidecar was written, so it arrived without a caption):

- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.9`,
  versionCode `2026120910` (upstream 2026120901 + 9), minSdk 24,
  targetSdk 36, native-code `arm64-v8a` only.
- signature: same debug cert as root.6/root.7/root.8, cert SHA-256
  `857b50567c1c95dfccb7f1c4468c2d930c769accc99eec03de90349f0b1278b9`,
  so it updates in place.
- full APK 54,922,402 bytes, sha256
  `91e1021a3f8c29eb740641891224bbe8f74c94b515ddeaa71415da87f8f5d9f2`.
- slim APK 50,517,599 bytes (48.2 MiB), sha256
  `8ee111ed00525d349d3ab187373aa472c45893f74c21d4855f8afa8a2d5f307c`.
  Slim removes only `lib/armeabi-v7a` and `lib/x86_64`, then zipalign +
  apksigner with the same debug key.
- `zipalign -c 4` passes; `apksigner verify` passes (v3 scheme).
- build tree after `scripts/build.sh` is at commit c510643 (patch 0007)
  and `RootPlugin.kt` contains `interfaceExists()` /
  `NetworkInterface.getByName()` / `/proc/net/dev`.

## root.10 — connections page opens on "all" (2026-12-12 04:56 UTC)

Follow-up to the user's "连接页条目比实际少，我在浏览器访问的网页都没有".
root.9 had already fixed the TUN2SOCKS startup, so the remaining gap was
presentation: the page opened on `active`, and a browser page load finishes
and moves to the `closed` list immediately; coming back from the browser
showed an almost empty page.

Patch 0008 (`root: show connection history by default`):

- `_tab` now starts at `_ConnectionsTab.all`, which merges active and the
  core's closed history (the entries are already dimmed by `markClosed`).
- `_startTrackRequests()` logs `connections history: N item(s)` whenever a
  history fetch returns something, so the app log tells whether the core
  reported entries at all. Uses `commonPrint.log` (`info` does not exist).
- `dart analyze lib/views/connection/connections.dart` → No issues found.
- Only `lib/views/connection/connections.dart` is committed; build tree HEAD
  f3147a7.

Build environment (this CI host, not app code):

- Maven Central returned HTTP 429 for Kotlin artifacts. Added Google's
  Maven Central mirror to `android/settings.gradle.kts` and
  `android/build.gradle.kts` in the work tree, and to the Flutter SDK's
  `packages/flutter_tools/gradle/settings.gradle.kts` (pluginManagement +
  dependencyResolutionManagement). A global `~/.gradle/init.d/` script
  rewrites `repo.maven.apache.org` / `plugins.gradle.org` URLs to the
  mirror instead of adding repositories, because adding one tripped
  Gradle's repository-mode check.
- These edits are host-side; on a fresh host with a working Maven Central
  they are unnecessary. They are deliberately not part of patches/ (the
  patch stack stays upstream-only).

Delivered APK (2026-12-12 04:56 UTC, slim, bridge log
`tg outbox sent (name=Bettbox-1.20.4-root.10-arm64-v8a-slim.apk,
bytes=50517599)`; the `.meta.json` sidecar was written before the
`.part`→rename, and the bridge consumed it, so the caption was attached):

- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.10`,
  versionCode `2026120911` (upstream 2026120901 + 10), minSdk 24,
  targetSdk 36, native-code `arm64-v8a` only.
- signature: same debug cert, SHA-256
  `857b50567c1c95dfccb7f1c4468c2d930c769accc99eec03de90349f0b1278b9`.
- full APK 54,922,694 bytes, sha256
  `d41af881d6d871216d9f196538e390c95156262978f1cacdf8a8edb5a61a9ea5`.
- slim APK 50,517,599 bytes (48.2 MiB), sha256
  `03ee9cd2a2c3df4be8df07b891e5ee8068c16c9a818f53a9d06f6c3f758e209d`.
- `zipalign -c -P 16 4` passes; `apksigner verify` passes (v3).
- the string `connections history` is present in `lib/arm64-v8a/libapp.so`,
  confirming patch 0008 is in the build.

## root.11 — verify the QUIC reject rule at startup (2026-12-12 05:21 UTC)

Follow-up to the connections-page report. Under REDIRECT the helper installs
`BETTBOX_QUIC` in filter OUTPUT to REJECT udp/443 so browsers fall back to
TCP. Installing that chain used to fail silently: TCP kept working, but
browser QUIC leaked past the proxy and never appeared in the connections
page, which looks exactly like missing entries.

Helper change (`helper/root-tun.c`, compiled into
`lib/arm64-v8a/libbettbox-root-tunfd.so`):

- the install now fails loudly when the chain, the OUTPUT hook, or one of the
  four rules cannot be added;
- after installing, it re-checks the kernel state with
  `iptables -t filter -C OUTPUT -j BETTBOX_QUIC` and
  `iptables -t filter -C BETTBOX_QUIC -p udp --dport 443 -j REJECT` and logs
  `quic rules installed: udp/443 -> REJECT` or
  `QUIC reject rule verification failed; UDP 443 may leak`.

Patch 0009 (`root: verify QUIC reject rule at startup`):

- `RootPlugin.kt` dumps `iptables -t filter -L BETTBOX_QUIC -n -v` six
  seconds after startup as `Root REDIRECT QUIC counters: ...`, next to the
  existing nat counters, so the app log shows whether the chain exists and
  whether its rules see traffic.
- Only `RootPlugin.kt` is committed; build tree HEAD acf20cd. The patch stack
  0001–0009 applies to a clean v1.20.4 tree with `git am --3way`.

Delivered APK (2026-12-12 05:26 UTC, slim, bridge log
`[bot8] tg outbox sent (name=Bettbox-1.20.4-root.11-arm64-v8a-slim.apk,
bytes=50517599)`; the first attempt at 05:24 was claimed by the primary
instance because its sidecar carried only `sid`, so it was re-sent with an
explicit `bot=bot8` to land in the bot8 chat):

- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.11`,
  versionCode `2026120912` (upstream 2026120901 + 11), minSdk 24,
  targetSdk 36, native-code `arm64-v8a` only.
- signature: same debug cert, SHA-256
  `857b50567c1c95dfccb7f1c4468c2d930c769accc99eec03de90349f0b1278b9`.
- full APK 54,922,786 bytes, sha256
  `3851023d2445b2022e30177cdb1bea4b0983868083995cc1cb6d2cdf74ce65f0`.
- slim APK 50,517,599 bytes (48.2 MiB), sha256
  `2b4f7000fe279ec6944b0d978eca8b38e9934b2cae4fc519f6b1628f9191a047`.
- `zipalign -c -P 16 4` passes; `apksigner verify` passes (v3).
- the strings `quic rules installed: udp/443 -> REJECT` and
  `QUIC reject rule verification failed; UDP 443 may leak` are present in
  `lib/arm64-v8a/libbettbox-root-tunfd.so`, and
  `Root REDIRECT QUIC counters` is in `classes.dex`, confirming both the
  helper change and patch 0009 are in the build.
- the helper's QUIC verification was exercised end-to-end in a throwaway
  Linux netns (x86_64 build of the same `root-tun.c`): with the REJECT rule
  appended, `redir` logs `quic rules installed: udp/443 -> REJECT` and the
  chain contains the app/root/loopback RETURNs plus
  `REJECT udp dpt:443`; with the REJECT append removed, the same run logs
  `QUIC reject rule verification failed; UDP 443 may leak`. This confirms
  the check tests kernel state, not just command exit codes.

## root.13 — merge the REDIRECT IPv6 guard with the mksh TUN2SOCKS fix (2026-12-12 07:16 UTC)

Two fixes ship in one APK so the device installs once. root.12 (patch 0010
only) was built at 07:14 UTC but never delivered; this build supersedes it.

Patch 0010 (`root: block IPv6 bypass in REDIRECT mode`, commit c48423b):

- helper (`helper/root-tun.c`, compiled into
  `lib/arm64-v8a/libbettbox-root-tunfd.so`) installs `BETTBOX_REDIR6` in
  filter OUTPUT while REDIRECT is active: app/root/loopback/link-local/ULA/
  multicast are exempt; other IPv6 TCP, UDP 443 (QUIC) and UDP 53 (DNS) are
  REJECTed so browsers fall back to IPv4 where the nat chain sees them. Other
  IPv6 UDP stays allowed for IMS/VoLTE.
- the install verifies kernel state and logs
  `ipv6 guard installed: tcp, udp/443, udp/53 -> REJECT` or
  `IPv6 guard verification failed; IPv6 may bypass the proxy`;
  `RootPlugin.kt` dumps `BETTBOX_REDIR6` counters and the device's global IPv6
  addresses six seconds after start (`Root REDIRECT IPv6 counters: ...` /
  `Root REDIRECT IPv6 addrs: ...`).

Patch 0011 (`root: fix TUN2SOCKS uid range check under mksh`, commit edc0f57):

- Android's `/system/bin/sh` is mksh, whose arithmetic is signed 32-bit even
  on arm64: `[ "$uid_hi" -le 4294967294 ]` compared against -2 and rejected
  every app uid, so TUN2SOCKS never started (root.10 logs show
  `invalid app uid: 10403`). The check now validates `BB_UID` itself against
  `2..2147483646` before computing `uid±1`; the kernel-side
  `uidrange "…-4294967294"` string is unchanged and iproute2 parses it as
  unsigned 32-bit.
- the helper's app-uid cap is raised from 99999 to `2^31-2`, so work-profile
  and secondary-user uids are no longer rejected.
- the exact check block was replayed with mksh: 2, 10403 and 2147483646 pass;
  0, 1 and 2147483647 fail with `invalid app uid`.

The patch stack 0001–0011 hash is
`6efe7f5d3b027242fea3a5960a507ce2d1f60deccdc483e384041521a7105cc4`
(`work/Bettbox-v1.20.4/.git/bettbox-root-applied`); build tree HEAD edc0f57,
so the rebuild reuses the tree with the local Maven mirror and caches.

Delivered APK (2026-12-12 07:19 UTC, slim, bridge log
`[bot8] tg outbox sent (name=Bettbox-1.20.4-root.13-arm64-v8a-slim.apk,
bytes=50521695)`):

- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.13`,
  versionCode `2026120914` (upstream 2026120901 + 13), minSdk 24, targetSdk 36,
  native-code `arm64-v8a` only.
- signature: same debug cert, SHA-256
  `857b50567c1c95dfccb7f1c4468c2d930c769accc99eec03de90349f0b1278b9`.
- full APK 54,924,398 bytes, sha256
  `9a1e0021169a26fe769e591df3b7036ea1a8ae14d4675bdc516ed336ca978368`.
- slim APK 50,521,695 bytes (48.2 MiB), sha256
  `08c6add60228d30c9296d2d6965cc1dbaf5a971e255ce048774c9a8d8082c207`.
- `zipalign -c -P 16 4` passes; `apksigner verify` passes (v3).
- `assets/root/tun2socks.sh` in the APK contains the `2147483646` check
  (patch 0011); `libbettbox-root-tunfd.so` contains `BETTBOX_REDIR6` and
  `ipv6 guard installed: tcp, udp/443, udp/53 -> REJECT` (patch 0010);
  `classes.dex` contains `Root REDIRECT IPv6 counters:` and
  `Root REDIRECT IPv6 addrs:`.

## root.14 — TPROXY + BPF2SOCKS (2026-12-12 08:18 UTC)

The user asked for both new ROOT capture backends in one APK ("两个都做");
root.14 adds them alongside TUN(ROOT), TUN2SOCKS and REDIRECT. Both are
selectable in 设置 → 网络 → 根模式: `TPROXY (ROOT)` and `BPF2SOCKS (ROOT)`.

Patch 0012 (`root: add TPROXY and BPF2SOCKS capture backends`, commit
`a66653d`):

- `lib/enum/enum.dart` gains `RootMode.tproxy` / `RootMode.bpf2socks`;
  `network.dart` labels them `TPROXY (ROOT)` / `BPF2SOCKS (ROOT)`. The
  generated JSON map is produced by `build_runner` during the build, so the
  selected string reaches `AndroidVpnOptions.rootModeType`.
- `RootPlugin.kt`: new `startTproxy()` / `startBpf2Socks()` supervisors and
  matching stop paths. Each copies the helper to `/data/local/tmp`, waits for
  the core's mixed SOCKS port, starts the backend through the root helper,
  waits for `root-tproxy.ready` / `root-bpf2socks.ready` (45 s), reports the
  helper/backend log tail on failure, and tears the previous backend down
  before a switch. TPROXY dumps mangle counters + `ip rule` after 8 s;
  BPF2SOCKS dumps `--stats` after 10 s.
- `VpnPlugin.kt`: the root fallback order is still
  `preferred → tun2socks → tun → redir`; the experimental modes are used
  only when explicitly selected. The root UID resolver stays enabled for
  TUN/REDIRECT only: TPROXY and BPF2SOCKS relay through a helper-owned
  loopback socket, so the core cannot attribute those connections to the
  originating app.
- `helper/root-tun.c` (compiled into `libbettbox-root-tunfd.so`):
  - `tproxy <work> <mixed> <port> <uid> <pid> <dns> <bin>` writes
    `hev-tproxy.yml`, starts hev-socks5-tproxy on `:::<port>` (TCP+UDP),
    marks locally generated TCP/UDP with `0x4b42` in mangle chains
    `BETTBOX_TPROXY` (app uid, root, loopback, multicast, link-local, ULA
    and UDP/TCP :53 are exempt), adds `ip rule pref 8830/8831 fwmark
    0x4b42/0xffff table 1088` and `ip route add local default dev lo table
    1088` for IPv4 and IPv6. IPv4 DNS keeps the existing nat DNAT to the
    core DNS listener; IPv6 DNS stays direct (there is no IPv6 core DNS
    listener). Rule installation is verified with `iptables -C` before the
    ready file is written.
  - `bpf2socks <work> <mixed> <bridge> <uid> <pid> <bin>` writes
    `bpf2socks.json` with `policy.mode=2` (global) and
    `bypassUids=[app uid]`, chooses `/sys/fs/bpf/bettbox-bpf2socks` or
    mounts a private bpffs under the app work dir, runs `--probe`, retries
    with `enableIpv6=false` when the IPv6 probe fails, then starts
    `--start` on bridge `0.0.0.0:<bridge>`. No iptables rules are added.
  - both children are supervised in their own process group with pid files
    (`root-tproxy-child.pid`, `root-bpf2socks-child.pid`); cleanup is
    idempotent, verifies `/proc/<pid>/cmdline` before signalling a reused
    PID, and runs `bpf2socks --stop` so a SIGKILLed helper cannot leave the
    cgroup hooks/pins behind. The helper watches the app PID and tears the
    backend down when the app dies.

Vendored executables (see `vendor/NOTICE.md`):

- `libhev-socks5-tproxy-cli.so`: hev-socks5-tproxy
  `6533b3dc…` (core `d9c39011…`), NDK r29 API 26, MIT.
- `libbpf2socks.so`: bpf2socks `2515e9af…`, NDK r29 API 26, GPL-3.0,
  stripped with `llvm-strip`.
- `scripts/build.sh` now copies all three helper executables into
  `jniLibs` and fails if one is missing.

Expected logs:

- TPROXY: helper log `ready (tproxy)`; `Root TPROXY started`; after 8 s
  `Root TPROXY counters:` shows packets in `BETTBOX_TPROXY` and
  `Root TPROXY policy:` lists prefs 8830/8831.
- BPF2SOCKS: helper log `ready (bpf2socks)`; `Root BPF2SOCKS started`;
  after 10 s `Root BPF2SOCKS stats:` prints bridge counters.
- A failed start writes `root.status` and the app shows the helper log tail
  (for example a cgroup/BPF capability error or a missing bpffs).

Known limitations:

- No per-app attribution in TPROXY/BPF2SOCKS (connection list shows the
  helper's loopback socket); TUN(ROOT)/REDIRECT keep names.
- BPF2SOCKS DNS is relayed as ordinary UDP through SOCKS, so there is no
  fake-IP mapping and domain-based rules use the real destination IP.
  TPROXY gets fake-IP for IPv4 DNS through the core listener.
- TPROXY requires the core's SOCKS5 UDP ASSOCIATE support; BPF2SOCKS
  requires a kernel with usable cgroup/socket BPF and a mounted bpffs.
- Private/LAN destinations are proxied in both new modes, matching
  REDIRECT; use TUN(ROOT) if LAN bypass is needed.

Delivered APK (2026-12-12 08:18 UTC, slim, bridge log
`[bot8] tg outbox sent (name=Bettbox-1.20.4-root.14-arm64-v8a-slim.apk,
bytes=50722561)`):

- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.14`,
  versionCode `2026120915` (upstream 2026120901 + 14), minSdk 24,
  targetSdk 36, native-code `arm64-v8a` only.
- signature: same debug cert, SHA-256
  `857b50567c1c95dfccb7f1c4468c2d930c769accc99eec03de90349f0b1278b9`.
- full APK 55,127,252 bytes, sha256 `3441c43b4deca19c64be457fe6148403409aab2529535e436480e98326c79cda`.
- slim APK 50,722,561 bytes, sha256 `9d0d9bf22ab4f52ceeec57d74d0e5ba21779a80062d38060692cfa4eb4f089af`.
- `zipalign -c -P 16 4` and `apksigner verify` pass.
- APK contains `libbettbox-root-tunfd.so` with `BETTBOX_TPROXY`,
  `tproxy rules installed`, `bpf2socks --stop`; `classes.dex` contains
  `Root TPROXY counters:` and `Root BPF2SOCKS stats:`.

## root.15 — hot-switch restart-tip + FCM port detect (2026-12-12 08:34 UTC)

root.14 already swapped the ROOT capture backend natively while the core kept
running, but the generic VPN props listener still showed the "重启 VPN 后生效"
notifier after a successful switch, so from the UI it looked like a restart was
still required.

Patch 0013 (`root: suppress restart tip after live backend swap`, commit
`150a277`):

- `lib/manager/vpn_manager.dart`: add `onlyRootModeTypeChanged` to the
  no-tip guard. When the backend setting changes on its own, `VpnPlugin` has
  already stopped the old capture and started the new one, so returning
  before `showTip()` is correct. Changing ROOT mode itself or any other VPN
  setting still shows the restart tip.
- No native change: `switchRootBackend` already replaces only the capture
  layer (TUN fd, hev process, nat rules, TPROXY marks/routes, cgroup BPF) and
  leaves the core, fake-IP/DNS cache and mixed listener running.

Patch 0014 (`root: detect FCM by Google MCS ports without fake-IP`, commit
`c9dc103`):

- `core/connections.go`: ports 5228-5230 now identify Google MCS/FCM on
  their own. Backends without fake-IP (BPF2SOCKS, or TPROXY before the
  fake-IP map is warm) hand the core only the real destination IP, so
  `metadata.Host` was empty and the FCM card showed no status even while the
  connection was alive. The `mtalk.google.com` host check for port 443 is
  unchanged.
- The card shows minutes from the oldest tracked FCM connection. If no FCM
  connection is passing through the core at all (for example it was
  established before the proxy started and never reconnected), the card
  still has nothing to show; toggling airplane mode forces a fresh one.

Expected behavior while running: 设置 → 网络 → 根模式 → ROOT 后端, pick any
backend and it applies immediately; the log shows
`Switching root backend: <old> -> <new>` and `Root backend switched to <new>`,
and no restart notifier appears. FCM should show minutes in every backend
once Play Services reconnects.

Delivered APK (2026-12-12 08:34 UTC, slim):

- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.15`,
  versionCode `2026120916` (upstream 2026120901 + 15), minSdk 24,
  targetSdk 36, native-code `arm64-v8a` only.
- signature: same debug cert, SHA-256
  `857b50567c1c95dfccb7f1c4468c2d930c769accc99eec03de90349f0b1278b9`.
- full APK 55,127,408 bytes, sha256 `deb97ab3f970d2ce3338834030867435fdab7eadd78c298a63baf652cd60dd2c`.
- slim APK 50,722,561 bytes, sha256 `6853fb76d8924ad14150ef7e8ad3365f36f2ba19d393c654b3cd3b997e87a32d`.
- `zipalign -c -P 16 4` and `apksigner verify` pass.
- `libapp.so` differs from root.14 (patch 0013 compiled in); the core embeds
  `vcs.revision=c9dc103489a8eca95944d73c3738003de3d34d6b` (patch 0014); APK
  still contains the TPROXY/BPF2SOCKS helper strings from root.14.

## root.16 — FCM 443 fallback via sniffed SNI (2026-12-12 08:45 UTC)

root.15 taught the core to recognize FCM by the Google MCS ports
5228-5230, which fixed hostless connections from backends without fake-IP.
FCM also falls back to TCP 443 when those ports are blocked. On 443 the
connection has no `Host` in BPF2SOCKS/TPROXY either, so the card could still
show no status even though the core was carrying the connection.

Patch 0016 (`root: detect FCM over 443 by sniffed SNI`, commit `be2e007`):

- `core/connections.go`: split the host test into `isFcmHost()` and check
  both `metadata.Host` and `metadata.SniffHost`. The TLS sniffer already
  extracts `mtalk.google.com` / `altN-mtalk.google.com` from the ClientHello
  into `SniffHost`, so fake-IP is no longer required for the 443 fallback.
- Hostnames are lowercased after trimming a trailing dot, so
  `mtalk.google.com.` matches too. The wildcard suffix check still rejects
  lookalikes such as `example-mtalk.google.com.evil.com`.
- The 5228-5230 port fallback from root.15 is unchanged.

Patch 0015 (`root: cover hostless FCM detection in tests`, commit `79c44b8`,
test-only):

- `core/connections_test.go`: covers hostless 5228-5230, empty-host 443,
  sniffed SNI on 443, trailing-dot hosts, and the summary's oldest-FCM
  calculation. `go test -run 'TestSummarizeConnections|TestIsFcmConnection'`
  passes. The root.15 APK binary is unchanged because this patch only edits
  tests.

Expected behavior: the FCM card shows minutes in every root backend,
including BPF2SOCKS/TPROXY when Play Services uses 443. If it still shows
no status, no FCM connection is passing through the core at all; toggle
airplane mode once to force Play Services to reconnect.

Delivered APK (2026-12-12 08:45 UTC, slim):

- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.16`,
  versionCode `2026120917` (upstream 2026120901 + 16), minSdk 24,
  targetSdk 36, native-code `arm64-v8a` only.
- signature: same debug cert, SHA-256
  `857b50567c1c95dfccb7f1c4468c2d930c769accc99eec03de90349f0b1278b9`.
- full APK 55,127,936 bytes, sha256 `676b0b42ec4e09d946a2deb07b433f70381ab7a6ce2e714ba5c4619b0403230f`.
- slim APK 50,722,561 bytes, sha256 `ee2c374e6093b3d85433abb0af3f62a52f62b4faea481729115f533bbab56773`.
- `zipalign -c -P 16 4` and `apksigner verify` pass.
- core embeds `vcs.revision=be2e007...` (patch 0016); APK still contains the
  TPROXY/BPF2SOCKS helper strings from root.14.

On-device validation from the root.15 log (`Bettbox_2026-12-12 (7).log`,
16:39-16:41 +08):

- BPF2SOCKS -> TPROXY -> redir -> TUN -> TUN2SOCKS -> TUN -> redir -> TUN
  all reported `Root backend switched to ...`; no restart tip and no
  `Restarting core` followed the switches.
- After the final TUN start, every outbound dial returned
  `network is unreachable`. The app log does not contain a connectivity
  callback, so this may be a Wi-Fi/cellular handover rather than a TUN
  regression. It needs a dedicated repro (fresh start directly into TUN,
  plus `root-tun.log` and `ip rule` / `ip route show table 100`) before
  changing the helper.

## root.17 (2026-12-12 09:15 UTC)

Patch 0017 (`root: stop reporting expected redir UDP EPERM as a failure`):

- `ReCreateRedir` kept the UDP transparent-listener error in the shared
  `err`, so the deferred logger printed `Start Redir server error:
  operation not permitted` even though the TCP listener on 127.0.0.1:7894
  was already up. The UDP listener needs CAP_NET_ADMIN/CAP_NET_RAW, which
  the core never has in root mode (only the helper is root); TCP REDIRECT
  does not. The UDP failure is now a one-line warning and no longer
  poisons the redir status. The comment records why.

Patch 0018 (`root: dump TUN routing and default network changes`):

- After `Root TUN started`, the app log carries a compact snapshot:
  `Root TUN routing: ip rule ... table 100 ... route get 1.1.1.1 uid
  <app uid> ...`. The helper writes the same dump to `root-tun.log`
  (`routing state (app uid ...)`). This separates "Android lost its
  default network" from "our capture rule caught the core's own dial".
- Every default-network change now logs transport, interface, link
  addresses and DNS (`Default network changed: wifi if=wlan0 addrs=...
  dns=...`); losing the default network logs the same description
  (`Default network lost: ...`). While TUN is active, each default-network
  change also re-runs the routing snapshot, so a handover is followed by
  the exact `route get` result. Root backend activation logs the current
  default network (`Root tun network: ...`).
- No routing behavior changed: the app-uid exclusion and table 100 rules
  are untouched. This build is diagnosis plus the redir log fix.

On-device analysis (root.15 log, 16:39-16:41 +08):

- The last successful proxy dial before the failures was an established
  TCP connection from 192.168.5.2:49486 to 43.169.18.179:443; it aborted
  with `software caused connection abort` at 16:41:15.713. Every connect
  after that returned ENETUNREACH for 10+ seconds, and the log ends with
  a timeout. That is the signature of the default network disappearing
  (Wi-Fi drop / handover), not of the app-uid capture rule: if the core's
  own dial had been captured, the SYN would enter the TUN and loop rather
  than fail at connect. root.15 had no default-network logging, so the
  handover is invisible in that log.
- Root.17 adds exactly those two lines. A TUN-only repro (stay on TUN,
  do not toggle Wi-Fi) will let us confirm or rule out the routing path.

Delivered APK (2026-12-12 09:15 UTC, slim):

- package `com.appshub.bettbox.root`, versionName `1.20.4-root.17`,
  versionCode `2026120918`, minSdk 24, targetSdk 36, native-code
  `arm64-v8a` only.
- signature: same debug cert, SHA-256
  `857b50567c1c95dfccb7f1c4468c2d930c769accc99eec03de90349f0b1278b9`.
- full APK 55,129,760 bytes, sha256 `91b076b50728858de5790da8e7f7647661ad609183dcf8cfbafa507990c833be`.
- slim APK 50,726,657 bytes, sha256 `acfb7a8d1bad3e047584ede57cdbb6b88cc3e75c3d855d872265a350fa8d147d`.
- `zipalign -c -P 16 4` and `apksigner verify` pass.
- core embeds `vcs.revision=6359880...` (patch 0018); helper contains
  `routing state (app uid`; dex contains `Root TUN routing:` and
  `Default network changed:`; libmeta contains the new redir warning.

## root.18 — REDIRECT+TPROXY hybrid backend (2026-12-12 09:35 UTC)

Patch 0019 (`root: add REDIRECT+TPROXY hybrid capture backend`):

- New `hybrid` root mode (`rootModeType=hybrid`, UI label
  `REDIRECT+TPROXY (ROOT)`). IPv4 TCP stays on the core's redir listener
  (127.0.0.1:7894) so the original client tuple survives and
  `RootUidResolver` can still attribute connections. UDP (including QUIC
  on 443) and all IPv6 are marked in mangle (`0x4b42/0xffff`) and routed
  through table 1088 to hev-socks5-tproxy (127.0.0.1:7895).
- The hybrid helper omits REDIRECT's QUIC REJECT chain and IPv6 guard;
  either would drop the UDP/IPv6 path before TPROXY sees it. DNS is still
  DNAT'd by the REDIRECT chain; the TPROXY DNS chain is skipped so the
  nat hook is not duplicated.
- Hybrid owns `root-hybrid.pid`, `root-hybrid-child.pid` and
  `root-hybrid.ready`; stopping it cannot hit the pure TPROXY files.
- Startup diagnostics: `Root HYBRID REDIRECT counters`, `Root HYBRID
  TPROXY counters`, `Root HYBRID policy` after 8 s.

Patch 0020 (`root: attribute hybrid TCP connections to the originating app`):

- `VpnPlugin.resolverProcess()` only treated `tun` and `redir` as
  tuple-preserving. Hybrid TCP uses the same redir listener, so without
  this check its connections fell back to `getConnectionOwnerUid()` and
  lost the app mapping. Added `hybrid` to `rootCapture`.

Known limits (by design):

- IPv6 DNS is left direct (same as TPROXY); only IPv4 DNS is hijacked.
- TPROXY's mark/table can collide with netd or other modules; a failed
  start falls back to TUN2SOCKS via the existing startup fallback list.
- UDP and IPv6 connections are relayed by hev, so they have no per-app
  attribution; hybrid restores attribution only for IPv4 TCP.

Delivered APK (2026-12-12 09:42 UTC, slim):

- package `com.appshub.bettbox.root`, versionName `1.20.4-root.18`,
  versionCode `2026120919`, minSdk 24, targetSdk 36, native-code
  `arm64-v8a` only.
- signature: same debug cert, SHA-256
  `857b50567c1c95dfccb7f1c4468c2d930c769accc99eec03de90349f0b1278b9`.
- full APK 55,132,052 bytes, sha256
  `1b5d9aed842b2d1c1bc167779fac68c5fc304cabbcda2cd43c9391628223a372`.
- slim APK 50,726,657 bytes, sha256
  `78229c4893346b2b7a7f3dee0ddd3809d5137c7f17e6a66c88bb12c156beea1c`.
- `zipalign -c -P 16 4` and `apksigner verify` pass; bridge confirmed
  `tg outbox sent ... bytes=50726657`.
- core embeds `vcs.revision=1283535...` (patch 0020); dex contains
  `Root REDIRECT+TPROXY started`; libapp contains
  `REDIRECT+TPROXY (ROOT)`; helper contains `ready (hybrid: tcp->redir`.

## root.19 — BPF2SOCKS per-app TCP attribution (2026-12-12 10:18 UTC)

Patch 0021 (`root: attribute BPF2SOCKS TCP connections to the originating app`):

- bpf2socks relays every flow through the core's SOCKS5 port, so the core
  only saw a loopback connection owned by the root helper and UID /
  PROCESS-NAME rules matched the helper instead of the app.
- The vendored bpf2socks binary carries a local GPL-3.0 patch
  (`vendor/patches/bpf2socks-uid-auth.patch`) that adds an optional
  `socksUidAuth` config key. When enabled, TCP and UDP-ASSOCIATE SOCKS5
  handshakes authenticate with the username `uid:<numeric-uid>`; the hello
  offers only username/password so the flow is deterministic.
- `helper/root-tun.c` writes `"socksUidAuth": true` into `bpf2socks.json`.
- Core: `inbound.WithInUser` turns a loopback `uid:<n>` username into
  `metadata.Uid` (LAN clients cannot spoof it), so UID rules and
  `SourceDetail` show the real app.
- Core: `TunHandler.handleResolveProcessWithUid` forwards that UID as a hint;
  `VpnPlugin.resolverProcess` uses the hint before falling back to
  `getConnectionOwnerUid`, so PROCESS-NAME rules resolve the real package.
- SOCKS5 auth: on loopback the listener also accepts `uid:<n>` even when the
  user configured `authentication`, because the bridge cannot know those
  credentials. Ordinary user/password auth still verifies first; LAN peers
  never get this path.

Known limits:

- UDP datagrams still reach the core through the relay socket without a
  per-datagram username, so BPF2SOCKS UDP attribution remains absent.
- The `uid:` username is an attribution hint, not a security boundary for
  local apps; only loopback and the root helper use it.

Delivered APK (2026-12-12 10:18 UTC, slim):

- full: `Bettbox-1.20.4-root.19-arm64-v8a.apk`, 55,135,832 bytes, sha256
  `b04cad155a9042f73b1db5ea8e04b7c5cf78b9a6380c91385fedeb72967dab2d`.
- slim (sent): `Bettbox-1.20.4-root.19-arm64-v8a-slim.apk`, 50,730,753 bytes,
  sha256 `362403496c323319bdd9ed3b191b53004149794ef5f1287d6acdb7162150123a`;
  v2+v3 signature, cert SHA-256 `857b5056…1278b9`,
  `zipalign -c -P 16 4` passes, native-code only `arm64-v8a`.
- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.19`,
  versionCode `2026120920`.
- `libbpf2socks.so` contains `socksUidAuth` and `uid:%u`; the helper binary
  contains `"socksUidAuth": true`; core embeds `vcs.revision=22d269b...`
  (patch 0021). Bot8 confirmed `tg outbox sent ... bytes=50730753`.

## root.20 — BPF2SOCKS per-app UDP attribution (2026-12-12 10:38 UTC)

Patch 0022 (`root: attribute BPF2SOCKS UDP datagrams to the originating app`):

- root.19 authenticated the ASSOCIATE TCP connection as `uid:<n>`, but each
  datagram arrived on the shared UDP relay listener without a username, so
  UDP rules and the connections page still showed the root helper.
- bpf2socks (`vendor/patches/bpf2socks-uid-auth.patch`) now binds the
  per-session relay socket before sending ASSOCIATE and writes that
  loopback port into the request instead of `0.0.0.0:0`. Retried
  associations keep the socket, so the announced port stays valid.
- Core: `listener/socks` registers the ASSOCIATE username for the announced
  client address. The UDP listener looks up the datagram source and appends
  `inbound.WithInUserFromSource`, so `metadata.Uid` (and PROCESS-NAME
  resolution) works for relayed UDP too.
- The shared UDP listener reports its wildcard bind address in `InIP`, so
  UID trust is anchored to the datagram source (`SrcIP`) being loopback
  instead. A non-loopback datagram keeps `InUser` but can never set `Uid`.
- Wildcard addresses are only accepted from loopback, where the port alone
  identifies the local bridge socket; exact addresses work for any SOCKS
  client. Registrations are refcounted and tied to the control connection.
- Tests: `go test ./listener/socks ./adapter/inbound` covers wildcard
  loopback matching, non-loopback rejection, exact-address matching,
  unregister cleanup, source-gated `uid:` parsing, and invalid usernames.

Known limits:

- The DNS hijack channels in bpf2socks use plain SOCKS5 (no `uid:` auth), so
  their transactions remain unattributed; application UDP is covered.
- Attribution is metadata, not access control; local apps could still spoof
  a `uid:` username on loopback.

Delivered APK (2026-12-12 10:38 UTC, slim):

- full: `Bettbox-1.20.4-root.20-arm64-v8a.apk`, 55,138,028 bytes, sha256
  `4d2d39f0f40e3f1a278296c11430ff218ec460c7d3e111b00fd0bc49a9898882`.
- slim (sent): `Bettbox-1.20.4-root.20-arm64-v8a-slim.apk`, 50,734,849 bytes,
  sha256 `7048226325ed6b04b2ecbb3447f700e3285f557669335d5cf0ae74b585fc05cf`; v2+v3 signature, cert SHA-256 `857b5056…1278b9`,
  `zipalign -c -P 16 4` passes, native-code only `arm64-v8a`.
- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.20`,
  versionCode `2026120921`.
- `libbpf2socks.so` sha256 `bde714eb84423078d1260ed8d7c74dd3f592f03e6e7e5f127072b2bc1cad6cba` contains `socksUidAuth` and `uid:%u`;
  the helper binary contains `"socksUidAuth": true`; core embeds
  `vcs.revision=0c7fe5c74d469497dcda49dafc8f2f2166a4d5fb` (patch 0022). Bot8 confirmed
  `tg outbox sent ... bytes=50734849`.

## root.21 — authenticated BPF2SOCKS UID claims (2026-12-12 11:05 UTC)

Patch 0023 (`root: authenticate BPF2SOCKS UID claims with a per-run token`):

- root.19/root.20 restored per-app attribution by trusting a `uid:<n>`
  SOCKS5 username from any loopback client. That is metadata, but it was
  spoofable by another local app; the same loopback exception also let a
  `uid:` username bypass configured SOCKS authentication.
- The root helper now generates a 128-bit random token at every bpf2socks
  start, writes it to `<files>/root/socks-uid-token` (0644, app-private
  directory) before starting the bridge, and passes it as `socksUidToken`
  in `bpf2socks.json`.
- bpf2socks validates the token (32 lowercase hex), sends
  `uid:<n>:<token>` in SOCKS5 auth, and keeps the UDP relay-port
  announcement from root.20. The UDP associate write buffer grew from 64
  to 128 bytes so HELLO + AUTH + ASSOCIATE always fits.
- Core reads the token file lazily (cache keyed by path/mtime/size),
  compares in constant time, and rewrites the username to `uid:<n>` before
  `WithInUser`/`WithInUserFromSource`, so the token never appears in the
  connections UI or metadata. A malformed token file fails closed; a
  missing file keeps the legacy `uid:<n>` form for older helper/core pairs.
- `localUidAuthenticator` now accepts a loopback `uid:` username only with
  the matching token when one is published, closing the password bypass.
- Tests: `go test ./component/auth ./listener/socks ./adapter/inbound`
  covers token parsing, valid/wrong/stale token rotation, malformed-file
  fail-closed behaviour, the loopback authenticator, and the existing
  wildcard UDP-associate cases.

Known limits:

- The DNS hijack channels in bpf2socks still use plain SOCKS5 (no `uid:`
  auth), so those transactions remain unattributed.
- If the token file is deleted while bpf2socks is running, the core falls
  back to the legacy form; the helper recreates it on the next start.
- Attribution is metadata, not access control; a process that can read
  the app-private token (the app itself or root) can still assert a UID.

Delivered APK (2026-12-12 11:09 UTC, slim):

- full: `Bettbox-1.20.4-root.21-arm64-v8a.apk`, 55,140,468 bytes, sha256
  `3d6368c196f0a4dbd754ea3a27465281e96be2cbe79c01f34660e1e56873e8e2`.
- slim (sent): `Bettbox-1.20.4-root.21-arm64-v8a-slim.apk`, 50,734,849 bytes,
  sha256 `8b0413761c41aaf17ce70fad9d94cd199c3c12cf96b7345f4144b84665e8ab01`; v2+v3 signature, cert SHA-256 `857b5056…1278b9`,
  `zipalign -c -P 16 4` passes, native-code only `arm64-v8a`.
- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.21`,
  versionCode `2026120922`.
- `libbpf2socks.so` sha256 `06473025ceb2044fab8062b369dde565e7e4776260e8486af6f579a3bb3b6e79`
  contains `socksUidToken`, `uid:%u:%s`; the helper
  (`libbettbox-root-tunfd.so` sha256
  `65f9c7f3225a3a02185586438b5cfbd181ff34fc6cae99db9767d1c786f11e3a`)
  contains `%s/socks-uid-token` and `"socksUidToken": "%s"`; core embeds
  `vcs.revision=cc24462429968ed4c46402bc3c8f68cde4be9797` (patch 0023).
- `go test ./component/auth ./listener/socks ./adapter/inbound` passes in the
  built tree. Bot8 confirmed
  `tg outbox sent ... bytes=50734849` at 11:09:47 UTC.

## root.22 — TPROXY/hybrid per-app UID attribution (2026-12-12)

Patches (both vendored, MIT; reverse-apply checked against the rebuilt
tree):

- `vendor/patches/hev-tproxy-uid-auth.patch` (426 lines) — parent tree:
  adds `src/hev-uid.c`/`hev-uid.h`, the `uid-token-file` config option,
  per-session `uid:<n>:<token>` SOCKS5 auth in the TCP and UDP sessions.
  The token is loaded from the helper-published file at config parse time;
  malformed/missing token disables attribution without blocking the proxy.
- `vendor/patches/hev-tproxy-uid-auth-core.patch` (116 lines) — `src/core`
  submodule (`d9c3901151692cd890f4a441f84d7c9cdb84540a`): bind the UDP relay
  socket before sending ASSOCIATE and expose its loopback address as the
  client upstream address, so datagrams can be attributed to the app.

Behaviour:

- hev resolves the original socket owner with `NETLINK_SOCK_DIAG`
  (`SOCK_DIAG_BY_FAMILY`, TCP/UDP, IPv4/IPv6, IPv4-mapped IPv6). The lookup
  is best-effort: an unresolved UID leaves that session unattributed.
- TCP sessions use the accepted socket peer address; UDP sessions use the
  first datagram's source address as the association key.
- The helper generates a fresh 128-bit token at every TPROXY/hybrid start,
  writes `<files>/root/socks-uid-token`, and passes `uid-token-file` in
  `hev-tproxy.yml`. This reuses the root.21 core token validation
  (`uid:<n>:<token>`), so another local app cannot spoof a UID without
  reading the app-private file.
- The core strips the token and records only `uid:<n>` in connection
  metadata, so the token never appears in the UI.

Known limits:

- Attribution is metadata, not access control: the app itself or root can
  read the token and assert a UID.
- UID lookup failure or a missing/unreadable token leaves the connection
  usable but unattributed.
- TUN2SOCKS remains unattributed (the core only sees hev's loopback socket).

Rebuild note: the original root.22 workspace and `dist/` lived under
`/home/runner/work/targets/BettboxRoot`, which was wiped when the CI runner
reset between turns. The hev tree and durable repo were reconstructed by
replaying the session's write/edit operations at commit
`6533b3dc216c0e751e7bad336834bb93de04a182`; the generated patch line counts
(426/116) match the original build exactly, and the host UID/token tests
pass. The vendored hev binary was rebuilt with NDK r29
(`29.0.14206865`); its hash differs from the pre-reset build
(`b12ee09d…`), so the shipped hash below is authoritative.

Reproducible rebuild: `scripts/build-hev-tproxy.sh` clones heiher's repo at
`6533b3dc…` (core `d9c39011…`), applies both patches, and builds
`arm64-v8a`/`android-26` with NDK r29 (`29.0.14206865`). A fresh clone is
byte-identical to the vendored binary except for the 20-byte GNU build-id
note; the normalized sha256
`805152324b05b4809cdb5f45c48ed3d0bbb61ad4f9ede69462dbcd0b5832f3e6`
is checked by default, and `--install` replaces the vendored file.

Host tests: `scripts/test-hev-tproxy.sh` prepares the patched tree with
`scripts/build-hev-tproxy.sh --prepare` (no NDK needed) and runs
`vendor/tests/hev-uid-test.c`, which covers token trimming/rejection and
TCP/UDP IPv4/IPv6 UID lookups against sockets owned by the current user.
It runs in a few seconds, works with gcc or clang (`CC=clang`), and
recreates `work/hev-tproxy` if absent; all cases pass on the CI runner.

Delivered APK (2026-12-12, slim):

- full: `Bettbox-1.20.4-root.22-arm64-v8a.apk`, 55,145,080 bytes, sha256
  `97042d7f501f8721f53425c73de2793804658454fd06b2eca01fd4ab0ab12c69`.
- slim (sent): `Bettbox-1.20.4-root.22-arm64-v8a-slim.apk`, 50,743,041 bytes,
  sha256 `1c4bf07576f6f939673de48ddc55c75fab02195ccc5e160269a0d3fbed61b726`;
  v2+v3 signature, cert SHA-256 `857b5056…1278b9`,
  `zipalign -c -P 16 4` passes, native-code only `arm64-v8a`.
- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.22`,
  versionCode `2026120923`.
- `libhev-socks5-tproxy-cli.so` sha256
  `09643163c0acd478ee80983070e98aff218fe462f039c4e0d982e58fddcca91b`
  (208,408 bytes, NDK r29) contains `uid-token-file` and `uid:%d:%s`; the
  helper (`libbettbox-root-tunfd.so` sha256
  `8d6bae4ad85e981031e027c147f0134a6bd1cffb32fb5ddc17732a40f473e35b`)
  contains `%s/socks-uid-token` and `uid-token-file: '%s/socks-uid-token'`;
  core embeds `vcs.revision=94d09224780e2ee2c2f4780887453a2b111f26da`.
- Host UID/token tests pass; hev patches reverse-apply cleanly against the
  rebuilt tree. Bot8 confirmed
  `tg outbox sent ... bytes=50743041` at 12:30:06 UTC.

## root.23 — UDP wildcard / IPv4-mapped UID attribution fix (2026-12-12)

Problem: root.22's `hev_uid_lookup` compared the netlink socket address
exactly against the datagram source, which missed two common cases:

- An app that binds UDP to the wildcard address (`0.0.0.0`/`::`) keeps the
  wildcard in netlink while the outgoing datagram carries the concrete local
  address. Every such UDP/QUIC association stayed unattributed.
- A dual-stack `AF_INET6` socket talking to an IPv4 destination appears as
  `::ffff:a.b.c.d`. The old lookup only queried one family, so the owner was
  missed when the socket lived in the other one.

Changes:

- `vendor/patches/hev-tproxy-uid-auth.patch` (455 lines, parent tree):
  `hev_uid_lookup_netlink()` remembers the first unconnected UDP wildcard
  socket on the same port (`idiag_dport == 0`, all-zero source) and only
  falls back to it when no exact address match exists; TCP is unchanged.
  `hev_uid_lookup()` resolves an IPv4-mapped source as IPv4 first and then
  retries as `AF_INET6`, covering single-stack IPv4 and dual-stack owners.
- `vendor/tests/hev-uid-test.c` adds wildcard-bound UDP IPv4/IPv6 and
  IPv4-mapped wildcard cases. `scripts/test-hev-tproxy.sh` runs them from
  the repo (also under clang/ASan/UBSan, clean).
- The vendored `libhev-socks5-tproxy-cli.so` was rebuilt with NDK r29
  (`29.0.14206865`); its normalized sha256 is
  `d92fe0e2a09fcb1a4d48d2563c0b368b0d93ded23194fea269d94d545eea4ddb`
  (208,712 bytes, checked by `scripts/build-hev-tproxy.sh` by default).

Delivered APK (2026-12-12, slim):

- full: `Bettbox-1.20.4-root.23-arm64-v8a.apk`, 55,145,324 bytes, sha256
  `b3a46d05bfeefd7896f74ac0206eb509bf40c3329798947bba5e112229dc23d2`.
- slim (sent): `Bettbox-1.20.4-root.23-arm64-v8a-slim.apk`, 50,743,041 bytes,
  sha256 `9b0e5ab027196a4451edbb2677417e13cac124e6a24108a6d3087bc62fe0a78c`;
  v2+v3 signature, cert SHA-256 `857b5056…1278b9`,
  `zipalign -c -P 16 4` passes, native-code only `arm64-v8a`.
- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.23`,
  versionCode `2026120924`.
- `libhev-socks5-tproxy-cli.so` sha256
  `7b4348dcffe465b6040b945263c238a5d3f5b83b36deebcdd8385f0930104256`
  (208,712 bytes, NDK r29) contains `uid-token-file` and `uid:%d:%s`; the
  helper (`libbettbox-root-tunfd.so` sha256
  `8d6bae4ad85e981031e027c147f0134a6bd1cffb32fb5ddc17732a40f473e35b`)
  is unchanged; `libmeta.so` embeds `vcs.revision=97b99be3…` from the
  locally re-applied patch stack (`git am`'s committer time makes this hash
  vary between rebuilds, so it is not a reproducible-build anchor).
- Host UID/token tests pass with gcc and with clang under ASan/UBSan; both
  hev patches reverse-apply cleanly against the rebuilt tree.
  `.github/workflows/build.yml` now runs `scripts/test-hev-tproxy.sh`
  before every APK build. Bot8's archived log confirms
  `tg outbox sent (name=Bettbox-1.20.4-root.23-arm64-v8a-slim.apk,
  bytes=50743041)` at 13:07:04 UTC.

## root.24 — TUN2SOCKS 按应用归属（2026-12-13）

问题：TUN2SOCKS 把所有流量都经核心的 mixed SOCKS5 监听转发，核心看到的是
root helper 的本地 socket，UID / PROCESS-NAME 规则匹配到 helper，连接列表
也没有归属。root.24 之前它是唯一还没有按应用归属的后端。

改动：

- `vendor/arm64-v8a/libhev-socks5-tunnel-cli.so` 改为从上游
  hev-socks5-tunnel 2.21.0（`74a76b9e…`，MIT）用 NDK r30 源码重建，替换
  原先从 AsteriskMETA APK 提取的 GPL 二进制；新增
  `vendor/patches/hev-socks5-tunnel-uid-auth.patch`（758 行）：
  - 解析 `socks5.uid-token-file`，只接受 32 位小写十六进制令牌；文件缺失、
    格式错误或不可读时关闭归属而不是中止代理。
  - TCP/UDP 会话构造时用 `NETLINK_SOCK_DIAG` 按原 App 的源地址/端口查询
    UID；IPv4 源再按 `::ffff:` 双栈形式重试，通配地址绑定的 UDP 作为兜底。
  - `hev_uid_auth_format()` 生成 `uid:<n>:<token>` 用户名和令牌密码，经
    session `get_auth` 钩子覆盖配置的 SOCKS 认证。
  - `scripts/build-hev-tunnel.sh` 固定上游/子模块提交并校验归一化哈希；
    `scripts/test-hev-tunnel.sh` 运行 UID/令牌主机回归。
- `patches/0024-root-t2s-uid-attribution.patch`（123 行，4 个文件）：
  `tun2socks.sh` 每次启动生成 128 位随机令牌，写入 App 私有
  `$BB_WORK/socks-uid-token`，并把 `socks5.uid-token-file` 指向它；
  `RootPlugin.kt` / `RootUidResolver.kt` / `VpnPlugin.kt` 的注释同步更新。
  核心侧 root.21-root.23 已经校验 loopback 上带令牌的 `uid:` 声明，
  root.24 不需要再改 Go。
- 令牌文件与 hev 配置键已对照 2.21.0 的 `hev-config.c` 逐项核对
  （`tunnel.icmp`、`socks5.udp`、`uid-token-file`、`misc.log-*`）。

验证：

- `scripts/test-hev-tunnel.sh`：30 项全过（令牌解析、TCP/UDP 与
  IPv4/IPv6/IPv4-mapped/通配 UDP 的 UID 查询、`uid:<n>:<token>` 用户名与
  密码生成/拒绝）。
- 核心 `go test ./component/auth ./listener/socks` 通过。
- vendored 二进制 259,016 字节，sha256
  `09376ab2e308f38c09947c42e056340f627a109c9b2cc72fbf6a8a0f0de457d9`；
  去掉 GNU build-id 后
  `caec8c60143bd9947549a26c14a4fb472aa34c4f571b2757c44b8f46d6a5df7f`，
  与 `scripts/build-hev-tunnel.sh` 的期望值一致。
- 构建环境与 root.23 相同：Flutter 3.47.9 / Dart 3.13.7、JDK 21、
  Android SDK 36、NDK 28.2.13676358、debug keystore。`code_forge` 的
  Rust 构建在首次运行出现过一次无错误正文的退出，重跑后正常；最终
  Gradle `assembleRelease` 用时 623 s。

交付 APK（2026-12-13，slim）：

- full: `Bettbox-1.20.4-root.24-arm64-v8a.apk`, 55,144,676 字节, sha256
  `0a8d72204b146538087c02ccaeaddb3a316117b7215074582ad73fcc98dfc71a`。
- slim（已发送）: `Bettbox-1.20.4-root.24-arm64-v8a-slim.apk`,
  50,738,945 字节, sha256
  `7990f035c59d13e80dd6de9390527094008c523ef14a5d55142626ff0b8246dd`;
  v2+v3 签名, cert SHA-256 `857b5056…1278b9`,
  `zipalign -c -P 16 4` 通过, native-code 仅 `arm64-v8a`。
- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.24`,
  versionCode `2026120925`。
- APK 内 `lib/arm64-v8a/libhev-socks5-tunnel-cli.so` sha256
  `09376ab2…57d9`（259,016 字节）；`libbettbox-root-tunfd.so` 与
  root.22/root.23 相同（55,424 字节，sha256
  `8d6bae4ad85e981031e027c147f0134a6bd1cffb32fb5ddc17732a40f473e35b`；
  本次用 NDK 28.2 重新编译的 helper 经 Gradle strip 后仍得到相同字节）；
  `assets/root/tun2socks.sh` 含 `socks-uid-token` 与 `uid-token-file` 两处。
- bot5 日志确认
  `tg outbox sent (name=Bettbox-1.20.4-root.24-arm64-v8a-slim.apk,
  bytes=50738945)` 于 2026-12-13 03:14:21 UTC。

## root.25 — TUN2SOCKS IPv6 DNS 劫持（2026-12-13）

问题：TUN2SOCKS 只在 nat OUTPUT 劫持 IPv4 :53。IPv6-only 网络下发 IPv6
DNS 服务器时，查询按普通 UDP 走 hev，不经过核心 DNS，fake-IP 失效；
TUN (ROOT) 已经同时劫持 IPv4/IPv6。

改动：

- 核心新增 `dns/relay_v6.go`：仅在 Android 上，当主 DNS 监听是 IPv4 回环
  或通配地址时，在 `[::1]:<同一端口>` 启动 UDP+TCP 中继，转发到主监听的
  `127.0.0.1:<端口>`。主监听继续绑定 IPv4 回环，不为了 IPv6 暴露到
  `0.0.0.0`；目标不是回环/通配地址时拒绝启动中继。
- `dns/server.go` 在每次 `ReCreateServer` 前停掉旧中继，主监听重建后重新
  启动；`core/lib_android.go` 的 `handleGetDnsListen()` 把中继地址作为
  第二个逗号分隔项返回（`127.0.0.1:15353,[::1]:15353`）。
- `patches/0025-root-t2s-ipv6-dns.patch`（703 行，6 个文件，+455/-44）：
  - `tun2socks.sh` 拆出 IPv4/IPv6 两套 nat 链（`BETTBOX_T2S_DNS6`），
    IPv6 链按 owner（自身/root）、`::1`、目的 :53 UDP/TCP DNAT 到
    `[::1]:<端口>`；`down` 同时清理两条链。新增第 11 个参数
    `dns6Listen`。
  - `RootPlugin.kt` 的 `waitForDnsListen()` 解析逗号分隔的 v4/v6 地址，
    TUN2SOCKS 启动时传第 11 个参数；REDIRECT/TPROXY 等只取 `.v4`。
  - 新增 `scripts/test-tun2socks-dns.sh`：用桩 `iptables`/`ip6tables` 直接
    执行脚本函数，覆盖 v4+v6、仅 v4、非回环 v6、v4 监听本身是 v6、down
    清理两条链五个场景；CI 在 Build 之后运行。

验证：

- `go test ./dns -run 'TestLoopbackRelay'`：地址推导
  （`TestLoopbackRelayTargets`）与 UDP/TCP 实际转发
  （`TestLoopbackRelayUDPAndTCP`）通过；`go test ./component/auth
  ./listener/socks` 通过。
- `scripts/test-tun2socks-dns.sh` 五个场景全过；`sh -n tun2socks.sh` 通过。
- APK 内 `assets/root/tun2socks.sh` 含 `DNS_CHAIN6`/`BB_DNS6`；
  `libmeta.so` 含 `DNS server(IPv6 loopback relay)` 与
  `github.com/metacubex/mihomo/dns.RelayListen`。
- 构建环境同 root.24；本次 Gradle `assembleRelease` 152.8 s（复用缓存）。

交付 APK（2026-12-13，slim）：

- full: `Bettbox-1.20.4-root.25-arm64-v8a.apk`, 55,153,552 字节, sha256
  `e38186509874e9206fc7223fd728854ef76351d3d08b24ae49c81e5a982e82d9`。
- slim（已发送）: `Bettbox-1.20.4-root.25-arm64-v8a-slim.apk`,
  50,751,233 字节, sha256
  `aa5e51855c729537cbb68ac6781664a85ff25befa20a71ba3fd99defbd48956e`;
  v2+v3 签名, cert SHA-256 `857b5056…1278b9`,
  `zipalign -c -P 16 4` 通过, native-code 仅 `arm64-v8a`。
- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.25`,
  versionCode `2026120926`。
- APK 内 `lib/arm64-v8a/libmeta.so` 47,027,144 字节, sha256
  `f199e197e2091aea8edec28a7587a0f4afe6ee4d76886be52157af070442a19f`；
  `libbettbox-root-tunfd.so`、`libhev-socks5-tunnel-cli.so`、
  `libhev-socks5-tproxy-cli.so`、`libbpf2socks.so` 与 root.24 相同
  （tunnel `09376ab2…57d9`，helper `8d6bae4a…e35b`）。
- bot5 日志确认
  `tg outbox sent (name=Bettbox-1.20.4-root.25-arm64-v8a-slim.apk,
  bytes=50751233)` 于 2026-12-13 03:47:42 UTC。

## root.26 — TPROXY/hybrid IPv6 DNS 劫持（2026-12-13）

问题：TPROXY 和 hybrid 的 IPv6 mangle 链把 :53 RETURN 掉，DNS 不进透明
代理，但也没有 DNAT，IPv6-only 网络下仍直连真实 DNS，fake-IP 失效。纯
REDIRECT 的 IPv6 由 REJECT 保护、强制回落 IPv4，不受影响。

改动：

- `helper/root-tun.c`：
  - `tproxy` / `hybrid` 命令新增可选 `[dns6]` 参数（helper 由本仓库源码
    编译，不进补丁栈）。
  - 新增 `install_backend_dns()`：TPROXY 安装 IPv4 nat 链，hybrid 的 IPv4
    仍由 REDIRECT 链负责；两者都安装 IPv6 nat 链，把 :53 DNAT 到核心的
    `[::1]:<端口>` 中继。
  - `install_dns_chain(6,...)` 在 DNAT 前加 `-d ::1/128 -j RETURN`，避免
    把已发往中继本身的查询再 DNAT 一次；IPv4 链不变。
  - 清理路径补 `ip6tables nat BETTBOX_TUN` 和 TUN2SOCKS 遗留的
    `BETTBOX_T2S_DNS6`，helper 被杀后不会留下残留链。
- `patches/0026-root-tproxy-ipv6-dns.patch`（74 行，1 个文件，+18/-2）：
  `RootPlugin.kt` 的 TPROXY/hybrid 启动改用 `waitForDnsListen()` 的 v4/v6
  两项，把 `[::1]:<端口>` 作为 helper 最后一个参数传入，并在日志里分别
  打印 IPv4 监听与 IPv6 中继。
- 新增 `helper/tests/dns6-rules-test.c` + `scripts/test-root-dns6.sh`：
  host 端包含 helper 源码，用桩 iptables/ip6tables 执行真实的
  `install_backend_dns()`，覆盖 TPROXY（v4+v6）、hybrid（仅 v6）和
  无中继地址（不装 v6 链）三组场景；CI 在构建前运行。

验证：

- `scripts/test-root-dns6.sh` 全部通过（含 ::1 guard 顺序、owner 豁免、
  udp/tcp DNAT 目标）。
- `scripts/test-tun2socks-dns.sh` 五个场景仍全过（root.25 回归）。
- helper 用 NDK 28.2 交叉编译通过；host cc 编译通过。
- APK 内 helper 55,824 字节，sha256
  `199d2f95c9929c08c22db7befade44f7df5696ea347a76046b8224140b251733`
  （源码编译后 55,832 字节，Gradle strip 后 55,824）；含 `::1/128` 与
  `BETTBOX_T2S_DNS6`。`libmeta.so` 47,027,144 字节，sha256
  `59b4785196450711e340accdb3d85b2ac16b3f8cc80a357b96aec040593d0c2a`
  （Go 嵌入 VCS revision，和 root.25 不同属正常）。

交付 APK（2026-12-13，slim）：

- full: `Bettbox-1.20.4-root.26-arm64-v8a.apk`, 55,154,040 字节, sha256
  `ea8b3830cd91df1f244c69b6354bafe018f79977a39b7d4056b07956b9196559`。
- slim（已发送）: `Bettbox-1.20.4-root.26-arm64-v8a-slim.apk`,
  50,751,233 字节, sha256
  `74ea01df39400eb9f10ee5004f2e2ad49a14f66ebe976b054e45c873fc7fe5fe`;
  v2+v3 签名, cert SHA-256 `857b5056…1278b9`,
  `zipalign -c -P 16 4` 通过, native-code 仅 `arm64-v8a`。
- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.26`,
  versionCode `2026120927`。
- bot5 日志确认
  `tg outbox sent (name=Bettbox-1.20.4-root.26-arm64-v8a-slim.apk,
  bytes=50751233)` 于 2026-12-13 03:59:03 UTC。

## root.27 — 进程查找补漏（2026-12-13）

现象：部分连接有流量，但连接列表的进程名/图标为空，TUN(ROOT) 下尤其
明显（REDIRECT、hybrid 的 IPv4 TCP 共用同一条查找路径）。

根因：

- `/proc/net` 的 TIME_WAIT 等死行 `inode=0`、`uid=0`，且 local IP:port
  与活跃 socket 相同。旧实现只按 local IP:port 建 map，死行可覆盖活
  socket，把 UID 变成 0，最终包名为空。
- 未 connect 的 UDP socket（QUIC 常见）在 `/proc/net/udp` 中 local 地址
  是 `0.0.0.0`/`::`，旧代码用数据包源地址精确匹配，永远 miss。
- `su` shell 启动与第一批连接存在竞态：read loop 未就绪时 400 ms 超时，
  该连接会永久无归属；失败的包名查询还会被缓存。
- 只按源地址匹配时，端口复用/目标不同会取错或取不到。

改动：

- 新增 `RootUidProc.kt`（无 Android 依赖的纯解析器）：解析
  local/remote/inode/uid；跳过 `inode 0`；同 key 优先非 0 UID；完整
  四元组优先、源二元组兜底；UDP 且 local 为通配地址时按本地端口兜底。
- `RootUidResolver`：查找传入 target；shell 增加 `@@r` readiness 握手；
  只有成功的包名才进缓存；miss 最多打印 20 条含 source/target 的
  warning，便于后续定位。
- `VpnPlugin`：`resolverProcess()` 把 target 一起传入；UID 0 显示为
  `root`，失败结果不再污染 UID→包名缓存。
- 新增 `scripts/test-root-uid.sh` + `scripts/tests/RootUidProcTest.kt`：
  用 kotlinc 编译真实解析器做主机回归，覆盖四元组、源兜底、TIME_WAIT、
  UDP v4/v6 通配、IPv4-mapped、UDP-only 兜底和重复 UID；CI 在 Build
  之后运行。

验证：

- parser 回归 14 项全部通过；root.26 的 `test-root-dns6.sh`、
  `test-tun2socks-dns.sh`、hev TPROXY/TUNNEL UID 测试仍全过。
- APK 内 dex 含 `no uid for` 与新解析类；helper 与 root.26 相同（本版只
  改 Kotlin 查找层）。

交付 APK（2026-12-13，slim）：

- full: `Bettbox-1.20.4-root.27-arm64-v8a.apk`, 55,155,144 字节, sha256
  `919832f29d5b3e69f1f0d1882958e819c505acb86e0e276ff423fb3bda028646`。
- slim（已发送）: `Bettbox-1.20.4-root.27-arm64-v8a-slim.apk`,
  50,751,233 字节, sha256
  `4e805e0cc27f836e2f857630de73c914206632d4ab0b4306a4e35bec94d2a6be`；
  v2+v3 签名, cert SHA-256 `857b5056…1278b9`，
  `zipalign -c -P 16 4` 通过，native-code 仅 `arm64-v8a`。
- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.27`,
  versionCode `2026120928`。
- `patches/0027-root-uid-lookup-gaps.patch`（525 行，3 个文件，+257/-78）：
  新增 `RootUidProc.kt`，修改 `RootUidResolver.kt` 与 `VpnPlugin.kt`。
  构建后工作树的补丁内容与本文件一致（`From` 哈希因 `git am` 重新提交
  而不同）。
- APK 内 helper 仍为 55,824 字节，sha256
  `199d2f95c9929c08c22db7befade44f7df5696ea347a76046b8224140b251733`
  （与 root.26 相同；本版只改 Kotlin 查找层）。`classes.dex` 含
  `no uid for`，确认新解析器已进包。
- bot5 日志确认
  `tg outbox sent (name=Bettbox-1.20.4-root.27-arm64-v8a-slim.apk,
  bytes=50751233)` 于 2026-12-13 04:16:47 UTC。

## root.28 — ROOT 按应用分流（2026-12-13）

问题：ROOT 模式完全忽略设置页的「访问控制」，六个后端一律捕获全部本机
流量（只绕过自身/root/私网/组播）。选白名单或黑名单都不生效。

实现：

- 新增 `RootAccessRanges.kt`：纯 UID 区间算法（排序、合并、补集、
  all/allow/deny），无 Android 依赖，可在主机用 kotlinc 回归。
- 新增 `RootAccess.kt`：读取 `AccessControl`，把包名解析成 UID，过滤
  App 自身 UID，写 `filesDir/root/access-mode`、`access-uids`、
  `access-ranges`。先写列表与区间、最后写 mode：进程半途被杀时缺 mode
  会回落到历史的「除自身全捕获」，而不是把缺失区间当成空白名单。
- `RootPlugin.startLocked` 在 `stopInternal` 之后写访问控制文件，再分发给
  各后端，因此热切后端也会带上当前选择。
- `tun2socks.sh`：新增 `prepare_access_ranges`（只有文件真的缺失才回退
  默认两段；空文件表示「不捕获任何 UID」）、pref 8900 起每条区间一条
  `ip rule ... uidrange ... lookup`、DNS nat 链按 `-m owner --uid-owner`
  区间 DNAT；清理按 `access-prefs` 计数逐条删 pref，并清掉默认区间文件。
- `helper/root-tun.c`：启动时加载 access 配置；TUN 在
  `cleanup_rules(CLEAN_ALL)` 之后加载并安装 per-range 规则，
  REDIRECT/TPROXY/BPF 在各自 install 内加载；`load_access_config` 先
  `cleanup_access_prefs()`，避免切换后端后残留上一后端的 TUN 规则。
  - TUN：IPv4/IPv6 每个区间一条 `ip rule uidrange`，DNS nat 链也只对
    区间内 UID 做 DNAT；
  - REDIRECT/hybrid：TCP REDIRECT、DNS DNAT、QUIC REJECT、IPv6 guard
    全部带 owner 区间；
  - TPROXY/hybrid：mangle 链每个区间单独 MARK，未选中 App 不进 TPROXY
    路由；
  - BPF2SOCKS：写原生 `policy.mode`（0 黑名单 / 1 白名单 / 2 全局）、
    `policy.uids` 与 `policy.bypassUids`（始终含 App 自身 UID，列表最多
    8191 个 UID，另留一个绕过名额）。
- 语义：`all` = 除自身外全部；`allow` = 仅列表；`deny` = 列表之外；
  空白名单 = 不捕获任何 App。修改列表后在下次连接（或切换一次后端）时
  生效，不做运行中热更新。

测试：

- 新增 `helper/tests/access-rules-test.c` + `scripts/test-root-access.sh`：
  Kotlin 区间算法 + C 侧真实 loader/规则生成，覆盖 allow（多段、跳过
  自身 UID）、deny（补集）、空 allow（零规则）、BPF JSON mode/uids/
  bypassUids，以及清理计数。
- `helper/tests/dns6-rules-test.c` 与 `scripts/test-root-dns6.sh` 改为写入
  access ranges 并断言 per-range DNS 规则；`scripts/test-tun2socks-dns.sh`
  重写为 per-range/空白名单场景（默认区间、白名单、空白名单、仅 v4、
  v6 非回环、v4 监听为 v6、down 清理）。
- 测试中发现并修复 T2S 真实 bug：`prepare_access_ranges` 把空的
  `ACCESS_RANGES` 变量当成文件缺失，永远回退默认两段，白/黑名单被忽略；
  现在只在文件确实不存在时回退。
- 主机回归全部通过：`test-root-access`、`test-tun2socks-dns`、
  `test-root-dns6`、`test-root-uid`（14 项）、`sh -n tun2socks.sh`、
  host `cc -Wall -Wextra` 编译 helper（仅既有 format-truncation 警告）。
- CI：`build.yml` 在 TUN2SOCKS 回归后新增
  `Root access-control regression`。

交付 APK（2026-12-13，slim）：

- full: `Bettbox-1.20.4-root.28-arm64-v8a.apk`, 55,161,176 字节, sha256
  `5f35aa638a19ed4fb5d56ca5586e6b467ed5fdc844419c70ab48bcaa75afd8a4`。
- slim（已发送）: `Bettbox-1.20.4-root.28-arm64-v8a-slim.apk`,
  50,755,329 字节, sha256
  `3add307874941806876b47672beb1c477a6f35df954971aacd77254bdb7acb1d`；
  v2+v3 签名, cert SHA-256 `857b5056…1278b9`，
  `zipalign -c -P 16 4` 通过，native-code 仅 `arm64-v8a`。
- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.28`,
  versionCode `2026120929`。
- `patches/0028-root-access-control.patch`（502 行，4 个文件，+359/-29）：
  新增 `RootAccess.kt`、`RootAccessRanges.kt`，修改 `RootPlugin.kt` 与
  `tun2socks.sh`。构建后工作树内容与本文件一致。
- APK 内 helper 为 60,576 字节，sha256
  `3518e37dff9decce46fa5e86d2f3a68eba6552dce73eb7da6a54bac8be810269`，
  `strings` 含 `access-mode/access-uids/access-ranges/access-prefs`；
  `classes.dex` 含 `root access control` 与 `access-ranges`，确认新代码
  已进包。
- bot5 日志确认
  `tg outbox sent (name=Bettbox-1.20.4-root.28-arm64-v8a-slim.apk,
  bytes=50755329)` 于 2026-12-13 04:48:15 UTC。



## root.29 — 访问控制热生效（2026-12-13）

问题：root.28 让 ROOT 模式支持按应用分流，但修改访问列表后必须重新连接
或手动切换一次后端才会生效，运行中修改不会刷新已有规则。另外启动阶段
首选后端失败并回退到其他后端时，`VpnPlugin.options` 仍保留失败的首选
值：连接归属会按错误的后端选择 `/proc/net` 或 `uid:` 令牌查找路径，后续
热切换与日志也会把失败后端当成正在运行的后端。

实现：

- 新增 `RootCapturePolicy.kt`（无 Android 依赖的纯决策模块）：
  - `attemptOrder(preferred)`：首选后端在前，回退顺序
    `tun2socks → tun → redir`，去重；
  - `effectiveBackend(requested, started)`：返回真正启动成功的后端；
    未知值或空值回落到 `tun2socks`；
  - `reloadPlan(...)`：只有运行中、ROOT 模式且访问选择确实变化时才
    重装捕获层，后端一律使用实际生效的那个。
- `VpnPlugin` 启动回退循环改用 `RootCapturePolicy.attemptOrder`，成功后
  把实际后端写回 `options.rootModeType`；启动日志也打印实际后端。
- 新增 `VpnPlugin.reloadRootAccess(AccessControl)`：复用现有
  `applyRootCapture` 的“停捕获层、保留核心”热切换路径。先更新
  `options.accessControl`（`RootPlugin.start` 会把 UID 区间重新写入
  `filesDir/root/access-*`），再按实际后端重装。代理停止时只保存选择；
  重装失败会重试一次，仍失败则停止代理并通知，避免留下无捕获状态。
- `ServicePlugin` 新增 `reloadRootAccess` 通道（解析 Dart 传来的
  AccessControl JSON，后台线程执行），`Service.reloadRootAccess` 对应
  封装。
- `AccessView` 打开时记录访问选择，退出页面时比较 `enable`、模式、
  白名单、黑名单；只有真正影响捕获集合的字段变化才调用
  `AppController.scheduleRootAccessReload()`（300 ms 延迟）。排序/过滤
  变化不触发重装。核心、fake-IP/DNS 缓存与 mixed 监听不重启，重装瞬间
  的连接会断开重连。
- 访问选择直接由 Dart 传入，不从核心 `getAndroidVpnOptions` 读取：核心
  的 `CurrentState.VpnProps` 只在 `setupConfig` 时刷新，运行中可能仍是
  旧列表。

测试：

- 新增 `scripts/test-root-capture-policy.sh` +
  `scripts/tests/RootCapturePolicyTest.kt`：编译真实
  `RootCapturePolicy.kt`，14 项断言覆盖回退顺序、去重、未知值、回退后
  实际后端记忆、运行中/停止/非 ROOT/无变化的热重载门控。
- 现有 `test-root-access`、`test-root-uid`、`test-tun2socks-dns`、
  `test-root-dns6` 全部通过；改动过的 3 个 Dart 文件 `dart analyze` 无
  问题；CI 在访问控制回归后新增 `Root capture policy regression`。

交付 APK（2026-12-13，slim 已发送）：

- full: `Bettbox-1.20.4-root.29-arm64-v8a.apk`, 55,162,792 字节,
  sha256 `e46ca70aaa847ea49987c410655ed5e40bc5e02ea1c14b71f12b8d4f263a266c`；
  v2 签名，cert SHA-256 `857b5056…1278b9`。
- slim（已发送）: `Bettbox-1.20.4-root.29-arm64-v8a-slim.apk`,
  50,759,425 字节, sha256
  `1f6cc303611fe3c5981e3ca2dd65713e167347a55d9fed270f98b9804f992f4c`；
  v2+v3 签名, cert SHA-256 `857b5056…1278b9`，
  `zipalign -c -P 16 4` 通过，native-code 仅 `arm64-v8a`。
- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.29`,
  versionCode `2026120930`。
- `patches/0029-root-access-reload.patch`（397 行，6 个文件，+241/-8）：
  新增 `RootCapturePolicy.kt`，修改 `VpnPlugin.kt`、`ServicePlugin.kt`、
  `controller.dart`、`plugins/service.dart`、`views/access.dart`。构建后
  工作树内容与本文件一致。
- APK 内 helper 为 60,576 字节，sha256
  `5c718ca0b8f4e3ce57106fbb145b3f1830bc2826ad2bf7221a349f816385bb52`，
  `strings` 含 `access-mode/access-uids/access-ranges/access-prefs`。
  helper 源码自 root.28 未变；该二进制由本机 NDK 现场链接，同一源码
  重复编译的 ELF 重定位表也不完全一致，因此 hash 与 root.28 包内不同。
- `classes.dex` 含 `Access control changed`、`Access control applied`、
  `Access control reload failed` 与 `reloadRootAccess`，确认新代码已进包。
- bot5 日志确认
  `tg outbox sent (name=Bettbox-1.20.4-root.29-arm64-v8a-slim.apk,
  bytes=50759425)` 于 2026-12-13 06:29:11 UTC。

## root.30 — 纯 REDIRECT 的 IPv6-only 回退（2026-12-13）

问题：纯 REDIRECT 通过拒绝 IPv6 迫使客户端回落 IPv4。若当前网络只有
IPv6 而没有 IPv4（例如没有 CLAT 的 IPv6-only Wi-Fi/蜂窝），就没有可回落
的地址族，启动 REDIRECT 后 TCP/UDP 与 DNS 都会被拒绝，表现为“连上但
无网”。此时应改用能同时承载 IPv6 的 TUN2SOCKS。

实现：

- `RootCapturePolicy.preferredForNetwork(preferred, hasIpv4, hasIpv6)`：
  纯函数；仅当最终后端是 `redir`、IPv4 不可用且 IPv6 可用时回退到
  `tun2socks`。双栈、仅 IPv4、地址族未知、其他后端均保持原选择。
- `VpnPlugin.defaultNetworkFamilies()`：从默认物理网络（有其它 VPN 时仍
  取底层物理网络）的 `LinkProperties` 统计非 link-local 的 IPv4/IPv6
  地址；拿不到网络或只有 link-local 时按“未知”处理，保持用户选择。
- `performStartCore` 在回退循环前调用该策略，并记录一条 warn 日志说明
  原因；实际生效后端仍由 root.29 的 `effectiveBackend` 逻辑写回。
- `switchRootBackend` 运行中热切换同样先适配；未运行时只保存用户请求的
  值，下次启动按当时网络重新判断。设置里的 `rootModeType` 不被改写。

测试：

- `RootCapturePolicyTest.kt` 新增 9 项断言（共 23 项）：redir 在纯 IPv6
  回退，双栈/仅 IPv4/未知地址族保持，hybrid/tun/tproxy 不回退，空值与
  未知值按 tun2socks 处理。
- `test-root-capture-policy`（23 passed）、`test-root-access`、
  `test-root-uid`、`test-tun2socks-dns`、`test-root-dns6` 全部通过。

交付 APK（2026-12-13，slim 已发送）：

- full: `Bettbox-1.20.4-root.30-arm64-v8a.apk`, 55,163,288 字节,
  sha256 `5abc2e3ca823ffbc0059006c836d800960c297a973d0d857f66ed6f2e31d800d`；
  v2 签名, cert SHA-256 `857b5056…1278b9`。
- slim（已发送）: `Bettbox-1.20.4-root.30-arm64-v8a-slim.apk`,
  50,759,425 字节, sha256
  `cf3c55a26306bf4778e1e32fae4c22842ededda1597abf02570f9475641d546e`；
  v2+v3 签名, cert SHA-256 `857b5056…1278b9`，
  `zipalign -c -P 16 4` 通过，native-code 仅 `arm64-v8a`。
- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.30`,
  versionCode `2026120931`。
- `patches/0030-root-ipv6-only-fallback.patch`（163 行，2 个文件，
  +91/-9）：修改 `RootCapturePolicy.kt`、`VpnPlugin.kt`。构建后工作树
  HEAD 为 `65cd72a`（30 个 root 提交），补丁标记与 30 个 patch 的
  sha256 一致。
- APK 内 helper 为 60,576 字节，sha256
  `5c718ca0b8f4e3ce57106fbb145b3f1830bc2826ad2bf7221a349f816385bb52`，
  源码自 root.28 未变。
- `classes.dex` 含 `Network has IPv6 but no IPv4`、`cannot carry it` 与
  `Switching root backend`，确认新代码已进包。
- bot5 日志确认
  `tg outbox sent (name=Bettbox-1.20.4-root.30-arm64-v8a-slim.apk,
  bytes=50759425)` 于 2026-12-13 06:39:24 UTC。

## root.31 — 运行中网络变化的 ROOT 后端自适应（2026-12-13）

问题：root.30 只在启动和手动热切换时检查地址族。代理已经以 REDIRECT
运行后，如果默认网络从双栈切到纯 IPv6（Wi-Fi 换蜂窝、关闭 IPv4 的
热点），内核里的 REDIRECT 规则仍会拒绝 IPv6，而新网络没有 IPv4 可回落，
设备会持续无网，直到用户手动切换或重启代理。

实现：

- `RootCapturePolicy.networkChangeTarget(running, rootMode, backend,
  hasIpv4, hasIpv6)`：纯函数；只有在运行的 ROOT 捕获、实际后端为
  `redir`、IPv6 可用且 IPv4 不可用时返回 `tun2socks`，其余返回 null。
- `VpnPlugin` 在默认网络上线或地址变化时调度复查：1.5 秒防抖，地址再次
  变化会重新计时，避免 DHCP/SLAAC 尚未完成时把双栈网络误判为纯 IPv6。
  复查只针对仍在运行的 REDIRECT，命中后在 `backendSwitchLock` 内复用
  `switchRootBackend` 热切换；核心、fake-IP/DNS 缓存与 mixed 监听不重启。
- 切换前在锁内重新读取地址族：等待期间 IPv4 已就绪时，目标仍是
  `redir`，不会无谓热切换。IPv4 恢复后也不自动切回 REDIRECT，避免网络
  抖动导致反复断开。
- `switchRootBackend` 增加 `onlyIfRunning`：自动复查期间若代理已停止，
  直接返回，不把用户保存的 `redir` 改写成 `tun2socks`。停止代理和注销
  网络回调时取消待执行的复查。
- 构建脚本在重新应用补丁栈后清理 `.dart_tool/build`：hard reset 会把
  freezed/json_serializable 生成物退回上游版本，复用的 build_runner
  缓存可能让下一次构建缺少 `rootMode/rootModeType` 字段。本次首次构建
  即因此失败，清缓存后通过。

测试：

- `RootCapturePolicyTest.kt` 新增 9 项断言（共 32 项）：运行中 REDIRECT
  纯 IPv6 触发，停止/非 ROOT/双栈/仅 IPv4/地址族未知/其他后端不触发，
  空后端按 tun2socks 处理。
- `test-root-capture-policy`（32 passed）、`test-root-access`、
  `test-root-uid`、`test-tun2socks-dns`、`test-root-dns6` 全部通过。

交付 APK（2026-12-13，slim 已发送）：

- full: `Bettbox-1.20.4-root.31-arm64-v8a.apk`, 55,163,272 字节,
  sha256 `e607723be7919dd08a82e1c0918e70fad77b9a29acce57dbd7bcb8568bb42210`；
  v2 签名, cert SHA-256 `857b5056…1278b9`。
- slim（已发送）: `Bettbox-1.20.4-root.31-arm64-v8a-slim.apk`,
  50,759,425 字节, sha256
  `2fe5461626edcb3c4f3e7ae5a7902433a80a977c3d233ee861994024d78fe514`；
  v2+v3 签名, cert SHA-256 `857b5056…1278b9`，
  `zipalign -c -P 16 4` 通过，native-code 仅 `arm64-v8a`。
- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.31`,
  versionCode `2026120932`。
- `patches/0031-root-network-adapt.patch`（196 行，2 个文件，+105/-2）：
  修改 `RootCapturePolicy.kt`、`VpnPlugin.kt`。构建后工作树 HEAD 为
  `76563af`（31 个 root 提交），补丁标记与 31 个 patch 的 sha256 一致；
  `config.freezed.dart` 已重新生成并含 `rootModeType`。
- APK 内 helper 为 60,576 字节，sha256
  `5c718ca0b8f4e3ce57106fbb145b3f1830bc2826ad2bf7221a349f816385bb52`，
  源码自 root.28 未变。
- `classes.dex` 含 root.31 新增的 `Automatic root backend switch failed`，
  确认新代码已进包。
- bot5 日志确认
  `tg outbox sent (name=Bettbox-1.20.4-root.31-arm64-v8a-slim.apk,
  bytes=50759425)` 于 2026-12-13 06:59:23 UTC。发送期间桥有多个实例
  处理同一 outbox，日志另出现 primary 与 bot5 的重复投递记录（文件相同）。


## root.32 — 自动后端切换不被网络回调取消（2026-12-13）

问题：root.31 的复查在每次默认网络或链路属性变化时先取消旧任务、重新等待
1.5 秒。如果新的变化恰好发生在等待结束之后、`switchRootBackend` 已经拆掉
旧捕获层的时候，取消会在 `RootPlugin.start()` / `Core.startTun()` 的挂起点
抛出 `CancellationException`：新捕获层没有装回去，代理仍在运行却不再捕获
流量，直到用户手动重启。

实现：

- 自动路径的 `switchRootBackend` 包进 `withContext(NonCancellable)`：一旦
  开始替换捕获层，就执行到成功或回滚结束；手动切换路径不变。
- 串行化仍由 `backendSwitchLock` 保证。`switchRootBackend` 在锁内重新读取
  运行状态与地址族，`applyRootCapture` 在停止旧层后、启动新层后都再次检查
  `RunState.START`，因此停止请求仍然胜出（`onlyIfRunning` 直接返回或中止
  并回滚）；`NonCancellable` 只保证不会停在“旧层已停、新层未起”的中间态。
- 已停止时代码不会记录 `Automatic root backend switch failed`，避免把用户
  主动停止误报成自动切换失败。

测试：

- `RootCapturePolicyTest` 32 项不变（root.31 的 9 项网络变化断言继续覆盖
  决策逻辑）。
- `scripts/test-root-capture-policy.sh` 增加结构断言：
  `scheduleRootNetworkCheck` 中的 `switchRootBackend` 必须位于
  `withContext(NonCancellable)` 内。宿主机无法驱动 Android 生命周期，纯策略
  测试覆盖不到协程包装，这条断言锁住调用关系，防止后续重构把它移出保护
  范围。
- `test-root-capture-policy`（32 passed）、`test-root-access`、
  `test-root-uid`、`test-tun2socks-dns`、`test-root-dns6`、
  `test-hev-tproxy`、`test-hev-tunnel` 全部通过（2026-12-13）。

交付 APK（2026-12-13，slim 已发送）：

- full: `Bettbox-1.20.4-root.32-arm64-v8a.apk`, 55,200,764 字节,
  sha256
  `c3dff096e2f489abb073c824c4f698d08670df2aef06e417f1056be24bcae6e8`；
  v2 签名, cert SHA-256 `857b5056…1278b9`。
- slim（已发送）: `Bettbox-1.20.4-root.32-arm64-v8a-slim.apk`,
  50,796,289 字节, sha256
  `9a0e9a16cb7a0170c045f45ed5f1cc7e43d3650144b5cab509b7f8319911261b`；
  v2+v3 签名，
  cert SHA-256 `857b5056…1278b9`，`zipalign -c -P 16 4` 通过，
  native-code 仅 `arm64-v8a`。
- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.32`,
  versionCode `2026120933`。
- `patches/0032-root-switch-noncancel.patch`（50 行，1 个文件，+15/−4）：
  只修改 `VpnPlugin.kt`。本次从干净克隆 `work/Bettbox-v1.20.4` 重放全部
  32 个补丁，最终 tree hash 与手动提交树一致（`6cd4f34…b40c`），HEAD
  `30e6832`。
- APK 内 helper 为 60,576 字节，sha256
  `3e38f40ba3478457cec55e61587f9e0aee9cf5074b0122ff7f5ed2d38e78c7f3`；
  源码自 root.28 未变，本次由当前环境 NDK 27.3（clang 18.0.4）编译，
  root.31 为 NDK 28.x（clang 19.0.1），且该二进制重复编译本身不保证
  逐字节一致（见 root.29 记录），故哈希与上一版不同。
- 本次改动不新增日志字符串，无法用 dex 字符串区分；以补丁重放、编译成功和
  结构断言共同确认。
- bot5 日志确认
  `tg outbox sent (name=Bettbox-1.20.4-root.32-arm64-v8a-slim.apk,
  bytes=50796289)` 于 2026-12-13 08:12:59 UTC。

## root.33 — 16KB 页对齐修复（2026-12-13）

问题：root.32 的 helper（`libbettbox-root-tunfd.so`）由构建环境默认的
NDK 27.3 编译，该 NDK 仍以 4KB 作为最大页大小，包内 LOAD 段最小对齐为
`0x1000`。root.31 及更早的包使用 NDK 28.x，helper 为 `0x4000`。Android 15
的 16KB 页设备要求可执行文件与原生库按 16KB 对齐；4KB 的 helper 在 exec
时会被拒绝，TUN(ROOT) 启动失败并回退 TUN2SOCKS——App 仍可用，但 ROOT TUN
后端在 16KB 设备上静默失效。

实现：

- `scripts/build.sh` 编译 helper 时显式加入
  `-Wl,-z,max-page-size=16384`，不再依赖 NDK 默认值。
- 新增 `scripts/check-apk-align.sh`：解包 APK 的 `lib/arm64-v8a/*.so`，用
  NDK 的 `llvm-readelf` 读取每个 LOAD 段，最小对齐低于 16384 即失败。
  `build.sh` 在 Flutter 构建完成后、复制产物前调用它。
- 无 Kotlin 改动，补丁栈仍为 32 个；工作树 HEAD 仍 `30e6832`。root.33 是
  构建/ABI 修复，不改变代理行为。

验证：

- 新脚本检查 root.31：全部库为 16384 或 65536，通过。
- 新脚本检查 root.32：准确报出
  `libbettbox-root-tunfd.so: 4096 < 16384`，失败——证明门禁能抓住本次回归。
- root.33 构建日志中的门禁输出见下方；所有 arm64 库均 >= 16384。
- root.32 已通过全部宿主机回归（policy 32 passed、access、uid、
  tun2socks-dns、dns6、hev-tproxy、hev-tunnel）；本次未改 Kotlin。
- 构建环境：Flutter 3.47.9（Dart 3.13.7）、NDK 27.3.13750724、
  JDK 21、SDK 37 build-tools。

交付 APK（2026-12-13，slim 已发送）：

- full: `Bettbox-1.20.4-root.33-arm64-v8a.apk`, 55,200,760 字节,
  sha256 `35fb23dafaf469e5024f0dc453d66f958bfabdd0e361e558a4cd24e2500d6b01`；v2 签名, cert SHA-256 `857b5056…1278b9`。
- slim（已发送）: `Bettbox-1.20.4-root.33-arm64-v8a-slim.apk`,
  50,796,289 字节, sha256 `374907e1f3fe63f41827a42660bdf4d74887198fa323980d0dd5f4fc917903f2`；v2+v3 签名，
  cert SHA-256 `857b5056…1278b9`，`zipalign -c -P 16 4` 通过，
  native-code 仅 `arm64-v8a`。
- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.33`,
  versionCode `2026120934`。
- helper: 60,576 字节, sha256 `16e05ab79cd024fba3b9f0a54d817b0f6b5d1b5e1427d3085069d49849a55f24`，LOAD 对齐 `0x4000`。
- bot5 日志确认
  `tg outbox sent (name=Bettbox-1.20.4-root.33-arm64-v8a-slim.apk,
  bytes=50796289)` 于 2026-12-13 08:46:38 UTC。

## root.34 — 只打包 arm64-v8a（2026-12-13）

问题：full APK 声明了 `arm64-v8a`、`armeabi-v7a`、`x86_64` 三个 ABI。
`--target-platform android-arm64` 只决定 Flutter 引擎，其他 ABI 没有
`libflutter.so`/`libapp.so`；但插件 AAR 仍带 v7a/x86_64 的 6 个库，
Gradle 把它们打进单一 APK，manifest 的 native-code 因此列出三个 ABI。
32 位或 x86_64 设备会安装成功、启动即崩，arm64 设备不受影响但多背约
4.4 MB。slim 脚本靠事后剔库掩盖了这一点，full 一直保留。

实现：

- 新增 `patches/0033-root-arm64-only.patch`：在
  `android/app/build.gradle.kts` 的 `defaultConfig` 加
  `ndk { abiFilters += "arm64-v8a" }`，从打包阶段就只保留 arm64。
- `scripts/build.sh` 追加
  `--android-project-arg=disable-abi-filtering=true`。只加 `abiFilters`
  不够：Flutter 的 Gradle 插件在 `afterEvaluate` 里会把它清空并写入全部
  支持的 ABI（`FlutterPlugin.configureAbis`），第一次 root.34 构建因此
  仍是三 ABI；该属性是插件留给项目的逃生阀。
- `scripts/slim-apk.sh`：没有可剔 ABI 时不再调用 `zip -d`（空匹配以
  12 退出），仍重对齐、重签，并断言 native-code 只剩 `arm64-v8a`。
- 无 Kotlin/Dart 行为改动；补丁栈 33 个。

验证：

- 安装包 native-code 仅 `'arm64-v8a'`，`lib/` 下不存在其他 ABI 目录；
  full 由 55,200,760 字节降到 50,744,790 字节（不再背 12 个无效库）。
- 16 KB 对齐门禁与 `scripts/verify-apk.sh` 全通过（见下）。
- 同一校验跑 root.33：full 仅 `native-code` 一项 FAIL（三 ABI），slim
  9 项全过——证明门禁能抓住本次问题。
- `RootCapturePolicyTest` 32 passed、`NdkMatchTest` 21 passed；
  `test-root-access`、`test-root-uid`、`test-root-dns6`、
  `test-tun2socks-dns` 全部通过（hev 两套未改，沿用 root.32 结果）。
- 构建环境：Flutter 3.47.9（Dart 3.13.7）、NDK 28.2.13676358
  （`check-ndk-match.sh` 校验通过）、JDK 21、SDK 37 build-tools。

交付 APK（2026-12-13，slim 已发送）：

- full: `Bettbox-1.20.4-root.34-arm64-v8a.apk`, 50,744,790 字节,
  sha256 `f006dc3214fbaa85b76ce3ce11d90d0180a74aa1147d4517e51a29d25e629f6f`；v2 签名, cert SHA-256 `857b5056…1278b9`。
- slim（已发送）: `Bettbox-1.20.4-root.34-arm64-v8a-slim.apk`,
  50,796,289 字节, sha256 `562cf665e768aec21ac64c9f064c45fd6ac54c30df8c36307e4d41f7df123690`；v2+v3 签名，
  `zipalign -c -P 16 4` 通过，native-code 仅 `arm64-v8a`。
- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.34`,
  versionCode `2026120935`。
- helper: 60,576 字节, sha256 `5c718ca0b8f4e3ce57106fbb145b3f1830bc2826ad2bf7221a349f816385bb52`，LOAD 对齐 `0x4000`。
- bot5 日志确认
  `tg outbox sent (name=Bettbox-1.20.4-root.34-arm64-v8a-slim.apk,
  bytes=50796289)` 于 2026-12-13 09:09:22 UTC。

## root.35 — 恢复连接页默认 tab，修正 ROOT 访问控制的误提示（2026-12-13）

问题一：补丁 0008 曾把连接页默认 tab 从上游的「活动」改成「全部」，让
浏览器页面加载后立即关闭的连接仍可见。这是补丁栈里唯一与 ROOT 无关的
用户可见行为改动，按用户要求恢复上游默认。

问题二：ROOT 模式改完「分应用代理」会在退出页面 300ms 后热重载捕获层，
但 `vpn_manager` 仍按 VpnService 的逻辑，因 `accessControl` 变化弹出
「重启 VPN」，与实际状态矛盾。

实现：

- `patches/0008-root-log-connection-history.patch` 取代
  `0008-root-connections-history-default.patch`：`_tab` 保持
  `_ConnectionsTab.active`，只保留 `_startTrackRequests()` 的 try/catch
  与 `connections history: N item(s)` 日志——加载失败不再让
  `_isTrackingRequests` 卡住，且能在日志里定位条目数。
- 新增 `patches/0034-root-access-reload-tip.patch`：`rootMode=true` 且本次
  变化只有 `accessControl` 时不弹重启提示；`rootMode=false` 仍保留原提示，
  因为应用名单固定在 `VpnService.Builder`，必须重建接口。
- 0009–0033 不重编号，历史 BUILD-NOTES 引用仍有效；补丁栈 34 个。
- 0034 是 Dart 侧判断，无 Kotlin 行为改动。

验证：

- 补丁重放 34/34；工作树 `_tab` 为 `_ConnectionsTab.active`，
  `vpn_manager.dart` 含 `onlyRootAccessChanged`。
- `RootCapturePolicyTest` 32 passed；`test-root-access`、
  `test-root-capture-policy`、`test-root-uid`、`test-root-dns6`、
  `test-tun2socks-dns` 全部通过。
- `verify-apk.sh` 与 `verify-apk.sh --slim` 全过：v2 签名、单一
  `arm64-v8a`、zipalign `-P 16 4`、16 KB ELF 对齐、helper 存在。
- 构建环境：Flutter 3.47.9（Dart 3.13.7）、NDK 28.2.13676358、JDK 21。
- 首次构建在 Go core 阶段被内存压力杀掉（日志无 `build rc=`）；停掉旧
  Gradle 守护进程、以 `GOMAXPROCS=4 GOFLAGS=-p=2` 重建后通过。

交付 APK（2026-12-13，slim 已发送）：

- full: `Bettbox-1.20.4-root.35-arm64-v8a.apk`, 50,744,674 字节,
  sha256 `3c431fdcc54ef31f2799cab9a524d14f1f0703047ce00c22dbd05ba978145a5c`；
  v2 签名, cert SHA-256 `857b5056…1278b9`。
- slim（已发送）: `Bettbox-1.20.4-root.35-arm64-v8a-slim.apk`,
  50,796,289 字节, sha256 `317710ed8210ceefcd04dae4baf74fdd9fd022154b01dfb0f3f7f1929bc6a357`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过，native-code 仅 `arm64-v8a`。
  与 root.34 slim 同为 50,796,289 字节是 4096 对齐后的巧合，sha256 不同。
- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.35`,
  versionCode `2026120936`。
- helper: 60,576 字节, sha256 `5c718ca0b8f4e3ce57106fbb145b3f1830bc2826ad2bf7221a349f816385bb52`，
  LOAD 对齐 `0x4000`。
- bot5 日志确认
  `tg outbox sent (name=Bettbox-1.20.4-root.35-arm64-v8a-slim.apk,
  bytes=50796289)` 于 2026-12-13 09:49:00 UTC。

## root.36 — 热点 / USB / 蓝牙共享捕获（2026-12-13）

需求：ROOT 模式此前只捕获手机自身流量（`OUTPUT`/本机 `PREROUTING` 的
本机目标）；热点、USB 与蓝牙共享的客户端流量从 `PREROUTING` 进入，没有
App UID，原有规则完全覆盖不到。

实现（`patches/0035-root-tether-capture.patch` + `helper/root-tun.c`）：

- 新增独立 `tether` 子命令，启动第二个 hev-socks5-tproxy（默认端口
  7896），与主捕获后端并行；两者使用不同的 port、mark/table/prefs
  （`0x5442/0xffff`、1089、8840/8841），互不清理对方的链。
- 对 `ap+`、`swlan+`、`softap+`、`rndis+`、`usb+`、`ncm+`、`bt-pan`
  在 mangle PREROUTING 最前面挂 `BETTBOX_TETHER`，TCP/UDP 均 TPROXY；
  私网、链路本地、组播、广播、DHCP/mDNS 目标直接 RETURN。
- IPv4 DNS 在 nat PREROUTING DNAT 到核心回环监听；对匹配接口写
  `route_localnet=1`，并用 filter INPUT 链只放行该 DNS，其他 127/8
  访问 DROP。IPv6 不做回环 DNAT，公网 DNS 仍由 TPROXY 捕获。
- 每 5 秒扫描 `/proc/net/dev`（不用 `/sys/class/net`，保证跟随网络
  命名空间）发现新热点接口并补 `route_localnet`；停止或清理时扫描同样
  的接口前缀恢复为 0，避免残留 loopback 访问面。
- Kotlin 侧 `RootPlugin.startTether` 读取 Flutter 偏好
  `flutter.root_tether_capture`（设置项默认 false），在主核心启动成功后
  启动；后端热切换后重启 tether。失败只记 `appWarn`，不影响主代理。
  停止顺序为 tether → 主后端。
- Dart 设置项「热点共享捕获」仅在 ROOT 模式显示；修改后沿用重启提示，
  不做运行中热切换。未实现按客户端 MAC 过滤。

验证：

- 在 `unshare -n` 网络命名空间里加载真实 helper，实际安装并检查：
  IPv4/IPv6 TPROXY、`BETTBOX_TETHER` PREROUTING hook、DNS DNAT、
  INPUT ACCEPT/DROP、IPv4/IPv6 策略路由与表 1089。
- 同一命名空间执行真实 `CLEAN_TETHER`：三条 hook 与 policy rule 全部
  移除，`route_localnet` 从 1 恢复为 0。
- `scripts/test-root-access.sh` 全部通过；既有断言限定在
  `BETTBOX_TUN`，避免把 tether 链误判为残留。
- 补丁栈重放 35/35；`verify-apk.sh` 与 `--slim` 全过：包名、版本、
  单一 `arm64-v8a`、v2 签名、zipalign `-P 16 4`、14 个 arm64 库
  16 KB ELF 对齐、helper 存在。
- 构建环境：Flutter 3.47.9（Dart 3.13.7）、NDK 28.2.13676358、JDK 21。
  APK 内 helper 73,552 字节，sha256
  `a6a9a4bc1d6ae833dd8cec509f2c0b2942d066549570f3c2a32f31a06bfd41ee`，
  LOAD 对齐 `0x4000`。

交付 APK（2026-12-13，slim 已发送）：

- full: `Bettbox-1.20.4-root.36-arm64-v8a.apk`, 50,747,198 字节,
  sha256 `22089bc63bb6b46ce8b63e5790569604477f372368cee62dde1166803bf3d279`；
  v2 签名, cert SHA-256 `857b5056…1278b9`。
- slim（已发送）: `Bettbox-1.20.4-root.36-arm64-v8a-slim.apk`,
  50,800,385 字节, sha256 `764cb1335dac3675a4f8e11ec074ec2b7d0da01719afae28b053836ffb5a29ad`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过，native-code 仅 `arm64-v8a`。
- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.36`,
  versionCode `2026120937`。
- bot5 日志确认
  `tg outbox sent (name=Bettbox-1.20.4-root.36-arm64-v8a-slim.apk,
  bytes=50800385)` 于 2026-12-13 10:42:23 UTC。

## root.37 — 热点捕获的客户端 MAC 过滤（2026-12-13）

需求：root.36 的热点捕获会代理所有热点/USB/蓝牙客户端；需要能只代理
指定设备，或排除指定设备，同时不能让被排除的设备断网。

实现（`patches/0036-root-tether-mac-filter.patch` + `helper/root-tun.c`）：

- 新增客户端过滤模式：`off`（默认）、`allow`（仅列表内）、`deny`
  （排除列表内）；MAC 列表最多 16 个，逗号/空格/换行分隔，统一规范为
  小写 `aa:bb:cc:dd:ee:ff`。
- 过滤规则挂在 tether 自己的 mangle `BETTBOX_TETHER` 与 nat
  `BETTBOX_TETHER_DNS` 链最前面，先于 TPROXY / DNS DNAT 执行：
  `deny` 为每个 MAC 生成一条 `-m mac --mac-source MAC -j RETURN`；
  `allow` 生成一条同时否定所有 MAC 的规则再 RETURN，未列出的客户端
  直接走系统转发，仍可正常上网，只是不进入代理。
- 只按源 MAC 过滤，不阻断客户端联网；MAC 可被伪造或随机化，不能当作
  强安全边界。IPv4 与 IPv6、TPROXY 与 DNS 劫持使用同一份列表。
- Kotlin 侧读取 `flutter.root_tether_mac_mode` 与
  `flutter.root_tether_macs`，作为可选参数传给 `tether` 子命令；未设置
  或解析失败时退回 `off`，不影响主代理。
- Dart 设置项「热点客户端过滤」仅在 ROOT 模式显示；三种模式下拉框 +
  多行 MAC 编辑对话框，校验格式、空列表与 16 个上限；关闭过滤时不再
  要求列表合法。修改后沿用重启 VPN 提示。
- `run_iptables` argv 缓冲从 24 扩到 128，容纳 allow 模式的整条
  多 MAC 规则。

验证：

- 在 `unshare -n` 命名空间里加载真实 helper，实际检查 deny 模式单
  MAC、allow 模式 2 MAC 与 16 MAC：IPv4/IPv6 mangle 与 IPv4 DNS nat
  均出现预期的 MAC 规则，规则位于 TPROXY/DNAT 之前；allow 16 时
  规则内正好 16 个 `--mac-source`。
- 同命名空间执行真实 `CLEAN_TETHER`：hook、策略路由与 MAC 规则全部
  移除，`route_localnet` 从 1 恢复为 0。
- `scripts/test-root-access.sh` 全部通过（新增 deny/allow、v4/v6
  mangle 与 DNS nat 断言）。
- Flutter `analyze` 无问题；补丁栈重放 36/36。
- APK 内 helper 76,472 字节，sha256
  `14d1651d762dec9331ee522d0ba7bc138f098c9961839fad05d63e41c981800c`，
  含 `--mac-source` 过滤与三模式参数解析。

交付 APK（2026-12-13，slim 已发送）：

- full: `Bettbox-1.20.4-root.37-arm64-v8a.apk`, 50,775,182 字节,
  sha256 `f4097d4395c6a9719283e99a7b0fed8b6f10f3274db0b54755cec0164b93f088`；
  v2 签名, cert SHA-256 `857b5056…1278b9`。
- slim（已发送）: `Bettbox-1.20.4-root.37-arm64-v8a-slim.apk`,
  50,829,057 字节, sha256 `6a5bc24e9fe7b5f5bd889e46341ab5eb5db845d3aefbd7be81328d6e805bc560`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过，native-code 仅 `arm64-v8a`。
- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.37`,
  versionCode `2026120938`。
- bot5 日志确认
  `tg outbox sent (name=Bettbox-1.20.4-root.37-arm64-v8a-slim.apk,
  bytes=50829057)` 于 2026-12-13 10:59:12 UTC。

## root.38 — 热点客户端扫描与点选（2026-12-13）

需求：root.37 的 MAC 过滤只能手动输入 MAC；需要在过滤设置里看到当前
热点/USB/蓝牙客户端，并点选加入列表。

实现（`patches/0037-root-tether-client-scan.patch`）：

- 新增 `TetherClients.kt` 纯 Kotlin 解析器：读取 `ip neigh show` 的
  IPv4/IPv6 输出，只保留 `ap+`、`swlan+`、`softap+`、`rndis+`、`usb+`、
  `ncm+`、`bt-pan` 接口（与 helper 同一套前缀规则），校验并小写化 MAC，
  按 IP/MAC/接口去重，最多返回 64 条。
- `RootPlugin.scanTetherClients` 通过 su 执行 `ip neigh show`；ROOT 被拒、
  `ip` 不存在或命令非零退出时返回 null，与「命令成功但邻居表为空」
  区分，界面不会把权限失败误报成没有客户端。
- `ServicePlugin` 的 `service` channel 新增 `scanTetherClients`，在后台
  线程执行，结果回主线程。
- Dart 侧新增 `TetherClient` 模型与 `Service.scanTetherClients`；MAC 过滤
  对话框新增「扫描已连接客户端」按钮、扫描中状态、失败/空结果提示，以及
  客户端列表（IP、MAC、接口、邻居状态）。点按客户端把 MAC 追加到文本框，
  已加入的显示勾选，仍受 16 个上限约束；关闭过滤模式不受影响。
- 新增 en / zh_CN / zh_TC 文案；扫描只读取内核邻居表，不修改任何规则，
  扫描结果仍需确认保存并重启 VPN 后生效。

同一版本的后端修复（`patches/0038-root-stale-tproxy-recovery.patch`）：

- 根因：TPROXY/hybrid/tether 用 `hev-socks5-tproxy` 校验 pid 文件里的
  `/data/local/tmp/bettbox-hev-tproxy` 进程，字符串永远不匹配；校验失败
  后又删除 pid 文件，旧监听器继续占用 7895/7896，之后每次启动都在
  `spawn_child` 阶段失败，只留下 `cannot start hev-socks5-tproxy`。
- helper 的 marker 改为实际安装名 `bettbox-hev-tproxy`；启动 TPROXY、
  hybrid、tether 前先 `kill_pid_file`，再扫描 `/proc`，按 argv[0] 精确
  回收没有 pid 文件的孤儿监听器。这样从含错误的旧版本升级也能直接恢复，
  不需要重启手机。
- 安装 helper/监听器改为写同目录临时文件再 `rename`，运行中的旧二进制
  不会让安装报 `ETXTBSY`；新 helper 启动后即可回收旧进程。
- helper 状态文件报错时，Kotlin 日志附带 `root-tun.log` 尾部（子进程退出
  状态与 `hev-tproxy.log` 的 bind 错误），不再只显示最后一行。
- 新增 `helper/tests/stale-listener-test.c` 与
  `scripts/test-stale-listener.sh`：用真实子进程验证 marker 校验和
  `/proc` 扫描都能终止 argv[0] 匹配的监听器，且不误杀其他进程。

验证：

- 新增 `scripts/test-tether-clients.sh` 与 `TetherClientsTest.kt`：覆盖
  IPv4/IPv6、tether 前缀、`bt-pan` 精确匹配、大小写 MAC、无 lladdr、
  非法 MAC、去重、64 条上限，全部通过。
- `flutter analyze` 无问题；补丁栈重放 38/38。
- `scripts/test-stale-listener.sh` 通过；`test-tether-clients`、
  `test-root-access` 通过。

交付 APK（2026-12-13，full + slim 已发送）：

- full: `Bettbox-1.20.4-root.38-arm64-v8a.apk`, 50,780,646 字节,
  sha256 `86cd36b9db286832f032c5173f62e525d4ad340bd2e9d79d26f8b4b861db0870`；
  v2 签名, cert SHA-256 `857b5056…1278b9`。
- slim: `Bettbox-1.20.4-root.38-arm64-v8a-slim.apk`, 50,833,153 字节,
  sha256 `87b73796e81ac795f4105ebc0b98458ccf0b300290bd8e77c74db479c7729c91`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过，native-code 仅 `arm64-v8a`。
- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.38`,
  versionCode `2026120939`。
- bot5 outbox 于 2026-12-13 11:42:09 UTC 接受两文件。

## root.39 — 后端切换提速（2026-12-13）

设备日志（root.36，2026-12-13 19:01–19:04）显示每次切换后端耗时
15–23 秒。热点客户端扫描与陈旧监听器修复（root.38）不改变这段耗时：
真正的原因是规则安装/清理对每个 UID 段各起一个进程。

- REDIRECT：每个 UID 段 4 条 `iptables`（DNS UDP/TCP、TCP 重定向、
  QUIC REJECT），IPv6 防护再加 3 条；设备日志里
  `redir rules installed` 与上一条 `quic rules installed` 相差约 7 秒。
- TUN：每个 UID 段一条 `ip rule add`，v4+v6 共约 200 个进程，
  `activate()` 因此多等约 7 秒。
- TPROXY/hybrid：每个 UID 段 v4/v6 各 2 条 `MARK` 规则。
- 清理：`cleanup_access_prefs` 对每个 UID 段分别执行 v4/v6 的
  `ip rule del`，停止旧后端时又花约 10 秒。

实现（`helper/root-tun.c` 与
`patches/0039-root-tun2socks-rule-batching.patch`）：

- 新增 `iptables-restore --noflush` 批量写入：每个表一次进程，
  `COMMIT` 前整表事务提交；链的创建、清空、挂接和内核校验仍用原来的
  单条命令。
- 新增 `ip -batch` 批量写入 capture 规则；清理用 `ip -force -batch`
  忽略已不存在的 pref。
- 平台缺少 restore 工具或拒绝参数时，自动按行拆分回退到旧的单条
  执行，功能不受影响，只是恢复旧速度。
- 24 个 UID 段的回归：TUN 只发 1 个 `ip` 进程；REDIRECT 的逐段规则
  只占 2 个 v4 restore + 1 个 v6 restore，直接 `iptables` 调用保持在
  固定开销（创建/挂接/校验）。
- 新增 `helper/tests/rule-batch-test.c` 与
  `scripts/test-rule-batching.sh`，用 PATH 中的桩程序验证批量文件内容、
  调用次数和强制清理；`test-stale-listener`、`test-tether-clients`、
  `test-root-access` 继续通过。

TUN2SOCKS 的规则由脚本安装，不经过 helper，因此同一版本新增
`patches/0039-root-tun2socks-rule-batching.patch`：

- `install_access_rules` / `delete_access_rules` 把全部 UID 段写入一个
  文件，v4/v6 各一次 `ip -batch`；清理加 `-force` 忽略已不存在的 pref。
- `install_dns_ranges` 生成 `*nat ... COMMIT` 文件，v4/v6 各一次
  `iptables-restore -w 2 --noflush`，不再为每段起两个 `iptables`。
- restore 工具缺失或拒绝参数时逐行回退到原命令；`ip -batch` 失败时也
  逐行重放，功能不受影响。
- 主机回归新增 `scripts/test-tun2socks-batch.sh`（24 段：1 次 `ip`、
  1 次 restore、强制清理与两条回退路径）；`test-tun2socks-dns.sh` 的桩
  补上 restore 工具并断言批量路径，同时修正为优先选用 `work/Bettbox-*`，
  避免误测 `work/redir` 下的旧副本。

验证：

- 九个主机回归全部通过：`test-rule-batching`、`test-tun2socks-batch`、
  `test-tun2socks-dns`、`test-root-access`、`test-stale-listener`、
  `test-tether-clients`、`test-root-capture-policy`、`test-root-uid`、
  `test-root-dns6`。
- 补丁栈 39/39 重放通过（逐补丁 `git apply --check` + 实际应用）。
- `scripts/build.sh` 全量构建通过：`verify-apk` ok、v2 签名、16 KB ELF
  对齐、仅 `arm64-v8a`；APK 内 `assets/root/tun2socks.sh` 已含批量路径，
  helper sha256 `270594abdbdd94abfdc6215735ca794b05774f6cc17d1f3219479f30422728c8`。
- slim 通过同一 `verify-apk --slim` 门槛（v2+v3 签名、16 KB 对齐、
  ≤50 MiB）。

交付 APK（2026-12-13，full + slim 已发送）：

- full: `Bettbox-1.20.4-root.39-arm64-v8a.apk`, 50,785,094 字节,
  sha256 `0753dc50a9db4e4e77f4ade216aefe366136c8996333aa44d8d7b1656267148b`；
  v2 签名, cert SHA-256 `857b5056…1278b9`。
- slim（安装用）: `Bettbox-1.20.4-root.39-arm64-v8a-slim.apk`,
  50,837,249 字节, sha256 `23d6eb0006b59436de874e5dd4c2854dd685400c21ad576ecf0b0cada1865d54`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过，native-code 仅 `arm64-v8a`。
- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.39`,
  versionCode `2026120940`。
- bot5 单文件发送：slim 于 2026-12-13 12:41:07 UTC 发送成功，full 于
  12:41:51 UTC 发送成功。两个 ~50 MiB APK 不能合并成相册
  （`sendMediaGroup` 总大小超限会返回 413），必须逐个
  `sendDocument`。

## root.103 — 热重载/热切换清理、UID 0 DNS 与新 release 签名（2026-12-25）

用户报告：

- 分应用代理修改后热重载没有作用；
- 未开系统代理却仍有代理残留，热切换似乎不干净；
- 规则/全局模式下 Google Play 更新一直卡住等待，VPN 与全局模式正常；
- slim 版本没有必要，签名不要再用默认签名。

修复（补丁 0085–0088，共 72 个补丁 0001–0088）：

- 0085 访问控制热重载：`VpnSetting.onUpdate` 在有效 ROOT 访问选择变化时
  防抖 300 ms 调用 `scheduleRootAccessReload()`，不再等 `AccessView`
  销毁；`sameRootSelection` 与 `RootCapturePolicy.sameEffectiveAccess`
  只比较 helper 实际安装的规则（关闭开关时忽略模式和两份列表，启用时只
  看当前模式的活动有序列表），排序、过滤、手动输入和非活动列表不触发。
- 0086 热切换/停止清理：`VpnPlugin` 引入 `captureEpoch`、统一
  `teardownRuntime()` 与绑定生命周期锁；切换或停止时无条件清理两个
  service、解绑并释放 fd，清理 watcher、通知、helper 与 tether 残留；
  绑定超时/失败与过期 `onServiceConnected` 都会解绑；
  `RootPlugin.takeTunFd()` 改用 `AtomicInteger` 原子取走；两个 service
  的通知平台调用使用固定锁序
  `notificationPlatformLock -> notificationLock`，并在停止时清理
  wake lock、receiver 与待发速度通知。
- 0087 release 签名：`android/app/build.gradle.kts` 仅在 release 构建且
  keystore 与签名属性齐全时配置 release signingConfig，缺少时在
  `taskGraph.whenReady` 直接失败，不回退 debug 签名；`scripts/build.sh`
  强制 `ANDROID_KEYSTORE_BASE64` / 密码 / alias / key 密码。
- 0088 UID 0 DNS：`helper/root-tun.c` 与 `tun2socks.sh` 在访问控制关闭
  （`all`，全量捕获）时不再对 UID 0 的 DNS 加 `RETURN`，改为与捕获区间
  一样添加 UDP/TCP :53 DNAT，并在 helper 内核 `-C` 校验与 `tun2socks.sh`
  规则计数中包含 UID 0 区间；allow/deny 保持 UID 0 的 `RETURN`。
- 新 release 签名：生成独立 4096-bit RSA keystore（alias
  `bettbox-release`，证书 SHA-256
  `d7602d9794a27dc7a7b0a7eec20f3a1099930d0dae5b3864f7385d621ba8201d`，
  有效期至 2054-05-12），私钥与密码仅保存在本地
  `~/.config/bettbox-release/` 与 CI 仓库 secrets；仓库不包含私钥。
  旧版（root.102 及更早）证书不同，升级必须先卸载，本地数据会丢失。
- 移除 `scripts/slim-apk.sh`、CI slim 构建步骤/资产与发布说明；只发布
  上游 8 个 Android 变体 APK、同名 `.sha256` sidecar 与 `sha256sums.txt`。

本地回归（2026-12-25）：

- `test-root-capture-policy.sh`（96 项通过，覆盖 effective access、service
  选择与切换 teardown 决策）、`test-root-access.sh`（含 allow/deny/all 与
  UID 0 断言）、`test-root-dns6.sh`、`test-tun2socks-dns.sh` 均通过；
- `test-tun2socks-batch.sh`（含 UID 0 规则计数与 DNAT 断言）、
  `test-root-uid.sh`、`test-root-uid-lookup.sh`、`test-root-ipv6-failclose.sh`、
  `test-tether-clients.sh`、`test-rule-batching.sh`、`test-stale-listener.sh`、
  `test-tether-sysctl.sh`、`test-ndk-match.sh`、`test-hev-tproxy.sh`、
  `test-hev-tunnel.sh`、`test-hev-tproxy-shape.sh` 均通过；
- 补丁栈 0001–0088 在干净 v1.20.5-pre2（`0574c713`）与 v1.20.5
  （`1424c808`）树 `git am --3way` 均通过；`bash -n` 与 `git diff --check`
  通过。

### v1.20.6 重放与编译修复（2026-12-26）

- 上游发布 v1.20.6（`95850991cba269a3ddbe36f1d49cf010a37d9598`，
  versionCode `2026122401`）后 CI 定时构建失败；在全新的 v1.20.6 树上
  重放 72 个补丁（保留原文件名/编号 0001–0088 及 0035–0037 的 l10n
  改动），解决 `VpnPlugin.kt`、`BettboxVpnService.kt`、`lib_android.go`
  等上下文冲突。冲突解决中没有遗留冲突标记。
- 首次 v1.20.6 构建暴露三处 SDK 36 Kotlin 编译错误并在 0086 中修复：
  - `VpnPlugin.connection` 显式声明为 `ServiceConnection`，避开对象
    初始化器内自引用导致的递归类型推断；
  - `BettboxService.onStartCommand` 只对 `intent == null` 调用
    `ColdStart.resume()`，移除普通 `Service` 上不存在的
    `SERVICE_INTERFACE` 引用；
  - `BettboxVpnService` 保留上游带条件的 `setHttpProxy(...)` 调用；
    compileSdk 36 将参数标注为非空，`setHttpProxy(null)` 无法编译。
- 验证：
  - 72 个补丁在干净 v1.20.6 工作树 `git am --3way` 全部成功，应用后
    工作树与重放分支逐字节一致（含 `lib/l10n` 生成文件）；
  - 主机/源码树回归 15 个脚本全部通过：`test-hev-tproxy.sh`、
    `test-hev-tunnel.sh`、`test-hev-tproxy-shape.sh`、`test-root-dns6.sh`、
    `test-rule-batching.sh`、`test-stale-listener.sh`、
    `test-tether-sysctl.sh`、`test-ndk-match.sh`、`test-root-uid.sh`、
    `test-root-uid-lookup.sh`、`test-tun2socks-dns.sh`、
    `test-tun2socks-batch.sh`、`test-root-ipv6-failclose.sh`、
    `test-root-capture-policy.sh`、`test-tether-clients.sh`（TUN2SOCKS
    脚本显式指向 v1.20.6 树）；CI 的 test job 也全绿。

CI 与发布（2026-12-26）：

- CI run `51875751564`（head `7e63be4`）对 `tag=v1.20.6`、
  `root_rev=103` 运行，check、test、8 个 build 矩阵与 publish 全部
  success；`2026-12-26 01:27:32 UTC` 发布
  `root-v1.20.6-r103`（非 prerelease）。
- 产物：8 个 APK、8 个同名 `.sha256` sidecar、`sha256sums.txt`；
  package `com.appshub.bettbox.root`，versionName
  `1.20.6-root.103`，versionCode `2026122504`。`sha256sums.txt`
  sha256 为 `66363d0bf19facf80c1cade849f3dce67fb00e744d1c3cff6531b1b70e335bac`。
- 完整资产清单（字节与 sha256，与 `sha256sums.txt` 一致）：
  - `Bettbox-1.20.6-root.103-android-arm64-v8a.apk` — 49,463,004 B —
    `769ca6938b6fdefa628dd46f7d50a3d98c0bb2cd1d4ae6f858d6d2199efd599e`
  - `Bettbox-1.20.6-root.103-android-armeabi-v7a.apk` — 50,070,036 B —
    `f92261345704ca4687e8874f7f30f6d372df09900cef708501d2b181099c014d`
  - `Bettbox-1.20.6-root.103-android-x86_64.apk` — 51,436,498 B —
    `388f045d62c89c876757ee7346dc60bbbe0917dfdfb85f059230fc2401300a49`
  - `Bettbox-1.20.6-root.103-android-universal.apk` — 115,426,304 B —
    `c1ad30502d1374bc8db47acc987230026bddf9a87eef48e52057b9c0a5b05415`
  - `Bettbox-1.20.6-root.103-android-standard-arm64-v8a.apk` — 59,597,084 B —
    `d687b59c68269fbf3da748ecb7c8c9ae777f6a08fe413802dd00911a746b5356`
  - `Bettbox-1.20.6-root.103-android-standard-armeabi-v7a.apk` — 59,975,076 B —
    `3ff4dcb3544bacab750487b2b7526f696ac4a89a0cd5636ad269cdc23512616b`
  - `Bettbox-1.20.6-root.103-android-standard-x86_64.apk` — 62,028,158 B —
    `2c618c64e835c6e3cba1993df6c47f6d990c3a13989eac604d82b09e62ffa446`
  - `Bettbox-1.20.6-root.103-android-standard-universal.apk` — 146,057,040 B —
    `aff07ebb9bd0e9f1c59331eaed428af3531d67afd9873f907ce89136ca62f7bc`

## root.102 — 有界合并 UID 查询与非阻塞关闭（2026-12-20 / 2026-12-21）

用户报告（full 版）：REDIRECT 运行一段时间后可能断流，进程内存增长到约
100 MB；尝试切换后端会恢复（实际又未切换），此时尝试关闭会无响应。

根因：

- `RootUidResolver.lookup()` 在 `synchronized(lock)` 内同步执行 root
  shell 的 `/proc/net/{tcp,tcp6,udp,udp6}` 查询（50 ms 快照缓存，
  400/1000 ms 查询超时）。Go 核心在每条新连接建立后同步解析进程 UID；
  一旦某次 `su` 查询变慢或超时重启，所有连接都排在同一把锁后。
- Go `TunHandler` 在这条解析回调路径上先 `Acquire` 一个 4 许可信号量，
  阻塞在慢查询期间占住许可，后续回调排队；`close()` 又要取得 4 个许可，
  排在已经排队的回调后面，导致关闭线程挂住；积压的回调与连接状态同时
  造成 Go 堆持续增长。
- 活跃 JNI 回调仍可能访问 callback 的全局引用，直接关闭会在回调退出前
  释放引用；需要在移除 hook 后等待活跃回调自然退出再释放。

改动（`patches/0084-root-bound-uid-resolver-and-teardown.patch`，4 个
文件）：

- 新增 `android/.../plugins/RootUidLookup.kt`：按 TCP/UDP 单飞合并并发
  未命中；每个调用方最多等待 100 ms，超时返回 `-1` 让连接正常走；
  查询失败或超时后 1 s 内直接退避，不再为每条连接重启 `su`；50 ms
  快照缓存；`stop()` 立即唤醒所有等待者、清空缓存并丢弃正在运行的
  查询结果，不等待 shell I/O。
- `RootUidResolver.kt` 委托 `RootUidLookup`，不再持有跨 shell 查询的锁；
  `stop()` 先唤醒等待者，再关闭 shell handle，不等待查询线程结束。
- 新增 `core/callback_gate.go`：计数活跃 JNI 回调；`enter()` 在关闭后
  直接拒绝，`close()` 标记关闭后立即返回 `done` channel，最后一个活跃
  回调 `leave()` 时才关闭 `done`；`close()` 幂等可并发调用。
- `core/lib_android.go`：解析进程 UID 的路径改用
  `resolveLimit.TryAcquire(1)`，拿不到许可立即 fail-open，不再排队；
  `protect` 使用独立的可取消 `protectLimit.Acquire(t.ctx, 1)` 并持有
  callback gate；`TunHandler.close()` 先移除 tun hook、取消上下文、立即
  返回，释放 JNI 全局引用的 goroutine 等待 `gate.close()` 的 `done` 后
  再执行，避免阻塞关闭也避免 use-after-free。
- 新增宿主回归 `scripts/tests/RootUidLookupTest.kt`（29 项：
  `RootUidLookup` 并发合并、100 ms 有界 fail-open、1 s 失败退避、
  50 ms 缓存与 `stop()` 唤醒）、`scripts/tests/CallbackGateTest.go`
  （3 项：无活跃回调立即完成、关闭不阻塞活跃回调、等待所有活跃回调
  退出后完成且并发幂等），由 `scripts/test-root-uid-lookup.sh` 编译/运行
  真实源码并校验 `lib_android.go` / `RootUidResolver.kt` 接线；已接入
  `.github/workflows/build.yml` 的源树回归。

验证（2026-12-20 预发行版 / 2026-12-21 正式版）：

- 预发行版 CI run `50610477990`（head `5dc1402`）check + test + 8 个
  build + publish 全部 success；`2026-12-20 10:10:42 UTC` 发布
  GitHub pre-release `root-v1.20.5-pre2-r102`，9 个 APK、9 个 `.sha256`
  sidecar 与 `sha256sums.txt`（sha256
  `80f6c39fe2c1c2edd31bbb45c32cc12df8467fe0d3bd24ba1db385552d43648b`）。
- 正式版 CI run `50707852618`（head `5dc1402`）check + test + 8 个
  build + publish 全部 success；`2026-12-21 01:40:51 UTC` 发布
  `root-v1.20.5-r102`（非 prerelease），9 个 APK、9 个 `.sha256` sidecar
  与 `sha256sums.txt`（sha256
  `ca6a41845822029f9a0e9e069616503bad70dad6ea831e39908d9d45d2d4b904`）。
- 两个 release 的 19 个资产均已下载：`sha256sum -c sha256sums.txt` 与
  逐个 sidecar 校验全部 OK；18 个 APK 分别通过 `scripts/verify-apk.sh`：
  - 预发行版 9 个：package `com.appshub.bettbox.root`，versionName
    `1.20.5-pre2-root.102`，versionCode `2026121003`；
  - 正式版 9 个：versionName `1.20.5-root.102`，versionCode
    `2026121903`；
  - 共同项：v2 签名（slim 另有 v3），cert SHA-256
    `857b50567c1c95dfccb7f1c4468c2d930c769accc99eec03de90349f0b1278b9`，
    `zipalign -P 16 4`，64 位库 16 KB ELF 对齐，四个 exec helper 均为
    入口非 0 的 PIE，ABI 集合与变体一致，slim ≤ 52428800 B。
  - 普通版 `libmeta.so` tags：
    `no_easytier,no_tailscale,no_zerotier,no_fake_tcp,with_low_memory`；
    standard `libmeta.so` tags：`with_gvisor`。
  - 预发行版与正式版的普通 arm64 full/slim `classes.dex` 均含
    `RootUidLookup` / `RootUidResolver`。
- 已发送产物（bot5，单文件分别发送；两个 ~50 MiB 文件不能合并成相册）：
  - 预发行版 full `Bettbox-1.20.5-pre2-root.102-android-arm64-v8a.apk`，
    49,367,420 B，sha256
    `cf173af8ca6aaf262a2556e5e3e53ab8f4a952c8e103b414fdcd0f3d43e7f49a`，
    `2026-12-21 01:34:53 UTC` 发送成功；
  - 预发行版 slim
    `Bettbox-1.20.5-pre2-root.102-android-arm64-v8a-slim.apk`，
    49,420,647 B，sha256
    `2a3de87468f263440017ae37429a15d0fa76c2fb09e8126e809acb70416ac806`，
    `2026-12-21 01:34:58 UTC` 发送成功；
  - 正式版 full `Bettbox-1.20.5-root.102-android-arm64-v8a.apk`，
    49,428,528 B，sha256
    `a3510d01d60a4ae188dc6f146e089b82b938808b8c3d1cc27f0a507f221d9d51`，
    `2026-12-21 01:44:38 UTC` 发送成功；
  - 正式版 slim `Bettbox-1.20.5-root.102-android-arm64-v8a-slim.apk`，
    49,482,087 B，sha256
    `1721dab96e4a3a0817c08fe12eca1ed456e1165a479c5dd47d2c6f09e7c5af0f`，
    `2026-12-21 01:44:41 UTC` 发送成功。
- slim 比 full 约大 53 KiB（pre2 +53,227 B、stable +53,559 B）：当前
  full 已只含 `arm64-v8a`，没有多余 ABI 可删；`slim-apk.sh` 重新
  `zipalign` + `apksigner sign` 后带上了 v1 JAR 签名条目
  `META-INF/MANIFEST.MF`、`ANDROIDD.SF`、`ANDROIDD.RSA`（压缩后约
  57 KB），同时少了 SourceStamp（签名块净小 8 KiB），所以体积净增约
  53 KiB；功能相同且仍低于 Bot API 50 MiB 上限。
- 完整发布资产清单（每个 APK 均附同名 `.sha256` sidecar）：
  - `root-v1.20.5-pre2-r102`（`sha256sums.txt` sha256
    `80f6c39fe2c1c2edd31bbb45c32cc12df8467fe0d3bd24ba1db385552d43648b`）：
    - `Bettbox-1.20.5-pre2-root.102-android-arm64-v8a.apk` — 49,367,420 B —
      `cf173af8ca6aaf262a2556e5e3e53ab8f4a952c8e103b414fdcd0f3d43e7f49a`
    - `Bettbox-1.20.5-pre2-root.102-android-arm64-v8a-slim.apk` —
      49,420,647 B —
      `2a3de87468f263440017ae37429a15d0fa76c2fb09e8126e809acb70416ac806`
    - `Bettbox-1.20.5-pre2-root.102-android-armeabi-v7a.apk` — 49,957,944 B —
      `c94f2de512b42569b6727e8ca5d6d8855965ea73ce15b984a2cff4e4fa4273ef`
    - `Bettbox-1.20.5-pre2-root.102-android-x86_64.apk` — 51,333,402 B —
      `19bb2382d0d33c83a38981511a5e8365502453e812365c290bdd1015e4fa8d6d`
    - `Bettbox-1.20.5-pre2-root.102-android-universal.apk` — 115,138,460 B —
      `c137ee7c6f7de60696650cfa2e47d49faa973e03c9cd6a85f22ed5af8aa7cec9`
    - `Bettbox-1.20.5-pre2-root.102-android-standard-arm64-v8a.apk` —
      57,550,344 B —
      `b38391f9a174e5bdb238e94e3eb1f43cb4033bdae73a500fef48954617401ba9`
    - `Bettbox-1.20.5-pre2-root.102-android-standard-armeabi-v7a.apk` —
      57,876,964 B —
      `4750e7ab612cf790613dc91f8be1f93d8a950063c95b87a09088b5ac12e95ff6`
    - `Bettbox-1.20.5-pre2-root.102-android-standard-x86_64.apk` —
      59,841,274 B —
      `efd59cdb9f7466abee838f1444575f71e0446b253093ca9c463bb4ef7102c51b`
    - `Bettbox-1.20.5-pre2-root.102-android-standard-universal.apk` —
      139,748,332 B —
      `bbdf7f86a8080509398935d5e8950bd6021218c5b3cbfb60917d1a3c36103405`
  - `root-v1.20.5-r102`（`sha256sums.txt` sha256
    `ca6a41845822029f9a0e9e069616503bad70dad6ea831e39908d9d45d2d4b904`）：
    - `Bettbox-1.20.5-root.102-android-arm64-v8a.apk` — 49,428,528 B —
      `a3510d01d60a4ae188dc6f146e089b82b938808b8c3d1cc27f0a507f221d9d51`
    - `Bettbox-1.20.5-root.102-android-arm64-v8a-slim.apk` — 49,482,087 B —
      `1721dab96e4a3a0817c08fe12eca1ed456e1165a479c5dd47d2c6f09e7c5af0f`
    - `Bettbox-1.20.5-root.102-android-armeabi-v7a.apk` — 50,024,480 B —
      `736b0ac6ad6117a1d749919b817ca6b85951fb08a41c2ab9b921d881a9853098`
    - `Bettbox-1.20.5-root.102-android-x86_64.apk` — 51,401,654 B —
      `dbd5a858db06377c675310e1543b1fadfbc5e219335b75bf0d5f311efe83e4f2`
    - `Bettbox-1.20.5-root.102-android-universal.apk` — 115,316,840 B —
      `b65990f09015e1ee791f7b12f6b632bc340938a46a7a0de296fcc4b57df6e9f2`
    - `Bettbox-1.20.5-root.102-android-standard-arm64-v8a.apk` — 57,611,484 B —
      `8b3b3d23dff84e94e1dc478b69b85f68638158a4564bf452160d02d2fea163ad`
    - `Bettbox-1.20.5-root.102-android-standard-armeabi-v7a.apk` —
      57,943,636 B —
      `9dc699eea5c8bd5823615b4db5e7c7802e8275b1000520e64f20da411a3c275c`
    - `Bettbox-1.20.5-root.102-android-standard-x86_64.apk` — 59,910,790 B —
      `e4f10eded545c660b4eda23bf30e8a9d6d0b6dccb9ede97ee2add913b491f8ea`
    - `Bettbox-1.20.5-root.102-android-standard-universal.apk` —
      139,928,112 B —
      `800f988c239eeadd854e4b2ebf406b1eb959e88fb5e4aad31ad6b0ebbf8b638e`

## root.101 — 构建上游全部 Android 变体与 ABI 过滤（2026-12-20）

目标：除普通 arm64 full/slim 外，把上游 Android 版本矩阵全部构造并发布
（普通 `android` 与 `standard` × `arm64-v8a` / `armeabi-v7a` / `x86_64` /
`universal`）。standard 版带 gVisor，arm64 约 57 MiB，超过 Telegram 单文件
50 MiB 上限，因此只为普通 arm64 生成 slim；9 个全量 APK、9 个 `.sha256`
sidecar 与 `sha256sums.txt` 全部放入 release。

改动：

- 新增 `patches/0083-root-select-abi-filters.patch`：Gradle 的
  `ndk.abiFilters` 不再写死 `arm64-v8a`，改为读取
  `BETTBOX_ABI_FILTERS`（逗号分隔，默认 `arm64-v8a`）。单 ABI 构建传一个
  ABI，universal 传 `arm64-v8a,armeabi-v7a,x86_64`；仍配合
  `-Pdisable-abi-filtering=true`，避免插件 AAR 带入没有 Flutter 引擎的 ABI。
- `scripts/build.sh` 支持 `ABI=arm64-v8a|armeabi-v7a|x86_64|universal`
  与 `STANDARD=true|false`：普通版传 `--dart-define=APP_ENV=pre|stable`，
  standard 追加 `APP_STANDARD=true`，产物沿用上游文件名并带 root 修订号：
  `Bettbox-<upstream>-root.<N>-android[-standard]-<abi>.apk`。
  `APP_ASSET_SUFFIX` 仍不设置，因此应用内更新继续关闭。
- 构建并 vendored `armeabi-v7a` / `x86_64` 的 `libhev-socks5-tunnel-cli.so`、
  `libhev-socks5-tproxy-cli.so`、`libbpf2socks.so`（均为 16 KB 对齐的 PIE
  可执行 helper）；`build-hev-tunnel.sh` / `build-hev-tproxy.sh` 按 ABI
  构建，`root-tun.c` 由 `build.sh` 为所选 ABI 编译。
- `scripts/slim-apk.sh` 对任意 full APK 生成同目录 `*-slim.apk`（剔除非
  arm64 库并压缩资源，仍保留可执行 helper 与 16 KB 对齐）；CI 只在普通
  arm64 任务调用一次。standard 不生成 slim。
- `.github/workflows/build.yml`：`build` job 改为 8 项矩阵
  （`variant/android|android-standard` × `abi/arm64-v8a|armeabi-v7a|x86_64|universal`
  与 `standard/false|true` 一一对应），`test` 跑主机回归，`publish`
  检查 9 个 APK + 9 个 `.sha256` + `sha256sums.txt` 齐全后发布
  `root-<tag>-r<N>`，上游为预发行版时加 `--prerelease`。
- `scripts/verify-apk.sh` 扩展发布门槛：支持 `--abis CSV`、`--slim` 与
  大小上限，检查包名、versionName/versionCode、ABI 集合、v2 签名、16 KB
  zip/ELF 对齐、四个 exec helper 的 PIE 形状与 `arm64-v8a` 的 root helper；
  `scripts/check-apk-align.sh` 适配多 ABI。
- root.100 的 0078–0082（顶部循环加载条 / 热切 ROOT 后端进度条）未单独
  发布，与 0083 合并为 root.101；root.100 的 CI 在发布前取消，无 release
  或 tag。

验证（2026-12-20）：

- 67 个补丁（0001–0083）在干净 v1.20.5-pre2（`0574c713`）与 v1.20.5
  （`1424c808`）树 `git am --3way` 均通过。
- 预发行版 CI run `50604278614`（head `1693894`）check + test + 8 个
  build + publish 全部 success；`09:11:02 UTC` 发布 GitHub pre-release
  `root-v1.20.5-pre2-r101`。
- 正式版 CI run `50605816677`（head `1693894`）check + test + 8 个
  build + publish 全部 success；`09:24:13 UTC` 发布
  `root-v1.20.5-r101`（非 prerelease）。
- 两个 release 的全部 APK、`.sha256` sidecar 与 `sha256sums.txt` 均已
  下载：`sha256sum -c sha256sums.txt` 与逐个 sidecar 校验全部 OK。
- 全部 18 个 APK 分别通过 `scripts/verify-apk.sh`：
  - 预发行版 9 个：package `com.appshub.bettbox.root`，versionName
    `1.20.5-pre2-root.101`，versionCode `2026121002`；
  - 正式版 9 个：versionName `1.20.5-root.101`，versionCode
    `2026121902`；
  - 共同项：v2 签名（slim 另有 v3），cert SHA-256
    `857b50567c1c95dfccb7f1c4468c2d930c769accc99eec03de90349f0b1278b9`，
    `zipalign -P 16 4`，64 位库 16 KB ELF 对齐，四个 exec helper 均为
    入口非 0 的 PIE，ABI 集合与变体一致，slim 49469799 B ≤ 52428800 B。
  - 普通版 `libmeta.so` tags：
    `no_easytier,no_tailscale,no_zerotier,no_fake_tcp,with_low_memory`；
    standard `libmeta.so` tags：`with_gvisor`。
  - 普通 arm64、slim、standard arm64 的 `libapp.so` 均含
    `[app/RootSwitch] start backend=` 与 `[app/RootSwitch] done backend=`；
    所有 normal/standard APK 内置对应 ABI 的 Flutter `libapp.so`。
- 已发送产物（bot5，单文件分别发送；两个 ~50 MiB 文件不能合并成相册）：
  - 预发行版 full `Bettbox-1.20.5-pre2-root.101-android-arm64-v8a.apk`，
    49,362,952 B，sha256
    `f2269a75149e5bf0004e3ff794f2937920e9f32b755d65d232892076a9e3abd7`，
    `09:13:00 UTC` 发送成功；
  - 预发行版 slim `Bettbox-1.20.5-pre2-root.101-android-arm64-v8a-slim.apk`，
    49,416,551 B，sha256
    `dacf87b31e0ec793d70f16398b10ccf83b8e1cece2d590aa6f92d4d15eb610b5`，
    `09:13:03 UTC` 发送成功；
  - 正式版 full `Bettbox-1.20.5-root.101-android-arm64-v8a.apk`，
    49,416,056 B，sha256
    `a1f581771b0fe637047082fd376595190fc4c6de6ccac01c1d52e165ac75a0e0`，
    `09:26:11 UTC` 发送成功；
  - 正式版 slim `Bettbox-1.20.5-root.101-android-arm64-v8a-slim.apk`，
    49,469,799 B，sha256
    `0c4753243e03a4a869b92ea459c35ab86a864e875251e7523880583bd201a0d7`，
    `09:26:14 UTC` 发送成功。
- 完整发布资产清单（每个 APK 均附同名 `.sha256` sidecar）：
  - `root-v1.20.5-pre2-r101`（`sha256sums.txt` sha256
    `e74ac3f2356dd423279ceebf38f80456f5aeedbfdeb58d8abb4e9980125efa0c`）：
    - `Bettbox-1.20.5-pre2-root.101-android-arm64-v8a.apk` — 49,362,952 B —
      `f2269a75149e5bf0004e3ff794f2937920e9f32b755d65d232892076a9e3abd7`
    - `Bettbox-1.20.5-pre2-root.101-android-arm64-v8a-slim.apk` — 49,416,551 B —
      `dacf87b31e0ec793d70f16398b10ccf83b8e1cece2d590aa6f92d4d15eb610b5`
    - `Bettbox-1.20.5-pre2-root.101-android-armeabi-v7a.apk` — 49,952,804 B —
      `dc9e251a7daa81342a7a85ae0b46d8ed224539b3e4f246174002564169c71a95`
    - `Bettbox-1.20.5-pre2-root.101-android-x86_64.apk` — 51,329,158 B —
      `6d69939c4c8be2aae10115d34f85b9f9b758421705aed47b9594d3b33d464c9e`
    - `Bettbox-1.20.5-pre2-root.101-android-universal.apk` — 115,127,188 B —
      `a73628a8fa6219c44c1d85b10470474183ecc81a907f5cf1cb9037bdb4e6d6af`
    - `Bettbox-1.20.5-pre2-root.101-android-standard-arm64-v8a.apk` —
      57,546,988 B —
      `cd71ee95755f4306ea0463d73a2afa8e1c565ca28f47241262cf39f7b66fa99`
    - `Bettbox-1.20.5-pre2-root.101-android-standard-armeabi-v7a.apk` —
      57,872,412 B —
      `fe04f9d24fc3d9d2c747e4c30b8d442ac60b54e526c6888012b7d330ef2a78c1`
    - `Bettbox-1.20.5-pre2-root.101-android-standard-x86_64.apk` —
      59,837,710 B —
      `7853e80d5bd5131610fce4b7c464b6e827526df5d64fe938cc3cf3f463fc90e5`
    - `Bettbox-1.20.5-pre2-root.101-android-standard-universal.apk` —
      139,739,328 B —
      `13e04382a93fe543e4d2981094044b812d83750573f795bb85f9f872819c611d`
  - `root-v1.20.5-r101`（`sha256sums.txt` sha256
    `93fd107937436cc3942d10b5484e599459a424b78a3d11a5cf221b9560231db8`）：
    - `Bettbox-1.20.5-root.101-android-arm64-v8a.apk` — 49,416,056 B —
      `a1f581771b0fe637047082fd376595190fc4c6de6ccac01c1d52e165ac75a0e0`
    - `Bettbox-1.20.5-root.101-android-arm64-v8a-slim.apk` — 49,469,799 B —
      `0c4753243e03a4a869b92ea459c35ab86a864e875251e7523880583bd201a0d7`
    - `Bettbox-1.20.5-root.101-android-armeabi-v7a.apk` — 50,012,128 B —
      `cd2805801a553bbc9fa917fe5b983ab4ce49ee1a0733d2082c7b8b8190b72e58`
    - `Bettbox-1.20.5-root.101-android-x86_64.apk` — 51,390,114 B —
      `421d50fe23116c0c9b799772c86aebe48895ea7d09faf242f58959f3fd73bd77`
    - `Bettbox-1.20.5-root.101-android-universal.apk` — 115,300,860 B —
      `de9919ee15e1e9f81ea36245bfd208598b52ed6aac69ed5604b35cd2b03ac82d`
    - `Bettbox-1.20.5-root.101-android-standard-arm64-v8a.apk` — 57,597,060 B —
      `36f0466f521ef3de0b44c0e9e3dc5b32dda417acf4ce88e45012d3a8132b31d8`
    - `Bettbox-1.20.5-root.101-android-standard-armeabi-v7a.apk` —
      57,930,952 B —
      `050f27da2341d8f870be5c1f9da66648fcc48360da713911a2d02a9f7fe2912e`
    - `Bettbox-1.20.5-root.101-android-standard-x86_64.apk` — 59,900,110 B —
      `309de5fe92f792bfc3729f88ba1a0138e2c3f9883581a2c5772acfe0627bafe9`
    - `Bettbox-1.20.5-root.101-android-standard-universal.apk` —
      139,910,632 B —
      `d362c04b61884ab93dd656f8c3d473a732ec30d5c3e19591f0ec27eba9264fc2`

## root.100 — 热切换 ROOT 后端时显示顶部循环加载条（未发布，并入 root.101）

用户纠正：冷启动横条是原版自带，实际缺少的是**运行中热切换 ROOT
后端**时的顶部横向加载条。`RootModeTypeItem` 运行中通过
`AppController.switchRootBackend()` 调原生 `switchRootBackend`，该方法
此前直接等待 MethodChannel 返回，从未置 `loadingProvider`，
`CommonScaffold._buildLoading()` 因此不会画任何进度条；热切换本身要
拆装捕获层，可能持续数秒到十几秒，用户只看到界面像卡住。

改动（0080–0082）：

- 0080 撤销 0079 的 `EntryLoadingGate` 后台返回条及其测试，应用从后台
  返回不再额外弹 1200 ms 入口条。
- 0081 撤销 0078 的 `startupLoading` 启动包装、`init()` 强制最短可见
  逻辑与相关测试，恢复原版冷启动流程；保留 `LoopingLoadingBar` 和
  `CommonScaffold._buildLoading()` 的普通加载状态循环条（
  `AnimationBehavior.preserve`，系统关闭动画时仍可见），热重载继续画
  6 dp 满格确定条。
- 0082 新增 `lib/state/loading_pulse.dart`：`LoadingPulse.run()` 在异步
  操作期间置 true，并用并行最短计时保证至少显示 1200 ms，操作更快时
  等满再收起，超过或抛错也不会卡住；`AppController.switchRootBackend()`
  用 `LoadingPulse` 包住原生热切换，设置/清理 `loadingProvider`，成功
  时继续 `addCheckIpNumDebounce()`，并输出
  `[app/RootSwitch] start backend=...` / `done backend=... ok=... elapsed=...ms`。
- 新增 `test/state/loading_pulse_test.dart`（三项）；
  `test/widgets/scaffold_test.dart` 覆盖 loadingProvider 显示循环条、桌面
  隐藏与热重载满格条；`test/widgets/loading_bar_test.dart` 继续覆盖几何和
  关闭动画时向右滑动。定向 `flutter test` 15 项全通过，`dart analyze` 无问题。
- 66 个补丁在干净 v1.20.5-pre2（`0574c713`）与 v1.20.5（`1424c808`）
  树 `git am --3way` 均通过，pre2 结果树与 rebased 树一致。
- root.100 的 CI 在发布前取消，没有生成 release 或 tag；上述补丁随后
  与新补丁 0083（按构建选择 ABI、完整上游 Android 变体矩阵）一起作为
  root.101 交付。

## root.99 — 从后台返回时也显示入口循环加载条（2026-12-20）

基于 root.98 交付后用户反馈「还是没有」继续排查：0078 只在 Dart 冷启动的
`AppController.init()` 期间置 `startupLoading`。Android 的
`MainActivity` 缓存 Flutter engine（`MAIN_ENGINE_ID`，
`shouldDestroyEngineWithHost() = false`），按返回键/回桌面只是把任务移到
后台；从最近任务或桌面再次进入时不会重跑 Dart `main()`/初始化流程，
`startupLoading` 不会重新置 true，入口横条因此不出现。

改动（0079，`lib/state/entry_loading.dart`、`lib/application.dart`）：

- 新增 `EntryLoadingGate`：仅当生命周期先经过 `paused` 或 `hidden` 再回到
  `resumed` 时，复用 `globalState.startupLoading` 显示入口条并保持 1200 ms；
  初次冷启动（没有后台转移）和仅 `inactive`（下拉通知栏/弹窗）不触发。
- 冷启动仍在进行（`startupLoading` 已为 true）时返回前台不重复触发也不
  提前收起；入口条显示中再次切后台返回会重新计满 1200 ms；`dispose`
  取消 timer，并只在 gate 自己持有加载状态时复位。
- `ApplicationState` 在 `initState` 创建 gate、`dispose` 释放；触发时写
  `[app/Entry] foreground bar start duration=1200ms`。
- 新增 `test/state/entry_loading_test.dart`（生命周期转移、最短可见、再次
  进入重新计时、冷启动保护）与 `test/widgets/entry_loading_bar_test.dart`
  （真实 `CommonScaffold` 顶栏在后台返回后出现 `LoopingLoadingBar`，
  1200 ms 后收起）。

验证（2026-12-20）：

- `dart analyze` 对改动与新增测试文件无问题；定向 `flutter test` 运行
  `entry_loading_test.dart`、`entry_loading_bar_test.dart`、
  `loading_bar_test.dart`、`scaffold_test.dart` 共 17 项全通过
  （整仓 `flutter test` 另有 16 项基线失败，来自缺失生成资产/原生库等，
  与本次 Dart 改动无关）。
- 63 个补丁在干净 v1.20.5-pre2（`0574c713`）与 v1.20.5（`1424c808`）
  树 `git am --3way` 均通过，对应源文件与 rebased 树一致。
- 预发行版 CI run `50567337457`（head `02b3203`）check + build 全绿，
  2026-12-20 `02:02:14 UTC` 发布 GitHub pre-release
  `root-v1.20.5-pre2-r99`；full `Bettbox-1.20.5-pre2-root.99-arm64-v8a.apk`
  49364072 B，sha256
  `94e5215c0e828b3a7ff592142c996d2794f23b23b089f9ded0758b8d6d282c18`；
  slim `Bettbox-1.20.5-pre2-root.99-arm64-v8a-slim.apk`，49416551 B，
  sha256 `49dcb21096419dbfdd89e973af854e85e1a8d515da095ce6871162d4e0b42e0d`；
  versionName `1.20.5-pre2-root.99`，versionCode `2026121000`；bot5 于
  `02:04:09 / 02:04:12 UTC` 分别发送 full 与 slim。
- 正式版 CI run `50567346815`（head `02b3203`）check + build 全绿，
  2026-12-20 `02:12:25 UTC` 发布 `root-v1.20.5-r99`；full
  `Bettbox-1.20.5-root.99-arm64-v8a.apk`，49416688 B，sha256
  `c9ab981128f8e0447dc6c8d83249e523d505eff9344de0521c7a4b09d6b3e425`；
  slim `Bettbox-1.20.5-root.99-arm64-v8a-slim.apk`，49469799 B，sha256
  `1c253728ca8d9fb90d766ab3de8473ffef22739a00522af7a4925ef2a9f25544`；
  versionName `1.20.5-root.99`，versionCode `2026121900`；bot5 于
  `02:12:57 / 02:13:00 UTC` 分别发送 full 与 slim。
- 全部产物 cert SHA-256 `857b5056…1278b9`，full/slim 均通过
  `verify-apk.sh`；`libapp.so` 已确认包含 `EntryLoadingGate`、
  `[app/Entry] foreground bar start duration=1200ms` 与
  `LoopingLoadingBar`。

## root.98 — 进入应用时的横向循环加载条（2026-12-18）

基于反馈「进入软件时会出现一个横向向右循环滑动的条，新版本仍然没有」
定位到 `CommonScaffold._buildLoading()`：原版只在 `loadingProvider` 为
true 时画不确定 `LinearProgressIndicator`，启动阶段该状态不稳定，且
系统关闭动画时不确定指示器可能只画零宽段，看起来完全没有条。

改动（0078，`lib/widgets/loading_bar.dart` 等）：

- 新增 `LoopingLoadingBar`：确定宽度的圆角段从左侧外沿单调扫到右侧外沿，
  1400 ms 循环；`AnimationBehavior.preserve` 不受系统关闭动画影响。
  几何计算抽成纯函数 `loadingBarSegmentWidth` / `loadingBarOffset`。
- `globalState.startupLoading` 独立于 `loadingProvider`，在
  `AppController.init()` 开始即置 true，`finally` 用不阻塞初始化的
  `Timer` 保证最短可见 1200 ms；其他加载操作清零不会提前隐藏启动条。
- `CommonScaffold._buildLoading()` 同时监听 `loadingProvider`、
  `startupLoading`、`hotReloading`，仅在移动端视图显示：热重载保持
  6 dp 满格确定条，启动和普通加载状态显示循环滑动条。
- 新增 `test/widgets/loading_bar_test.dart`（几何、单调向右、关闭系统
  动画仍滑动）与 `test/widgets/scaffold_test.dart` 用例（启动显示/收起、
  `loadingProvider`、桌面隐藏、热重载满格条）。

验证（2026-12-18）：

- `dart analyze` 对改动与测试文件无问题；`flutter test` 运行
  `loading_bar_test.dart` + `scaffold_test.dart` 共 13 项全通过
  （`FakeAccessibilityFeatures(disableAnimations: true)` 下位置持续右移）。
- 62 个补丁在干净 v1.20.5-pre2（`0574c713`）树 `git am --3way` 通过，
  结果树 `aa97edead3c53e108cf1bab7f36599b327c0ecdd` 与 rebased 源树一致。
- CI run `50226148765`（head `0ee58b18f6d69df74bfbfa0015a14805b691812f`）
  check + build 全绿，2026-12-18 `04:48:11 UTC` 发布 GitHub pre-release
  `root-v1.20.5-pre2-r98`。
- 下载后复检 `verify-apk.sh` 与 `verify-apk.sh --slim` 全过：
  versionName `1.20.5-pre2-root.98`，versionCode `2026120999`，cert
  `857b5056…1278b9`，v2 签名、zipalign `-P 16 4`、14 个库 16 KB ELF
  对齐、四个 helper PIE、slim 50 MiB 上限均通过。
- full `Bettbox-1.20.5-pre2-root.98-arm64-v8a.apk`，49356360 B，sha256
  `5ac12dbf732ef528f939d356d9d11828527a2df1cce5f28d37e1c608ecbdab28`；
  slim `Bettbox-1.20.5-pre2-root.98-arm64-v8a-slim.apk`，49408359 B，
  sha256 `85cc8e98fe825c18514a93e0f2c445087f2dabb73d2f11648870d59e7c91e368`。
- bot5 于 `14:31:14 / 14:31:19 UTC` 分别发送预发行版 full 与 slim。
- 上游随后发布正式版 v1.20.5（`1424c808`，上游 versionCode
  `2026121801`）。定时 CI run `50252246884`（head `0ee58b1`）在
  `07:56–08:05 UTC` 自动将 0001–0078 应用到正式版，check + build 全绿，
  `08:05:48 UTC` 发布 `root-v1.20.5-r98`；补丁栈未变，跟随上游版本
  更新仍为 root.98。
- 正式版下载后复检 `verify-apk.sh` 与 `verify-apk.sh --slim` 全过：
  versionName `1.20.5-root.98`，versionCode `2026121899`，cert
  `857b5056…1278b9`；full `Bettbox-1.20.5-root.98-arm64-v8a.apk`，
  49410788 B，sha256
  `80b466d52fd91d5f705b625aec477d2f4a81b34979ad2e5c45ec2dfece162938`；
  slim `Bettbox-1.20.5-root.98-arm64-v8a-slim.apk`，49461607 B，sha256
  `0f2d3fac2d5dde3fa5e2bc789ae829efcaf913d3ca19e4f520950a60b89ae212`。
- bot5 于 `14:34:12 / 14:34:18 UTC` 分别发送正式版 full 与 slim。

## root.97 — 热重载满格进度条、tether/TUN2SOCKS 修复与冷启动不回退（2026-12-16）

基于 12:51–12:58 设备日志和反馈修复四处问题：

- 订阅热重载进度条：系统动画关闭时不确定 `LinearProgressIndicator`
  可能只画零宽段，看起来没有进度条。新增 `globalState.hotReloading`，
  热重载期间（0044/0074/0075）在移动端顶栏和中栏画 6 dp 确定值满格条，
  最短可见 1200 ms，并输出 `[app/HotReload] start` / `done` 日志。
- tether 循环退出（0076）：`startTetherLocked` 先删除上次失败残留的
  `root.status`；`tun2socks.sh` 的 `count_kernel_rules` 用
  `grep -cE "uidrange .* lookup ${TABLE}([[:space:]]|$)"` 接受
  HyperOS 输出末尾的空格。
- MARK 校验失败：iptables-legacy `-S` 回读为
  `-j MARK --set-xmark 0x4b42/0xffffffff`，旧 helper 只认
  `--set-mark`。`mark_target_matches` / `mark_token_matches` 改为按
  数值匹配，带掩码时要求 32 位全 1 掩码；新增 `T2S_MARK_MISMATCH`
  负向回归。
- 冷启动回退（0077）：新增 `RootCapturePolicy.startupOrder(preferred,
  allowFallback)`；冷启动 `performStartCore` 默认只尝试所选后端，失败
  报错并 `RootPlugin.stop()`，不再自动改用其他捕获后端。智能续连
  `handleSmartResume` 显式传入 `allowFallback = true`，保留原回退顺序。

同步调整 CI：每 30 分钟检测上游 Bettbox release；上游发布新版本时只改
前面的上游版本号，后面的 `root.97` 是补丁版本，自动构建复用当前
`root.N` 而不递增（补丁栈变化时才手动指定新 `root_rev`）。

验证（2026-12-16）：

- 主机回归：`test-root-access`、`test-root-ipv6-failclose`、
  `test-root-dns6`、`test-tether-sysctl`、`test-rule-batching`、
  `test-tun2socks-dns`、`test-tun2socks-batch`、`test-root-uid`、
  `test-tether-clients`、`test-root-capture-policy`、`test-ndk-match`、
  `RootCapturePolicyTest.kt`（73 passed）全部通过；干净 v1.20.4 树
  `git am --3way` 到 0077 通过。
- 首次 CI run `49727795458`（head `a1fc0c1`）在 Dart 编译阶段失败：
  0075 使用了不存在的 `commonPrint.info()`，已改为 `commonPrint.log()`
  并推送修复。后续 CI run `49856956756`（head `3e4fb0b`）check + build
  全绿，2026-12-16 17:24:56 UTC 发布 `root-v1.20.4-r97`。
- 产物复检：full `49110662` B，sha256
  `685c811387027cf89d5d3726725cf1c6753866ff1bfc43b21df351f078041d35`；
  slim `49161985` B，sha256
  `6e3756e718fda6b1431aba5733639e77f7f42f0b5a21074bccfa56be2c1fc13f`；
  versionName `1.20.4-root.97`，versionCode `2026120998`，cert
  `857b5056…1278b9`；v2 签名、zipalign `-P 16 4`、14 个库 16 KB ELF
  对齐、四个 helper PIE、slim 50 MiB 上限全部通过；helper sha256
  `fa081e093699ab2e67302734f536c2e9aa5fa6b4e84a282182390ad9c9f40dbb`。
- bot5 于 `17:25:35 / 17:25:40 UTC` 分别发送 full 与 slim。

## root.96 — iptables 回读归一化：单 UID、TPROXY 与 DROP（2026-12-16）

root.92–95 的逐 UID 校验在真机上会把所有 iptables 后端拒之门外。
iptables 把 `--uid-owner 10003-10003` 存成 min=max，`-S` 回读为
`--uid-owner 10003`；校验却按字符串比对 `start-end`，于是每个单 UID
规则都被判成缺失：

- `DNS DNAT rule verification failed (... udp=0 tcp=0)`
- `TCP REDIRECT rule verification failed (...)`
- TUN helper 的 `cannot install or verify TUN capture rules`

规则其实已经进内核，helper 却拒绝启动，应用只能在 bpf2socks 上循环。
bpf2socks 不依赖这些 iptables 链，所以它是唯一能一直起来的后端。

HyperOS 的 iptables 还会改写 TPROXY 与 DROP 规则的选项顺序：
`--on-port` 后自动补 `--on-ip 0.0.0.0`，`-i` 与 `-d` 回读时交换位置。
TPROXY PREROUTING、tether mangle、tether INPUT DROP 三处校验也按固定
子串比对，规则已进内核却仍被判缺失：

- `TPROXY target verification failed (missing=0x3)`
- `tether mangle rule verification failed (... missing=0x3)`
- `tether DNS INPUT guard verification failed (... missing=0x4)`

实现：

- 新增 `uid_owner_matches(value, start, end)`：解析 `N` 或 `N-M`
  后做数值比较，不再比较格式化字符串。
- 新增 `rule_arg_matches(line, option, value)`：按空白分词匹配
  `option value`，不依赖选项顺序，也不被插入的默认选项干扰。
- `dns_dnat_ranges_present`、`reject_ranges_present`、
  `mark_ranges_present`、`tcp_redirect_ranges_present` 四处逐 UID
  校验全部改用 `uid_owner_matches`。
- `tproxy_pre_rules_present` 改查 `-j TPROXY`、`--on-port`、
  `--tproxy-mark` 与 `-m mark --mark`，允许 `--on-ip` 插入。
- `tether_mangle_rules_present` 同样改为分词匹配；
  `tether_dns_guard_rules_present` 的 loopback DROP 改为分别匹配
  `-d 127.0.0.0/8` 与 `-j DROP`。
- `scripts/test-root-access.sh` 的 fake iptables 在 `-S` 时按真机
  行为归一化单 UID 区间、补 `--on-ip 0.0.0.0`、交换 `-i`/`-d`
  顺序；旧 helper 在新 stub 下会失败，新 helper 通过。

验证（2026-12-15–16）：

- 旧 helper + 归一化 stub：`test-root-access` 失败（复现真机误报）；
  新 helper 通过。
- 全量 11 项主机回归全部通过；shellcheck 通过。
- CI run `49596814685`（head `1f39cfe`）全绿：check `17:01:09–17:01:14 UTC`；
  build `17:01:17–17:11:21 UTC`。
- 产物复检：full `49169754` B，sha256 `706854247b6ba9bd3d7a23ff8c29df8129bfef596656ee7fafc66023fbba25d9`；slim `49223425` B，
  sha256 `f97dc6742c836d14c60452f3ef54298fc95a5622c5a2a47a9a790a0d4e5b0d1e`；versionName `1.20.4-root.96`，versionCode
  `2026120997`，cert `857b5056…1278b9`；v2 签名，zipalign `-P 16 4`、
  14 个库 16 KB ELF 对齐、四个 helper PIE、slim 50 MiB 上限全部通过；
  helper sha256 `2ef3222bea910b4542889a08407fbbef0a353de883c31381a617d7e2010448ec`。
- bot5 于 `04:45:50 / 04:45:52 UTC` 分别发送 full 与 slim。

## root.95 — 热重载进度条至少可见 800 ms（2026-12-15）

root.72 恢复了订阅热重载的顶部 `LinearProgressIndicator`（0044），但
进度条只在 `handleChangeProfile()` 的热重载分支里置位，切换一结束就
收起。实际使用中订阅多从仪表盘的选择弹窗切换：点选后立刻
`Navigator.pop()`，弹窗退场动画约 200–300 ms；如果配置应用很快
（尤其内核未运行时 `_applyProfile()` 提前返回），加载态在弹窗还盖着
顶部应用栏时就已结束，页面露出后什么也看不到，看起来和 root.59–root.71
的静默切换一样。

实现：

- 新增 `patches/0074-root-hot-reload-bar-visible.patch`：热重载分支
  进入时启动 `Stopwatch`，`finally` 里若加载态存在时间不足 800 ms，
  先 `await Future.delayed` 补足再收起。等待是异步的，不阻塞 UI；
  生命周期锁最多多持有 800 ms。
- 未改热重载判定、切换路径和失败回滚；`hardRestart` 分支（桌面全量
  重启）仍走原有的 `isRestartingCoreProvider` 重启 splash。

验证（2026-12-15）：

- 干净 v1.20.4 树 `git am` 全部 58 个补丁通过（0074 在 0073 之后）。
- 全量 11 项主机回归全部通过；shellcheck 通过（helper 侧未改动）。
- CI run `49590341552`（head `2b80fab`）全绿：check `16:31:40–16:31:44 UTC`；
  build `16:31:47–16:40:35 UTC`。
- 产物复检：full `49169162` B，sha256 `6eb446928ac90bf41c8ee9ee71934ccbf27e66ea86a377786196e5c6483c5a53`；slim `49219329` B，
  sha256 `f910bc278cc7d3bc563e428c1f06f54c21552a27707e00fb62293bb0861ebfa4`；versionName `1.20.4-root.95`，versionCode
  `2026120996`，cert `857b5056…1278b9`；v2 签名，zipalign `-P 16 4`、
  14 个库 16 KB ELF 对齐、四个 helper PIE、slim 50 MiB 上限全部通过；
  helper sha256 `bf39ac7c0166b40a8aa12e7dbb37e6359948a1bd33e9f8c3f791287a15f2a74e`。
- bot5 于 `16:41:15 / 16:41:19 UTC` 分别发送 full 与 slim。

## root.94 — TPROXY 策略路由的 rule 与 route 都要在内核里（2026-12-15）

root.93 之后 tether 的 MAC 旁路已逐条复核，但 TPROXY 的策略路由仍只看
`ip rule add` / `ip route add` 的退出码：两者都是 netlink 写，部分 `ip`
构建会以 0 接受却从不落地。只有 rule 没有 route 时，被 MARK 的本地包会选中
capture 表，却没有到 lo 的默认路由；只有 route 没有 rule 时，capture 表
根本不会被选中。两种情况下 hev 都能启动并报告 ready，透明监听器却收不到
任何包。

实现：

- 新增 `ip_rule_fwmark_present(family, pref, mark, table)`：读取
  `ip rule show`，要求存在以 `<pref>:` 开头、包含 `fwmark <mark>` 且以
  `lookup <table>` 结尾的规则；pref、mark、table 分开匹配，避免被别的
  规则冒充。`line_has_lookup_table()` 增加 table 参数以复用。
- 新增 `tproxy_policy_routing_present(family, pref, mark)`：同时要求
  fwmark 规则和 `ip route show default table <table>` 里的
  `local default dev lo`；缺失时点名 family 与 missing 掩码
  （0x1=rule，0x2=route）。
- `install_tproxy_rules()` 在 IPv4/IPv6 的 rule/route 安装后立即复核，
  失败即返回 false，后端拒绝启动。
- 测试：新增 `tproxyrule4/6`（静默丢 fwmark 规则）、`tproxyroute4/6`
  （静默丢 lo 默认路由）；ip stub 的 `rule show` 只回报日志里实际记录
  的 TPROXY 规则，`route show default table 1088` 支持按 family 静默
  丢弃；root.93 helper 在四个新场景上全部误接受。

验证（2026-12-15）：

- 红测：root.93 helper（`708f91f`）上 `tproxyrule4/6` 与
  `tproxyroute4/6` 都返回成功
  （`install_tproxy_rules accepted a partially missing policy route`）；
  root.94 上四个场景均拒绝并分别点名 `family=4/6 missing=0x1/0x2`。
- 全量 11 项主机回归全部通过；修改的测试脚本 shellcheck 通过。
- Android NDK 30 交叉编译 helper 通过（sha256 `c5f5935b13ff6b71e45a2ae643732cb653449e67cb524819ab88d1f214f9cb66`）。
- 镜像仓因账号轮换由 `Hi0721yep/bettbox-root` 迁到
  `rt3344/bettbox-root`；Workflow、签名 key 与产物名不变。
- CI run `49585903601`（head `139e6cd`）全绿：check job `16:11:38–16:11:41 UTC`；
  build job `16:11:44–16:26:18 UTC`。
- 产物复检：full `49169070` B，sha256 `f21a1c2e4b79506d625c793afc4c5255dd912242c6e898b9326ed45dd58bfa18`；
  slim `49219329` B，sha256 `86c85ccb1c694f9b77b153d310a8e06b8689509c55e182f4b0a61c4a4d4d31c3`；versionName
  `1.20.4-root.94`，versionCode `2026120995`，cert
  `857b5056…1278b9`；v2 签名，zipalign `-P 16 4`、14 个库 16 KB ELF
  对齐、四个 helper PIE、slim 50 MiB 上限全部通过。helper sha256
  `bf39ac7c0166b40a8aa12e7dbb37e6359948a1bd33e9f8c3f791287a15f2a74e`。
- bot5 于 `16:29 UTC` 分别发送 full 与 slim。

## root.93 — tether 的每条 MAC 旁路规则都要在内核里（2026-12-15）

root.92 之后 TPROXY 目标已逐协议复核，但 tether（热点/USB 共享）的 MAC
旁路仍只看 `add_tether_mac_bypass()` 写了多少条：它忽略 iptables 退出码，
也从不回读链。MAC 旁路 RETURN 被以 0 接受却静默丢弃时没有任何告警，
allow/deny 语义会静默反转：allow 模式下未列出的客户端本应直连却进了代理，
deny 模式下被列出、本应旁路的客户端反而被代理。DNS 的 nat 链也有一份
MAC 旁路，缺口相同。

实现：

- 新增 `tether_mac_rules_present(family, table, chain, mode, list)`：用
  一次 `iptables -t <table> -S <chain>` 读取整链，按模式核对：
  allow 模式要求存在一条对每个 MAC 都带
  `! --mac-source <mac>` 的 RETURN；deny 模式要求每个 MAC 都有一条
  独立的 `--mac-source <mac> -j RETURN`，且该行不能带 `!` 否定；
  缺失时点名 family、chain 与 missing MAC。
- `install_tether_family()` 在 mangle 链、`install_tether_dns_guard()` 在
  nat DNS 链安装 MAC 旁路后立即复核，失败即返回 false，后端拒绝启动。
- 把 DNS guard 已有的 `list_tether_chain()` 前移复用：一次整链列举对所有
  模式都权威，逐规则 `-C` 会漏掉逐规则静默丢弃且每条一次内核往返。
- 测试：新增 `tethermacdeny`（丢 deny 模式的单条 MAC RETURN）、
  `tethermacallow`（丢 allow 模式的否定 RETURN）；iptables stub 支持按
  模式与 MAC 静默丢弃；root.92 helper 在新断言上失败。

验证（2026-12-15）：

- 红测：root.92 helper（`1fe871f`）上 `tethermacdeny` 与 `tethermacallow`
  均失败（`install_tether_rules accepted a silently missing MAC bypass`）；
  root.93 上通过，deny 日志点名 `missing=02:00:00:00:00:02`，allow 日志
  点名 `mode=allow`。
- 全量 11 项主机回归全部通过；修改的测试脚本 shellcheck 通过。
- Android NDK 30 交叉编译 helper 通过（sha256 `b2997ed55015617dee4aec0af96dc3d9d4476b9048ef25ac5d445d96350ab928`）。
- 构建仓迁移：`Good-Day857` 账号于当日被 GitHub 封禁，按 R3912 先例在
  `Hi0721yep/bettbox-root` 重建公开仓并恢复四个签名 secrets（同一个
  debug keystore，cert 不变）；本节起 CI run 均指新仓。
- CI run `49582255898`（head `708f91f`）全绿：check job `15:55:19–15:55:23 UTC`；
  build job `15:55:26–16:08:04 UTC`。
- 产物复检：full `49085082` B，sha256 `51bdb8f8d28296107dbbfd0ea95bd7fb6a3764d8500bffe5dbbbe89dd0c05d4c`；
  slim `49137409` B，sha256 `6950b1ed1526ad9c82a001e283244d65c87a8ac3b7b5a5ee4f3818e7ea4b273a`；versionName
  `1.20.4-root.93`，versionCode `2026120994`，cert
  `857b5056…1278b9`；v2 签名，zipalign `-P 16 4`、14 个库 16 KB ELF
  对齐、四个 helper PIE、slim 50 MiB 上限全部通过。helper sha256
  `9dd3ee230faf01ef9b58598a858e8c8197c8549aabfb7c1b783e83fbe482d51e`。
- bot5 于 `16:09 UTC` 分别发送 full 与 slim。

## root.92 — PREROUTING TPROXY 目标的每个协议都要在内核里（2026-12-14）

root.91 之后 tether 已逐接口复核，但 TPROXY 的 PREROUTING 目标链仍只探测
两条规则：IPv4 TCP 与 IPv6 UDP。实际承载代理流量的 IPv4 UDP（以及 IPv6
TCP）从未复核：`install_tproxy_pre_rules()` 为每个 family 安装 tcp/udp
两条规则，若 IPv4 UDP 规则被以 0 接受却静默丢弃，被 MARK 的 UDP 包仍会被
策略路由送到 lo，但没有 socket 接管，所有代理 UDP（包括 DNS 兜底 MARK
路径）被黑洞，后端却报告 ready；IPv6 TCP 规则缺失同样不可见。

实现：

- 新增 `tproxy_pre_rules_present(family, port, mark)`：一次
  `iptables -t mangle -S BETTBOX_TPROXY_PRE` 读取链，要求 tcp/udp 两个
  协议各有 `-m mark --mark <mark> -j TPROXY --on-port <port>
  --tproxy-mark <mark>`；缺失时点名 family 与 missing 掩码。
- `install_tproxy_pre_rules()` 安装后立即复核，失败即返回 false；
  `install_tproxy_rules()` 删除原先只查 IPv4 TCP / IPv6 UDP 的两条
  `-C` 探测与不再使用的 mark 字符串。
- 测试：新增 `tproxypre4udp`（只丢 IPv4 UDP 目标）、`tproxypre6tcp`
  （只丢 IPv6 TCP 目标）；iptables stub 支持按 family/协议静默丢弃；
  root.91 helper 在新断言上失败。

验证（2026-12-14）：

- 红测：root.91 helper（`b7652a3`）上 `tproxypre4udp` 与
  `tproxypre6tcp` 均失败
  （`install_tproxy_rules accepted a partially missing TPROXY target`）；
  root.92 上通过，日志分别点名 `family=4 missing=0x2` 与
  `family=6 missing=0x1`。
- 全量 11 项主机回归全部通过；修改的测试脚本 shellcheck 通过。
- Android NDK 30 交叉编译 helper 通过（sha256 `13e98af61253f53129d387035879025aaeb104586fd543b9525b868fffeb8b36`）。
- CI run `49418592647`（head `90bf1db`）全绿：check job `23:22:11–23:22:18 UTC`；
  build job `23:22:20–23:31:38 UTC`。
- 产物复检：full `49084590` B，sha256 `ecfb25f4da3aaeb2eddf8debbd9f1fdf018c102dbc396d504a5bd76d3c870cf4`；
  slim `49137409` B，sha256 `4033beb55f8dfa236848563900208f8309c0955d00182b5b13b16eb54661401b`；versionName
  `1.20.4-root.92`，versionCode `2026120993`，cert
  `857b5056…1278b9`；v2 签名，zipalign `-P 16 4`、14 个库 16 KB ELF
  对齐、四个 helper PIE、slim 50 MiB 上限全部通过。helper sha256
  `724785c966388e450eae8012dffd765ac4286efded7de22259bd8f2012294c9d`。
- bot5 于 `23:58 UTC` 分别发送 full 与 slim。

## root.91 — tether 的每个接口模式、每条规则都要在内核里（2026-12-14）

root.90 之后 TPROXY 路径已逐区间复核，但 tether（热点/USB 共享）仍只探测
第一个接口模式：

- `install_tether_rules()` 只对 `g_tether_patterns[0]`（ap+）做一次 IPv4
  TCP TPROXY 的 `-C` 探测；后续接口（swlan+/softap+/rndis+/usb+/...）的
  通用 TCP/UDP TPROXY，以及 IPv4 DNS RETURN / 双栈 DNS 兜底 TPROXY 被以
  0 接受却静默丢弃时，首个模式的探测仍然通过，那些接口下的客户端直接走
  物理网络，完全绕过代理；DNS 兜底缺失还会明文解析。
- `install_tether_dns_guard()` 只探测首个模式的 DNAT（udp/tcp）：后续
  模式的 DNAT 静默缺失时，mangle 链已把 :53 RETURN 出去，查询明文离开
  设备；INPUT ACCEPT/DROP 规则则完全没有复核，缺失时 DNS 到不了本地
  监听器，或热点客户端可以访问 127.0.0.0/8 的其他服务。

实现：

- 新增 `tether_pattern_index()` / `list_tether_chain()`：用一次
  `iptables -S <chain>` 读取整链，按 `-i <pattern>` 归到各接口模式。
- `install_tether_rules()` 改用 `tether_mangle_rules_present(family,
  BETTBOX_TETHER, port, mark, dns_hijack)` 复核 IPv4/IPv6：每个模式都要有
  无 `--dport` 的 TCP/UDP TPROXY；DNS 规则在 DNAT 可用时是 RETURN，
  否则是带 `--dport 53` 的 TPROXY。首模式 `-C` 探测删除。
- `install_tether_dns_guard()` 改用 `tether_dns_guard_rules_present()` 从
  `nat BETTBOX_TETHER_DNS` 与 `filter BETTBOX_TETHER_IN` 两条链的一次
  列表复核：每个模式都要有 udp/tcp DNAT，以及 INPUT ACCEPT udp/tcp 和
  `-d 127.0.0.0/8 -j DROP`。
- 测试：新增 `tethertcp4range` / `tetherudp6range` / `tetherdns4range` /
  `tetherdns6range`（mangle 逐模式缺失）与 `tetherdnatrange` /
  `tetherinputrange` / `tetherdroprange`（DNS guard 逐模式缺失）；
  iptables stub 支持按接口/协议静默丢弃这些规则；`tethersilentnat`、
  `tetherdns6silent` 的断言跟随新实现改为链列表。

验证（2026-12-14）：

- 红测：root.90 helper（`0664a25`）上 7 个场景均失败
  （`install_tether_rules accepted a partially missing interface rule`
  或 `... accepted a partially missing DNS guard rule`）；root.91 上通过，
  并分别点名 `iface=... missing=0x...`。
- 全量 11 项主机回归全部通过；修改的测试脚本 shellcheck 通过。
- Android NDK 30 交叉编译 helper 通过（sha256 `8cbda35aa81b1e5894436ba2873afb190333d999b138b6615be37ad99aeb76ad`）。
- CI run `49416644968`（head `b7652a3`）全绿：check job `23:11:03–23:11:07 UTC`；
  build job `23:11:09–23:21:00 UTC`。
- 产物复检：full `49084558` B，sha256 `912372395560acaae1be39e17a439fe408f35464c1d6458a9ce76181bc64d767`；
  slim `49137409` B，sha256 `79686663fdefb7371ed8dbea608de80e3ebad431ba220250fc8f802051cafd21`；versionName
  `1.20.4-root.91`，versionCode `2026120992`，cert
  `857b5056…1278b9`；v2 签名，zipalign `-P 16 4`、14 个库 16 KB ELF
  对齐、四个 helper PIE、slim 50 MiB 上限全部通过。helper sha256
  `cde845e2f2a02b137b4b37cbd2ea2b33cdb02b405af65a407c7ead7b501164d8`。
- bot5 于 `23:21:28（full）/ 23:21:22（slim）UTC` 分别发送 full 与 slim。

## root.90 — TPROXY IPv6 TCP 守卫的每个捕获区间都要 REJECT（2026-12-14）

root.89 之后 TPROXY 的 UDP 路径已逐区间复核，但 IPv6 TCP guard 仍只用
`-C` 探测第一个捕获区间的通用 TCP REJECT，以及 IPv6 DNS DNAT 不可用时
的 TCP/53 REJECT。逐条回退会为每个区间单独调用 ip6tables；后一个区间的
REJECT 被以 0 接受却静默丢弃时，首个区间的探测仍然通过，该应用的 IPv6
TCP 会走物理网络，完全绕过代理；TCP/53 还会明文解析。

实现：

- `install_tproxy6_tcp_guard()` 改用 root.86 的
  `reject_ranges_present(6, "filter", BETTBOX_TPROXY6, need)`：一次
  `ip6tables -w 2 -t filter -S BETTBOX_TPROXY6` 读取链；`need` 恒含
  通用 TCP REJECT，IPv6 DNS DNAT 不可用时再加 TCP/53；缺失时点名区间
  与 missing 掩码，守卫仍以 `IPv6 TCP guard incomplete` 拒绝该后端。
- root.89 之后 `first_access_range()` 再无调用者，删除。
- 测试：`tproxy6rejectrange`（只丢第二区间的通用 TCP REJECT）、
  `tproxy6dnsrange`（只丢第二区间的 TCP/53 REJECT）；iptables /
  iptables-restore stub 支持按区间静默丢弃这两类规则；`nonat`、
  `tproxy6nodns`、`tproxy6dnssilent` 的断言改为链列表。

验证（2026-12-14）：

- 红测：root.89 helper（`db5bf45`）上 `tproxy6rejectrange` 与
  `tproxy6dnsrange` 均失败
  （`install_tproxy_rules accepted a partially missing IPv6 TCP reject`）；
  root.90 上通过，日志分别点名 `missing=0x1` 与 `missing=0x8` 的
  `range=10103-10103`。root.89 的 `tproxyudprange` / `tproxyudp6range`
  继续通过。
- 全量 11 项主机回归全部通过；修改的测试脚本 shellcheck 通过。
- Android NDK 30 交叉编译 helper 通过（sha256 `da688a5b36147fd08759f62482aa99f5192670ba3d45aa30161f1f238c6430e0`）。
- CI run `49412013395`（head `0664a25`）全绿：check job `22:45:10–22:45:15`；
  build job `22:45:17–22:54:56`。
- 产物复检：full `49082926` B，sha256 `f68fd2e56b024fc6cfa1910a0dcd1b3a110a82ecc609b005ce6787cf39054a11`；
  slim `49133313` B，sha256 `9a7f4c5da9919aa2ca0cb4e777aad7c01fa8125076d7bbe11bde67add1b505bd`；versionName
  `1.20.4-root.90`，versionCode `2026120991`，cert
  `857b5056…1278b9`；v2 签名，zipalign `-P 16 4`、14 个库 16 KB ELF
  对齐、四个 helper PIE、slim 50 MiB 上限全部通过。helper sha256
  `7ba7395dc192c4e2be007ea105b27007eb477c0ad91b64bdcccaff63276e95c4`。
- bot5 于 `22:57:17 / 22:57:23 UTC` 分别发送 full 与 slim。

## root.89 — TPROXY 主 UDP MARK 的每个捕获区间都要在内核里（2026-12-14）

root.88 复核了 DNS 兜底 MARK，但 TPROXY 主路径的 per-UID UDP MARK 仍只用
`-C` 探测 IPv4 的第一个捕获区间，IPv6 的 MARK 完全没有探测。逐条回退会为
每个区间单独调用 iptables；后一个区间的 MARK 被以 0 接受却静默丢弃时，
首个区间的探测仍然通过，该应用的 UDP 不进透明监听器；IPv6 缺失时同样不会
被发现，直接绕过代理。

实现：

- 把 root.88 的 `dns_mark_ranges_present()` 泛化为
  `mark_ranges_present(family, chain, dns_only)`：一次
  `iptables -w 2 -t mangle -S BETTBOX_TPROXY` 读取链；`dns_only` 要求
  `--dport 53`，主 UDP MARK 拒绝任何带 `--dport` 的行，避免把 DNS 兜底
  规则误当成主规则。
- `install_tproxy_rules()` 现在对 IPv4 与 IPv6 都逐区间复核主 UDP MARK；
  缺失时点名 family/chain/range，日志 `UDP MARK verification failed`
  后返回 false，监督者回退 TUN2SOCKS。
- 测试：`tproxyudprange`（丢掉两族第二区间的主 MARK）、
  `tproxyudp6range`（只丢 IPv6 第二区间）；iptables / iptables-restore
  stub 支持按区间静默丢弃无 dport 的 MARK。

验证（2026-12-14）：

- 红测：root.88 helper（`c02ccb8`）上 `tproxyudprange` 与
  `tproxyudp6range` 均失败
  （`install_tproxy_rules accepted a silently missing UDP MARK`）；
  root.89 上通过，日志分别点名 `family=4` 与 `family=6` 的
  `range=10103-10103`。root.88 的 `tproxydnsrange` 继续通过。
- 全量 11 项主机回归全部通过；修改的测试脚本 shellcheck 通过。
- Android NDK 30 交叉编译 helper 通过（sha256 `c86ea8b50576d97ada669e8f6dccbd333153799815106087d5a7ba7a285848eb`）。
- CI run `49409876752`（head `db5bf45`）全绿：check job `22:33:29 → 22:33:35 UTC`；
  build job `22:33:37 → 22:41:13（7m36s）`。
- 产物复检：full `49083322` B，sha256 `8567066e1934c31ea053509c65dfc8cdf2f99227ee60f41a3f9a529203b59f02`；
  slim `49137409` B，sha256 `1240e4afbd814660d33684eae8ed4f12b94103dd99c875a2eb89bdc2b4df821a`；versionName
  `1.20.4-root.89`，versionCode `2026120990`，cert
  `857b5056…1278b9`；v2 签名，zipalign `-P 16 4`、14 个库 16 KB ELF
  对齐、四个 helper PIE、slim 50 MiB 上限全部通过。helper sha256
  `303c4e3998a76968870dd23091ad4b18f8cc4d405d315cd8f18f1006f01f4bcd`。
- bot5 于 `22:44:04 / 22:44:10 UTC` 分别发送 full 与 slim。

## root.88 — TPROXY 兜底 DNS 的每个捕获区间都要 MARK（2026-12-14）

root.87 复核了 nat 链的 TCP REDIRECT，但 TPROXY 在 DNS DNAT 不可用时安装的
兜底 MARK 仍只用 `-C` 探测第一个捕获区间。逐条回退会为每个区间单独调用
iptables；后一个区间的 MARK 被以 0 接受却静默丢弃时，首个区间的探测仍然
通过，该区间应用的 :53 会先命中随后的 LAN RETURN，走物理网络明文发出。

实现：

- `helper/root-tun.c`：新增 `dns_mark_ranges_present()`，用一次
  `iptables -w 2 -t mangle -S BETTBOX_TPROXY` 读取链，要求每个捕获区间
  都有 `-p udp --dport 53 ... --uid-owner <range> -j MARK --set-mark 0x4b42`；
  缺失时点名区间并让 `install_dns_fallback_marks()` 返回 false。
- IPv4 与 IPv6 兜底 MARK 都走同一复核；失败日志
  `fallback DNS MARK verification failed` 后 `install_tproxy_rules()`
  拒绝启动该后端，由监督者回退 TUN2SOCKS。
- 测试：`test-root-access.sh` 新增 `tproxydnsrange`（只丢第二个区间的
  MARK），iptables / iptables-restore stub 支持按区间静默丢弃该规则。

验证（2026-12-14）：

- 红测：root.87 helper（`878e067`）上 `tproxydnsrange` 失败
  （`install_tproxy_rules accepted a silently missing DNS fallback MARK`）；
  root.88 上通过，日志点名 `range=10103-10103`。root.87 的
  `tproxysilentdns` 继续通过（断言改为链列表）。
- 全量 11 项主机回归全部通过；修改的测试脚本 shellcheck 通过。
- Android NDK 30 交叉编译 helper 通过（sha256 `7d8c7d00611766df7f00aa85c2e6f9af4c6ca75cd3c87e589417f5c9b3799596`）。
- CI run `49407817765`（head `c02ccb8`）全绿：check job `22:22:33 → 22:22:37 UTC`；
  build job `22:22:39 → 22:31:47（9m08s）`。
- 产物复检：full `49083302` B，sha256 `f749b1951db0e9fc98670e9222a7e576871457f6a3b5a4f5128c4bdde39f53a5`；
  slim `49137409` B，sha256 `4a18fba93cf9ad13d45fab4c30d66c3b57b6af8327ca16eb55817940efe11e98`；versionName
  `1.20.4-root.88`，versionCode `2026120989`，cert
  `857b5056…1278b9`；v2 签名，zipalign `-P 16 4`、14 个库 16 KB ELF
  对齐、四个 helper PIE、slim 50 MiB 上限全部通过。helper sha256
  `2f7e68411edd45d41ec500fb9d3ddb9c83e31a85f92e06bd3543430bffd9c549`。
- bot5 于 `22:32:46 / 22:32:52 UTC` 分别发送 full 与 slim。

## root.87 — TCP REDIRECT 的每个捕获区间都要在内核里（2026-12-14）

root.86 复核了 filter 链里的 QUIC 与 IPv6 拒绝规则，但 nat 链的
`BETTBOX_REDIR` TCP REDIRECT 仍只用 `-C` 探测第一个捕获区间。逐条
回退会为每个区间单独调用 iptables；后一个区间的 REDIRECT 被以 0 接受
却静默丢弃时，首个区间的探测仍然通过，该应用的 TCP 直接走物理网络，
完全绕过代理。

实现：

- `helper/root-tun.c`：新增 `tcp_redirect_ranges_present()`，用一次
  `iptables -w 2 -t nat -S BETTBOX_REDIR` 读取链，要求每个捕获区间都
  有 `-p tcp ... --uid-owner <range> -j REDIRECT --to-ports <port>`；
  缺失时点名区间并让 `install_redir_rules()` 返回 false。
- 该复核位于 `install_redir_rules()` 末尾，纯 REDIRECT 与
  hybrid/TPROXY 的 IPv4 TCP 半边都覆盖；失败日志
  `REDIRECT rule verification failed` 后由调用方拒绝启动或回退。
- 测试：`test-root-access.sh` 新增 `redirtcprange`（只丢第二个区间的
  TCP REDIRECT），iptables / iptables-restore stub 支持按区间静默丢弃
  该规则。

验证（2026-12-14）：

- 红测：root.86 helper（`baf0323`）上 `redirtcprange` 失败
  （`install_redir_rules accepted a partially missing TCP redirect`）；
  root.87 上通过，日志点名 `range=10103-10103`。root.86 的
  `redirquicrange` / `redir6rejectrange` 继续通过。
- 全量 11 项主机回归全部通过；修改的测试脚本 shellcheck 通过。
- Android NDK 30 交叉编译 helper 通过（sha256 `8cefa32e4723c417507bdf5d95f00b05642fe731d1017efcad6bcef50002542c`）。
- CI run `49404384705`（head `654b1ae`）全绿：check job `22:04:51 → 22:04:53 UTC`；
  build job `22:04:55 → 22:14:17（9m22s）`。
- 产物复检：full `49082946` B，sha256 `4e368a63e314525bc445b655e543724b7fd75125159929896aeb37b379b6a620`；
  slim `49133313` B，sha256 `9860332ff4069a21a208133818d27c7d349849148d27dd23e6f8dbb5c6af0e35`；versionName
  `1.20.4-root.87`，versionCode `2026120988`，cert
  `857b5056…1278b9`；v2 签名，zipalign `-P 16 4`、14 个库 16 KB ELF
  对齐、四个 helper PIE、slim 50 MiB 上限全部通过。helper sha256
  `7c3e114f42d33ccf35eca3f8c05a59c930337a882a6bc421c24c0e2f1a324d9d`。
- bot5 于 `22:15:35 / 22:15:41 UTC` 分别发送 full 与 slim。

## root.86 — 每个捕获区间的拒绝规则都要在内核里（2026-12-14）

root.85 让 DNS DNAT 复核了每个捕获区间，但纯 REDIRECT 的 QUIC
（UDP/443）拒绝链与 IPv6 守卫仍只用 `-C` 探测第一个区间。批量安装是
事务性的，而 `iptables-restore` 不可用时的逐条回退会为每个区间单独调用
iptables；后一个区间被以 0 接受却静默丢弃时，首个区间的探测仍然通过，
该区间的 QUIC 或 IPv6 流量直接走物理网络离开设备。

实现：

- `helper/root-tun.c`：新增 `reject_ranges_present()`，用一次
  `iptables -w 2 -t filter -S <chain>` 读取链，按 `--uid-owner` 与
  `-p/-dport` 为每个区间累计 TCP / UDP443 / UDP53 / TCP53 位；
  每个区间缺少任何所需位就点名区间与缺失掩码。
- `install_redir_rules()` 的 QUIC 链改为要求每个区间都有 UDP/443
  REJECT；DNS DNAT 不可用时还要求每个区间的 UDP/53 REJECT，
  任一区间缺失仍拒绝启动。
- `install_redir_ipv6_guard()` 改为要求每个区间都有通用 TCP、
  UDP/443、UDP/53、TCP/53 REJECT；任一处缺失即清理整条链，
  IPv6 存在时拒绝启动。
- 测试：`test-root-access.sh` 新增 `redirquicrange` /
  `redir6rejectrange`（只丢第二个区间的 REJECT），iptables /
  iptables-restore stub 支持按表回放 `-S` 与按区间静默丢弃。

验证（2026-12-14）：

- 红测：root.85 helper（`07922d4`）上 `redirquicrange` 失败
  （`install_redir_rules accepted a partially missing QUIC reject`），
  `redir6rejectrange` 失败（`install_redir_rules accepted an incomplete
  IPv6 guard while IPv6 is present`）。root.86 上两者通过，日志点名
  `range=10103-10103` 与缺失掩码。
- `test-root-dns6`、`test-root-ipv6-failclose`、`test-rule-batching`、
  `test-root-capture-policy`、`test-root-uid`、`test-tether-clients`、
  `test-stale-listener`、`test-tether-sysctl`、`test-tun2socks-dns`、
  `test-tun2socks-batch`、`test-root-access` 全部通过；修改的测试脚本
  shellcheck 通过。
- Android NDK 30 交叉编译 helper 通过（sha256 `0ed4813dd9cf84320777b73f1fa0ac63514f57c7ab918912a57c163acc062949`）。
- CI run `49401164918`（head `baf0323`）全绿：check job `21:48:08 → 21:48:14 UTC`；
  build job `21:48:16 → 21:57:24（9m08s）`。
- 产物复检：full `49082470` B，sha256 `736b3aad14c2dee2c490f9b90269f63b59941998cf09b3978850f674c245cad6`；
  slim `49133313` B，sha256 `593fec09e7079b6f010aa9e780b0364ae07f2739aabe6a95d5f324f7656887d8`；versionName
  `1.20.4-root.86`，versionCode `2026120987`，cert
  `857b5056…1278b9`；v2 签名，zipalign `-P 16 4`、14 个库 16 KB ELF
  对齐、四个 helper PIE、slim 50 MiB 上限全部通过。helper sha256
  `e0662c6f92c7479475c63cc1f3238dbff4535a5e4b66d8e98671acf3029a32f1`。
- bot5 于 `21:58:29 / 21:58:36 UTC` 分别发送 full 与 slim。

## root.85 — 每个捕获区间的 DNS DNAT 都要在内核里（2026-12-14）

root.79/root.80 复核了 TUN2SOCKS 与 TUN/TPROXY/REDIRECT 的 DNS DNAT
是否在 nat 链里，但只探测第一个捕获区间。批量安装是事务性的，而
`iptables-restore` 不可用时的逐条回退会为每个区间单独调用 iptables；
后一个区间被以 0 接受却静默丢弃时，首个区间的 `-C` 仍然通过，后面的
应用继续把 `:53` 发给物理网络，明文泄漏。root.84 复核了策略规则，
DNS DNAT 仍只信首个区间。

实现：

- `helper/root-tun.c`：新增 `dns_dnat_ranges_present()`，用一次
  `iptables -w 2 -t nat -S <chain>` 读取内核中的 nat 规则，逐行解析
  `--uid-owner`，要求每个捕获区间的 UDP 与 TCP DNAT 都存在；
  `install_dns_chain()`（TUN/TPROXY 的 `BETTBOX_TUN`）与
  `install_redir_rules()`（纯 REDIRECT 的 `BETTBOX_REDIR`）都改为该
  复核。任一区间缺失时日志点名区间与 udp/tcp 位，返回 false /
  `dns_installed=false`，由调用方拒绝启动或安装 UDP/53 拒绝回退。
- `patches/0073-root-t2s-dns-all-ranges.patch`（`tun2socks.sh`）：
  `install_dns_ranges()` 安装后用 `iptables -S <chain>` /
  `ip6tables -S` 读取链，统计匹配
  `-j DNAT --to-destination <target>` 的行数，必须等于 2 × 区间数
  （UDP+TCP）；否则 return 1，调用方记录
  `cannot verify DNS :53 redirect` 并让 `dns_ok=1` 走回退。
- 测试：`test-tun2socks-dns.sh` 新增 `partial silent dnats`（只丢第二个
  区间）；`test-root-access.sh` 新增 `tunnatpartial` /
  `redirnatpartial`；`helper/tests/{access,ipv6-failclose,rule-batch}-test.c`、
  `test-root-dns6.sh`、`test-tun2socks-batch.sh` 的 iptables stub 增加
  `-S` 应答（回放实际接受的规则）；批量测试从 2 次 `-C` 探测改为 1 次
  `-S` 列表，24 个区间仍只增加一次内核调用。
- VERSIONS 增加 0073 索引。

验证（2026-12-14）：

- 红测：root.84 的 `tun2socks.sh`（`fb1596b`）上
  `partial silent dnats` 失败（`install_dns_rules accepted a range
  missing from the kernel`）；root.84 helper（`fb1596b`）上
  `tunnatpartial` 失败（`install_routes accepted a partially missing
  DNS DNAT`），`redirnatpartial` 没有输出区间校验错误。root.85 上全部
  通过。
- `test-root-dns6`、`test-root-ipv6-failclose`、`test-rule-batching`、
  `test-root-capture-policy`、`test-root-uid`、`test-tether-clients`、
  `test-stale-listener`、`test-tether-sysctl`、`test-tun2socks-dns`、
  `test-tun2socks-batch`、`test-root-access` 全部通过；修改的测试脚本
  shellcheck 通过。
- Android NDK 30 交叉编译 helper 通过（sha256 `5d7934da0fb6df7600e49ecfad95051e56503b00824df0e7b0071f1da161ad31`）。
- CI run `49395864030`（head `07922d4`）全绿：check job `21:21:30 → 21:21:33 UTC`；
  build job `21:21:35 → 21:31:01（9m26s）`。
- 产物复检：full `49082274` B，sha256 `9222fb8751b34de1c9356d7d679f980d3ebe9f16de27d17301630599430856c6`；
  slim `49133313` B，sha256 `e1c0b989c411cb823fe899f8a6a46c81dd157a82f8dd563aba0fba997e62c8fa`；versionName
  `1.20.4-root.85`，versionCode `2026120986`，cert
  `857b5056…1278b9`；v2 签名，zipalign `-P 16 4`、14 个库 16 KB ELF
  对齐、四个 helper PIE、slim 50 MiB 上限全部通过。helper sha256
  `ee5301f70813775d9fd1514755238d088a78e947e7a99f0706b1ed91ba472ad2`。
- bot5 于 `21:32:12 / 21:32:21 UTC` 分别发送 full 与 slim。

## root.84 — 捕获策略规则也要真正进内核（2026-12-14）

root.81 在 `ip -[6] rule add` 返回非零时 fail-close，但仍只信退出码。
如果 rule add 被以 0 接受却静默丢弃，`ip rule ... uidrange ... lookup 100`
根本不在内核；捕获表永远不会被选中，选中的应用继续走 netd 的物理默认
路由，而两个后端仍会写 ready。root.82/root.83 复核了捕获表的默认路由，
策略规则本身还没有复核。

实现：

- `helper/root-tun.c`：`install_capture_rules()` 安装后调用
  `count_kernel_capture_rules(family)`，运行 `ip [-6] rule show`，统计
  同时包含 `uidrange` 与 `lookup 100`（按 token 边界匹配，排除 table
  1000）的行数；少于 `g_access_range_count` 时日志
  `capture rules missing from kernel (family=..., installed=..., want=...)`
  并返回 false，TUN 的 IPv6 路径置 `capture_ok=false`，IPv4 路径由
  `fail()` 清理后退出，REDIRECT/TPROXY 等调用方同样拒绝启动。
- `patches/0072-root-t2s-rule-verify.patch`（`tun2socks.sh`）：新增
  `count_kernel_rules()`，`do_up` 在 IPv4 与 IPv6 策略规则安装后运行
  `ip rule show` / `ip -6 rule show`，统计
  `uidrange .* lookup $TABLE$`；少于 `access-prefs` 记录的数量时分别
  `fail "cannot verify IPv4 policy rules; refusing to start TUN2SOCKS"` /
  `fail "cannot verify IPv6 policy rules; refusing to start TUN2SOCKS"`。
- `helper/tests/ipv6-failclose-test.c`：新增 `rulesilent` 模式
  （`TEST_RULES_STATE6=none`：IPv6 rule add 返回 0，但 `ip -6 rule show`
  为空），断言 `install_routes()` 返回 false 且日志记录规则缺失。
- `helper/tests/access-rules-test.c`：新增 `rulesilent4` 模式
  （`T2S_NO_RULES=1`），直接断言 `install_capture_rules(4)` 返回 false。
- `helper/tests/rule-batch-test.c`：`ip` stub 应答 `rule show`（24 条），
  安装捕获规则仍只允许一次批量调用加一次内核复核（2 次 `IP` 调用）。
- `scripts/test-root-access.sh`、`scripts/test-root-ipv6-failclose.sh`：
  `ip` stub 从已接受的 rule add 行生成 `rule show` 输出，新增
  `blockrules4` / `blockrules6` 场景，断言 `do_up` 失败、不写 ready、
  `root.status` 记录错误。
- README 的 TUN/TUN2SOCKS 与失效保护说明补充规则复核；VERSIONS 增加
  0072 索引。

验证（2026-12-14）：

- 红测：root.83 的 helper（`fc9e74b`）上 `rulesilent4` 失败
  （`install_capture_rules accepted a silently missing IPv4 policy rule`），
  `rulesilent` 失败（`install_routes accepted silently missing IPv6
  capture rules`）；root.83 的 `tun2socks.sh`（`026a660`）上
  `blockrules4` 失败（`do_up accepted missing IPv4 policy rules`）。
  root.84 上全部通过。
- `test-root-dns6`、`test-root-ipv6-failclose`、`test-rule-batching`、
  `test-root-capture-policy`、`test-root-uid`、`test-tether-clients`、
  `test-stale-listener`、`test-tether-sysctl`、`test-tun2socks-dns`、
  `test-tun2socks-batch`、`test-root-access` 全部通过；修改的测试脚本
  shellcheck 通过。
- Android NDK 30 交叉编译 helper 通过（sha256 `e51023333618621855250ae3ff50c8347b3a32d420fe4cd5512da1e07ea24eed`）。
- CI run `49391154667`（head `fb1596b`）全绿：check job `20:58:17 → 20:58:19 UTC`；
  build job `20:58:22 → 21:07:06（8m44s）`。
- 产物复检：full `49082126` B，sha256 `913888077dfcd926baebbccff347d665686d4f2efcc73038bb6cf2166a08e9e1`；
  slim `49133313` B，sha256 `bd35fccb92be1b8261bfd56eab3a1f1410142f3983f9011b056d8e484c42f26c`；versionName
  `1.20.4-root.84`，versionCode `2026120985`，cert
  `857b5056…1278b9`；v2 签名，zipalign `-P 16 4`、14 个库 16 KB ELF
  对齐、四个 helper PIE、slim 50 MiB 上限全部通过。helper sha256
  `f94622fa4967cd3f92d52ecc23444331175b51c4d20073fc5cc9d91e670b8de9`。
- bot5 于 `21:17:37 / 21:17:43 UTC` 分别发送 full 与 slim。

## root.83 — IPv4 捕获表的默认路由也要真正进内核（2026-12-14）

root.82 已复核 IPv6 捕获默认路由，但 IPv4 默认路由仍只依赖
`ip route replace` 的退出码：TUN helper 只在非零时 `fail()`，TUN2SOCKS
也只 `|| fail`。如果 replace 被以 0 接受却静默丢弃，table 100 里没有
IPv4 默认路由；捕获 UID 的 IPv4 流量查表落空后继续走 netd 的物理默认
路由，绕过隧道泄漏，而两个后端仍会写 ready。

实现：

- `helper/root-tun.c`：`install_routes()` 在 IPv4 捕获规则安装后、存在
  捕获 UID（`g_access_range_count > 0`）时调用
  `ip_route_default_present(4, TABLE, "dev <tun>")`，捕获
  `ip route show default table 100` 的输出。缺失时日志
  `IPv4 capture table has no usable default route; refusing to start`，
  `capture_ok` 置 false，`cmd_run()` 在写 `root-tun.ready` 前失败并由
  捕获策略回退下一后端。
- `patches/0071-root-t2s-ipv4-default-verify.patch`（`tun2socks.sh`）：
  `do_up` 在 `install_access_rules 4` 之后读取 `access-prefs`，捕获数量
  大于 0 时用 `ip route show default table 100 | grep "dev $BB_TUN"`
  复核，失败则
  `cannot verify IPv4 default route; refusing to start TUN2SOCKS`；
  `access_count` 的读取提前到 IPv4 复核处，与 IPv6 复核共用。
- `helper/tests/access-rules-test.c`：新增 `tunblock4` 模式
  （`T2S_NO_V4_DEFAULT=1`：IPv4 replace 返回 0，但 `route show` 为空），
  断言 `install_routes()` 返回 false。
- `scripts/test-root-access.sh`：`ip` stub 应答 IPv4 路由探测，新增
  `tunblock4` 场景断言拒绝启动的日志。
- `scripts/test-root-ipv6-failclose.sh`：新增 `T2S_NO_V4_DEFAULT` 与
  `block4fail` 场景，断言 `do_up` 失败、不写 ready、`root.status` 记录
  缺失；C 测试与 `test-tun2socks-dns.sh` 的 stub 一并补 IPv4 探测应答。
- README 的 TUN/TUN2SOCKS 段落与失效保护说明补充 IPv4 默认路由复核；
  VERSIONS 增加 0071 索引。

验证（2026-12-14）：

- 红测：root.82 的 helper（`c015c66`）上 `tunblock4` 失败
  （`install_routes accepted a silently missing IPv4 default route`）；
  root.82 的 `tun2socks.sh`（`7fa2e74`）上 `block4fail` 失败
  （`do_up accepted a missing IPv4 default route`）。root.83 上两者通过。
- `test-root-dns6`、`test-root-ipv6-failclose`、`test-rule-batching`、
  `test-root-capture-policy`、`test-root-uid`、`test-tether-clients`、
  `test-stale-listener`、`test-tether-sysctl`、`test-tun2socks-dns`、
  `test-tun2socks-batch`、`test-root-access` 全部通过；修改的测试脚本
  shellcheck 通过。
- Android NDK 30 交叉编译 helper 通过（sha256 `532535b4b4aac825ab05f7791e2c2705686cff10f28842c3acd23f5e8f12f145`）。
- CI run `49388324507`（head `fc9e74b`）全绿：check job `20:44:09 → 20:44:12 UTC`；
  build job `20:44:14 → 20:53:22（9m8s）`。
- 产物复检：full `49081602` B，sha256 `8138bbbcaf56db5bc4caf885b25406a0a16ea3884b5ae54deb7c10007da2c1eb`；
  slim `49133313` B，sha256 `45076fa65599a840da190f3d845cd2c11d4541ae069d671c80cf4ffddd300cf4`；versionName
  `1.20.4-root.83`，versionCode `2026120984`，cert
  `857b5056…1278b9`；v2 签名，zipalign `-P 16 4`、14 个库 16 KB ELF
  对齐、四个 helper PIE、slim 50 MiB 上限全部通过。helper sha256
  `8f9a9ce6280b8f18b64c387866ceda0c80e4c5c81ad2e16fc59d4c7e368a824d`。
- bot5 于 `20:56:06 / 20:56:00 UTC` 分别发送 full 与 slim。

## root.82 — IPv6 捕获表的默认路由也要真正进内核（2026-12-14）

root.64 与 root.81 已经把 IPv6 捕获路由和策略规则做成 fail-close，但捕获
表里的默认路由本身仍只依赖 `ip route replace` 的退出码：TUN helper 对兜底
的 `unreachable default` 完全不看返回值，TUN2SOCKS 对隧道默认和兜底默认都
不复核。如果隧道默认被拒绝、兜底又被以 0 接受却静默丢弃，table 100 里没有
任何默认路由；`ip rule ... uidrange ... lookup 100` 查不到路由时会继续下
一条规则，选中的应用 UID 最终落到 netd 的物理 IPv6 默认路由，流量绕过隧道
泄漏，而两个后端仍会写 ready。

实现：

- `helper/root-tun.c`：`install_routes()` 在 IPv6 规则安装后调用
  `ip_route_default_present(6, TABLE, ...)`，捕获
  `ip -6 route show default table 100` 的输出：隧道路径要求包含
  `dev <tun>`，黑洞路径要求 `unreachable`。缺失时日志
  `IPv6 capture table has no usable default route; refusing to start`，
  返回值置 false，`cmd_run()` 在写 `root-tun.ready` 前失败并由捕获策略
  回退下一后端。`runv()` 拆出 `runv_to()` 以捕获 stdout。
- `patches/0070-root-t2s-ipv6-default-verify.patch`（`tun2socks.sh`）：
  `do_up` 在 `install_access_rules 6` 之后，按 `access-prefs` 的捕获数量
  决定是否需要校验；隧道路径 `grep "dev $BB_TUN"`，黑洞路径
  `grep '^unreachable default'`，失败分别
  `cannot verify IPv6 default route; refusing to start TUN2SOCKS` /
  `cannot verify IPv6 black-hole route; refusing to start TUN2SOCKS`，
  `fail()` 清理规则并写 `root.status`。
- `helper/tests/ipv6-failclose-test.c`：新增 `blockfail` 模式
  （`TEST_ROUTE_STATE=none`：隧道默认被拒绝，兜底 replace 返回 0，但
  `route show` 无输出），断言 `install_routes()` 返回 false 且日志记录
  拒绝启动。
- `scripts/test-root-ipv6-failclose.sh`：新增 `T2S_NO_V6_DEFAULT` 与
  `blockfail` 场景，断言 `do_up` 失败、不写 ready、`root.status` 记录
  兜底路由缺失；`test-root-access.sh` 的 `ip` stub 应答路由探测。
- README 的 TUN/TUN2SOCKS 段落与 DNS 失效保护说明补充默认路由复核；
  VERSIONS 增加 0070 索引。

验证（2026-12-14）：

- 红测：root.81 的 helper 上 `blockfail` 模式失败
  （`install_routes accepted a silently missing IPv6 default route`）；
  root.81 的 `tun2socks.sh` 上 `blockfail` 场景失败
  （`do_up accepted a missing IPv6 default route`）。root.82 上两者通过。
- `test-root-dns6`、`test-root-ipv6-failclose`、`test-rule-batching`、
  `test-root-capture-policy`、`test-root-uid`、`test-tether-clients`、
  `test-stale-listener`、`test-tether-sysctl`、`test-tun2socks-dns`、
  `test-tun2socks-batch`、`test-root-access` 全部通过；修改的测试脚本
  shellcheck 通过。
- Android NDK 30 交叉编译 helper 通过（sha256 `4aa732d09931c1b97943ba37a0ab9695d9004190427d005ef7ced627648bb01f`）。
- CI run `49385276243`（head `5ddf2e8`）全绿：check job `20:28:58 → 20:29:04 UTC`；
  build job `20:29:06 → 20:37:04（7m58s）`。
- 产物复检：full `49081442` B，sha256 `6a6dfa7e29c46a6404737d9131efe327a968b48f851856a153e6054db3007361`；
  slim `49133313` B，sha256 `e64633c17616c66ecd6ec8e07546c462671a27daa01b43d6631aaf758d27250a`；versionName
  `1.20.4-root.82`，versionCode `2026120983`，cert
  `857b5056…1278b9`；v2 签名，zipalign `-P 16 4`、14 个库 16 KB ELF
  对齐、四个 helper PIE、slim 50 MiB 上限全部通过。helper sha256
  `4c268daf2a3f5b92246fe38d38067c1244063b6764ea2e5bb9a29cb0218bb0e2`。
- bot5 于 `20:37:50 / 20:37:56 UTC` 分别发送 full 与 slim。

## root.81 — IPv6 捕获规则装不进内核时拒绝启动（2026-12-14）

root.64 把 TUN 与 TUN2SOCKS 的 IPv6 默认路由和捕获规则拆开：路由失败时
仍安装规则并向捕获表写 `unreachable default`。但两处都只把 IPv6 捕获规则
（`ip -6 rule ... uidrange ... lookup 100`）的失败记进日志：TUN helper
继续写 `root-tun.ready`，TUN2SOCKS 的 `do_up` 继续写 `root-t2s.ready`。
如果 `ip -6 rule add` 被拒绝（批量与逐条回退都失败），捕获表根本不会被
选中，选中的应用 UID 落回 netd 的物理 IPv6 默认路由，流量绕过隧道泄漏，
而界面仍显示后端运行中。

实现：

- `helper/root-tun.c`：`install_routes()` 记录 IPv6 捕获规则的安装结果；
  失败时日志改为 `IPv6 capture rules not installed; refusing to start`，
  返回值与 DNS 校验结果相与。`cmd_run()` 的失败消息改为
  `cannot install or verify TUN capture rules; refusing to start`，在写
  `root-tun.ready` 前 `fail()`，由 `RootCapturePolicy.attemptOrder` 回退
  下一后端。
- `patches/0069-root-t2s-ipv6-rules-failclose.patch`（`tun2socks.sh`）：
  `do_up` 在路由成功和 `unreachable default` 两条路径上，
  `install_access_rules 6` 失败时不再只记日志，而是
  `fail "cannot install IPv6 policy rules (uidrange)"`；`do_down` 删除
  已部分安装的规则，App 读取 `root.status` 后回退。
- `helper/tests/ipv6-failclose-test.c`：新增 `rules` 模式
  （`TEST_FAIL6_RULES` 让 `ip -6 -batch` 与逐条 `ip -6 rule add` 都失败），
  断言 `install_routes()` 返回 false 且日志记录拒绝启动。
- `scripts/test-root-ipv6-failclose.sh`：新增 `T2S_FAIL_V6_RULES` 与
  `rules` 场景，断言 `do_up` 失败、不写 ready、`root.status` 记录错误，
  同时逐条回退仍被尝试。
- README 的 TUN/TUN2SOCKS 段落、DNS 失效保护说明与访问控制段补充 IPv6
  捕获规则 fail-close；VERSIONS 增加 0069 索引。

验证（2026-12-14）：

- 红测：root.80 的 helper 上 `rules` 模式失败
  （`install_routes accepted missing IPv6 capture rules`）；root.80 的
  `tun2socks.sh` 上 `rules` 场景失败
  （`do_up accepted missing IPv6 policy rules`）。root.81 上两者通过。
- `test-root-dns6`、`test-root-ipv6-failclose`、`test-rule-batching`、
  `test-root-capture-policy`、`test-root-uid`、`test-tether-clients`、
  `test-stale-listener`、`test-tether-sysctl`、`test-tun2socks-dns`、
  `test-tun2socks-batch`、`test-root-access` 全部通过；修改的测试脚本
  shellcheck 通过。
- Android NDK 30 交叉编译 helper 通过（sha256 `ec64aaaff3f6d58d35a42c230c63e2b5f1371e4b4fa9087d212e4b92c175450e`）。
- CI run `49382161134`（head `a4e21b7`）全绿：check job `20:13:46 → 20:13:50 UTC`；
  build job `20:13:53 → 20:22:53（9m0s）`。
- 产物复检：full `49080910` B，sha256 `fee413c2b421d8d13914a6f08bcd76ad01262994db1d81e589e9fb5e8d1e6102`；
  slim `49133313` B，sha256 `e5a832cdb29f4a661cfa5f890e74f17b90dfdacea6ddce68a09688bd07df4639`；versionName
  `1.20.4-root.81`，versionCode `2026120982`，cert
  `857b5056…1278b9`；v2 签名，zipalign `-P 16 4`、14 个库 16 KB ELF
  对齐、四个 helper PIE、slim 50 MiB 上限全部通过。helper sha256
  `08809ce2e8c623edbc2b7c1acf1fed509a602836a20498f2b3563c6d91f3ba9c`。
- bot5 于 `20:23:32 / 20:23:38 UTC` 分别发送 full 与 slim。

## root.80 — fake-DNS 链没挂进 OUTPUT 时拒绝启动（2026-12-14）

root.79 校验了 `BETTBOX_TUN` / `BETTBOX_T2S_DNS` 里的 `:53` DNAT 规则本身，
但没有校验 nat OUTPUT 上把流量送进这条链的跳转。某些 iptables 构建会以 0
接受 `-A OUTPUT -j` 却在写内核时静默丢弃：链里 DNAT 规则齐全、`-C` 也查
得到，但没有任何查询会走到链上。此时两个后端仍报告 fake-IP 已启用，被捕获
应用发往路由器的 DNS 会经 `throw`/LAN 绕过路径明文直连。

实现：

- `helper/root-tun.c`：`install_dns_chain()` 在挂好 OUTPUT 跳转后、写入
  DNAT 批之前，用 `-t nat -C OUTPUT -j BETTBOX_TUN` 复核当前地址族；缺失时
  记录 `DNS chain hook verification failed (family=N)` 并返回 false。
  `install_routes()` 已有的返回值传播让 `cmd_run()` 在写 `root-tun.ready`
  前 `fail()`，App 按既有 `RootCapturePolicy.attemptOrder` 回退下一后端。
  访问列表为空时仍在挂接后直接返回成功（没有需要劫持的 UID）。
- `patches/0068-root-t2s-dns-hook-verify.patch`（`tun2socks.sh`）：新增
  `verify_dns_hook()`，在提交 per-UID 规则批（restore 与逐条 `-A` 两条
  路径）之前对活动地址族执行 `-C OUTPUT -j BETTBOX_T2S_DNS[6]`；未挂上时
  打印 `DNS chain is not hooked into OUTPUT` 并返回 1，`do_up()` 不写 ready
  文件、在 `root.status` 记录启动错误。访问列表为空时仍返回 2 并继续。
- `helper/tests/access-rules-test.c` + `scripts/test-root-access.sh`：新增
  `tunnohook`（`T2S_SILENT_HOOK` 下 `-A OUTPUT -j` 被接受但未写入，
  `install_routes()` 必须返回 false；断言两族 `-C OUTPUT -j BETTBOX_TUN`
  确实发出、DHCP 批之前的 DNAT 规则没有写入）。
- `scripts/test-tun2socks-dns.sh`：stub 增加 `T2S_SILENT_HOOK`，新增
  `silent hooks`（`install_dns_rules` 必须失败、两族 `-C OUTPUT` 必须探测、
  不得提交 RESTORE 批、日志出现链未挂接错误）与 `up silent hooks`
  （`do_up` 必须失败、不写 ready、`root.status` 记录错误）两个场景。
- `scripts/test-root-dns6.sh`：stub 改为从已接受的 `-A OUTPUT` 行回答
  `-C OUTPUT -j`，TUN 正常路径在新增复核后仍能走到 DNAT 规则。
- README 的 TUN/TUN2SOCKS 段落与 DNS 失效保护说明补充 OUTPUT 挂接校验；
  VERSIONS 增加 0068 索引。

验证（2026-12-14）：

- 红测：root.79 的 helper（无 hook 复核）上 `tunnohook` 失败，输出
  `install_routes accepted a silently missing DNS DNAT or chain hook`；
  root.79 的 `tun2socks.sh` 上 `silent hooks` 失败（stub 记录了两条
  `-C OUTPUT` 探测，规则链未挂接仍被接受）。root.80 上两者通过。
- `test-root-dns6`、`test-root-ipv6-failclose`、`test-rule-batching`、
  `test-root-capture-policy`、`test-root-uid`、`test-tether-clients`、
  `test-stale-listener`、`test-tether-sysctl`、`test-tun2socks-dns`、
  `test-tun2socks-batch`、`test-root-access` 全部通过；修改/新增的测试
  脚本 shellcheck 通过。
- Android NDK 30 交叉编译 helper 通过（sha256 `2baf8c87…dcc14`）。
- CI run `49379406044`（head `9ffb5f9`）全绿：check job 20:00:23 →
  20:00:29 UTC；build job 20:00:31 → 20:11:22（10m51s）。
- 产物复检：full `49080850` B，sha256 `f57cef95c0ce83cdd2d2fe62445fb66dd1ec69fe95325855853bf5b9f41b7694`；
  slim `49133313` B，sha256 `552251e53c2fa9c120e1d59cc88bb82a2db20985ffd4d94be4bbf98f11affbd9`；versionName
  `1.20.4-root.80`，versionCode `2026120981`，cert
  `857b5056…1278b9`；v2 签名，zipalign `-P 16 4`、14 个库 16 KB ELF
  对齐、四个 helper PIE、slim 50 MiB 上限全部通过。helper sha256
  `fc9ece7e23091547529e0b8e2d18d674c5ad62424c10d0de36dbdc97793fdf23`。
- bot5 于 `20:09:41 / 20:09:47 UTC 分别发送 full 与 slim` 分别发送 full 与 slim。

## root.79 — TUN/TUN2SOCKS 的 :53 DNAT 装不进内核时拒绝启动（2026-12-14）

TUN (ROOT) 与 TUN2SOCKS 都依赖 nat OUTPUT 的 fake-DNS `:53` DNAT。TUN 的
`install_dns_chain()` 从 root.68 起已经对首个捕获 UID 做 UDP/TCP `-C`
校验，但 `install_routes()` 忽略了它的返回值，helper 仍然写
`root-tun.ready`；TUN2SOCKS 则只检查 `iptables-restore`/`-A` 的退出码，
iptables 返回 0 却没有把规则放进内核时，脚本仍记录 fake-IP enabled 并写
`root-t2s.ready`。两种情况下核心的 fake-IP 都实际失效，而捕获应用发往
路由器等局域网 DNS 的 `:53` 会经 `throw`/LAN 绕过路径明文直连。

实现：

- `helper/root-tun.c`：`install_routes()` 改为返回 IPv4 与 IPv6 两个
  `install_dns_chain()` 结果的与值；任一族的 DNAT 安装或内核校验失败时
  记录具体是 IPv4 还是 IPv6，`cmd_run()` 在写 `root-tun.ready` 之前调用
  `fail("cannot verify TUN DNS hijack; refusing to start")`。`fail()` 会
  `cleanup_all()` 并退出，App 侧按 helper 退出处理并走既有
  `RootCapturePolicy.attemptOrder` 回退，不会带着明文 DNS 继续运行。
- `patches/0067-root-t2s-dns-verify.patch`（`tun2socks.sh`）：
  `install_dns_ranges()` 记录首个有效访问区间，返回 0（已安装并校验）、
  2（访问列表为空，无需 DNAT）或 1（安装/校验失败）；restore 与逐条 `-A`
  两条路径结束后都对首个区间执行 UDP/TCP `iptables`/`ip6tables -C`。
  `install_dns_rules()` 把硬失败传给 `do_up()`，由后者在写 ready 文件前
  `fail`；空访问列表只记录「fake-IP unavailable」并继续启动，核心 DNS
  监听未就绪（`BB_DNS`/`BB_DNS6` 为空）仍按原设计容忍。
- `helper/tests/access-rules-test.c` + `scripts/test-root-access.sh`：新增
  `tunok`（完整 DNAT，`install_routes()` 必须返回 true）与 `tunsilentnat`
  （`T2S_SILENT_DNAT` 下 `-C` 查不到规则，必须返回 false）场景，并断言
  两族 `-C` 探测确实发出。
- `scripts/test-tun2socks-dns.sh`：stub 的 `-C` 改为从实际接受的规则里
  查找，新增 `silent dnats`（`install_dns_rules` 必须失败）、`up silent
  dnats`（`do_up` 必须失败、不得写 ready、`root.status` 记录错误）和
  `up complete dnats`（成功路径继续写 ready）三个场景；
  `scripts/test-tun2socks-batch.sh` 改为显式断言 2 条 `-C` 探测且不再把
  `-C` 误计为直接 `-A`。
- README 的 TUN/TUN2SOCKS 段落和 DNS 失效保护说明补充这次 fail-close；
  VERSIONS 增加 0067 索引。

验证（2026-12-14）：

- 红测：把 root.78 的 `install_routes()` 改成返回 bool 且恒为 true 以复现
  旧行为后，`tunsilentnat` 失败；root.78 的 `tun2socks.sh` 上
  `silent dnats` 失败。root.79 上两者通过。
- `test-root-access`、`test-tun2socks-dns`、`test-tun2socks-batch`、
  `test-rule-batching`、`test-root-capture-policy`、`test-root-ipv6-failclose`、
  `test-tether-clients`、`test-root-uid`、`test-root-dns6`、
  `test-stale-listener`、`test-tether-sysctl` 全部通过；新增/修改的测试
  脚本 shellcheck 通过。
- Android NDK 30 交叉编译 helper 通过。
- CI run `49373229252`（head `dfc70ea`）全绿：check job 19:29:51 →
  19:29:55 UTC；build job 19:29:57 → 19:38:50（8m53s）。
- 产物复检：full 49,080,670 B，sha256
  `b45279af4a3fe600aa91a884f9eb1d6389dad025e223a7a776eca5cacd44ff00`；
  slim 49,133,313 B，sha256
  `6e07698e29b7ab26758e6fe73a3d234c2a764109d72b8f902ff5b9f835eedb19`；
  versionName `1.20.4-root.79`，versionCode `2026120980`，cert
  `857b5056…1278b9`；v2 签名，zipalign `-P 16 4`、14 个库 16 KB ELF
  对齐、四个 helper PIE、slim 50 MiB 上限全部通过。helper sha256
  `1f5b7fc896e1e002fbf046dc1f9fc102f2b5335a9b48e6f8b7a10de047f813ec`，与
  root.78 的 `fd4de57b…` 不同，确认打包的是新 helper。
- bot5 于 2026-12-14 19:39:17 / 19:39:21 UTC 分别发送 slim 与 full。

## root.78 — 纯 REDIRECT 的 IPv6 TCP/53 也要先于 LAN RETURN（2026-12-14）

root.77 把纯 REDIRECT 的 IPv6 UDP/53 `REJECT` 提前到 LAN RETURN 之前，但
`BETTBOX_REDIR6` 的通用 TCP `REJECT` 仍排在 `fe80::/10` 与 `fc00::/7` 的
RETURN 之后。核心 DNS 监听不可用（没有 IPv6 DNS DNAT）时，解析器在 UDP/53
被拒后改用 TCP 向路由器等 IPv6 局域网 DNS 重试，TCP/53 会先命中 LAN RETURN，
以明文直连，而不是被拒绝并回落 IPv4。

实现：

- `helper/root-tun.c`：`install_redir_ipv6_guard()` 在 LAN RETURN 前按 UID
  追加 `tcp --dport 53 REJECT`，并把该规则加入对首个捕获 UID 的 `-C`
  校验；UDP 被拒后的 TCP 重试不会明文直连。通用 TCP 与 UDP/443 拒绝仍在
  RETURN 之后，局域网其他 TCP 服务与 LAN QUIC 继续直连；新增规则仍与现有
  guard 规则在同一个 `iptables-restore` 批次里。
- `helper/tests/access-rules-test.c` 新增 `redir6dns6silent`（仅 REDIR6 的
  TCP/53 REJECT 被静默丢弃）场景；`scripts/test-root-access.sh` 新增
  `T2S_SILENT_REDIR6_DNS_TCP` stub、REDIR6 顺序与 `-C` 断言；
  `helper/tests/rule-batch-test.c` 固定 REDIR6 TCP/53 规则数随访问范围
  线性增长、restore 批次数不变。

验证（2026-12-14）：

- 新断言在 root.77 helper 上失败（`FAIL [redir6ok]: missing ip6tables ...
  BETTBOX_REDIR6 -p tcp --dport 53 ... -j REJECT`），root.78 helper 上
  通过；`test-root-access`、`test-rule-batching`、
  `test-root-capture-policy`、`test-root-ipv6-failclose`、
  `test-tether-clients`、`test-root-uid`、`test-tun2socks-dns`、
  `test-tun2socks-batch`、`test-root-dns6`、`test-stale-listener`、
  `test-tether-sysctl` 全部通过；shellcheck 通过。
- Android NDK 30 交叉编译 helper 通过。
- CI run `49368616465`（head `ad83c0e`）全绿：check job 19:07:34 →
  19:07:42 UTC；build job 19:07:45 → 19:15:49（8m04s）。
- 产物复检：full 49,080,238 B，sha256
  `745e20b79ebeec7e491adb6ff9b1928c64e8de83db9bf0a95d943172bc83ff9a`；
  slim 49,133,313 B，sha256
  `7eb91be704824f9d22cc2f0918a4610563255dc47d76c7708fe6c8a3762ba92f`；
  versionName `1.20.4-root.78`，versionCode `2026120979`，cert
  `857b5056…1278b9`；v2 签名，zipalign `-P 16 4`、14 个库 16 KB ELF
  对齐、四个 helper PIE、slim 50 MiB 上限全部通过。helper sha256
  `fd4de57bc1df014d34a209718afd839bd33a5349ebef812634a923104fbae1c2`，与
  root.77 的 `973284d5…` 不同，确认打包的是新 helper。
- bot5 于 2026-12-14 19:16:14 / 19:16:18 UTC 分别发送 slim 与 full。

## root.77 — IPv6 DNS 失效保护优先于 LAN RETURN（2026-12-14）

root.75 把 IPv4 的 DNS 失效保护提前到 LAN RETURN 之前，但两个 IPv6 filter
guard 仍然先放行 `fe80::/10` 与 `fc00::/7`，再执行 DNS 规则。没有 IPv6 DNS
DNAT 时（内核缺少 ip6tables nat，或只提供了 IPv4 DNS relay），被选中 App
发往路由器的 IPv6 DNS 会先命中 LAN RETURN，以明文直连：

- 纯 REDIRECT 的 `BETTBOX_REDIR6` 里，按 UID 的 UDP/53 `REJECT` 排在
  link-local/ULA RETURN 之后，失效保护被遮住；
- TPROXY/hybrid 的 `BETTBOX_TPROXY6` 里，缺少 IPv6 DNS DNAT 时 TCP/53
  没有专门的拒绝规则；通用 TCP `REJECT` 同样排在 LAN RETURN 之后。

实现：

- `helper/root-tun.c`：
  - `install_redir_ipv6_guard()` 把按 UID 的 UDP/53 `REJECT` 放入 guard
    batch 的最前面（loopback RETURN 之后），随后才是
    `fe80::/10`/`fc00::/7`/`ff00::/8` 的 RETURN 与通用 TCP、UDP/443
    `REJECT`；仍保持单个 `iptables-restore` 批次，LAN 服务与 LAN QUIC
    继续直连。
  - `install_tproxy6_tcp_guard()` 接收 `dns6_hijack`：DNAT 不可用时先批量
    写入按 UID 的 TCP/53 `REJECT`，再写 LAN RETURN 与通用 TCP `REJECT`；
    DNAT 可用时维持原规则。新增对首个捕获 UID 的 `-C` 校验，规则被静默
    丢弃时记录 `IPv6 DNS reject guard incomplete; refusing to let TCP :53
    bypass the LAN RETURN` 并拒绝后端。
- `helper/tests/access-rules-test.c` 新增 `redir6ok`、`tproxy6nodns`、
  `tproxy6dnssilent` 三个场景；`scripts/test-root-access.sh` 新增
  `T2S_SILENT_TPROXY6_DNS` stub 与顺序/`-C` 断言，并让 stub 的 `-C`
  能识别 `-I <builtin> 1` 挂载的链。

验证（2026-12-14）：

- 新断言在 root.76 helper 上失败（`nonat` 缺 IPv6 TCP/53 REJECT），
  root.77 helper 上通过；`test-root-access`、`test-rule-batching`、
  `test-root-capture-policy`、`test-root-ipv6-failclose`、
  `test-tether-clients`、`test-root-uid`、`test-tun2socks-dns`、
  `test-tun2socks-batch`、`test-root-dns6`、`test-stale-listener`、
  `test-tether-sysctl` 全部通过；shellcheck 通过。
- Android NDK 30 交叉编译 helper 通过。
- CI run `49360645818`（head `227fba1`）全绿：check job 18:28:48 →
  18:28:50 UTC；build job 18:28:53 → 18:36:39（7m46s）。
- 产物复检：full 49,080,270 B，sha256
  `f3c07c451c6a2801410cffbbaac6cdf51181a0fdd35a8831b47df5f39b9d530a`；
  slim 49,133,313 B，sha256
  `9f7d57d45c03a0d6f551e3b2e8880916c54d5aef4c5210fe67898ee7d71ba374`；
  versionName `1.20.4-root.77`，versionCode `2026120978`，cert
  `857b5056…1278b9`；v2 签名，zipalign `-P 16 4`、14 个库 16 KB ELF
  对齐、四个 helper PIE、slim 50 MiB 上限全部通过。helper sha256
  `973284d55299f2f893d0f1aec078ad2d2e514278961b16b6cd86c064fda2755c`，与
  root.76 的 `cad849e7…9f56` 不同，确认打包的是新 helper。
- bot5 于 2026-12-14 18:37:15 / 18:37:18 UTC 分别发送 slim 与 full。

## root.76 — DNS 回退规则也要过内核 `-C` 校验（2026-12-14）

root.75 把 TPROXY 与 tether 的 DNS 回退规则提到 LAN RETURN 之前，但只信任
iptables 命令的退出码。部分 iptables 构建会接受规则并返回 0，实际却没有把
规则装进内核（root.68 针对 DNS DNAT 修过同类问题）。这时 helper 以为
DNS 已被 MARK/TPROXY，实际 DNS 仍会命中后面的 LAN RETURN，发往路由器的
`:53` 以明文直连；tether 的 IPv6 没有 DNAT，始终依赖该回退，影响更大。

实现：

- `helper/root-tun.c`：
  - `install_dns_fallback_marks()` 在批量 MARK 之后用 `-C` 校验第一个捕获
    UID 的 UDP/53 MARK（IPv4 与 IPv6 各一次）；内核里缺失时记录错误并返回
    失败，`install_tproxy_rules()` 拒绝启动。
  - `install_tether_rules()` 在 IPv4 DNS DNAT 不可用时校验首个 `ap+` 接口
    的 UDP/TCP :53 TPROXY 回退规则；IPv6 回退始终存在，因此在所有模式下
    都校验 UDP/TCP :53 TPROXY。任一缺失即拒绝启动，不让客户端 DNS 走
    LAN RETURN。
- `helper/tests/access-rules-test.c` 新增 `tproxysilentdns`、
  `tethersilentdns`、`tetherdns6silent` 三个场景，模拟 iptables 返回 0
  但规则未安装，并要求对应 builder 拒绝；`scripts/test-root-access.sh`
  的 stub 支持 `T2S_SILENT_DNS_MARK` / `T2S_SILENT_TETHER_DNS`，断言
  `-C` 探测与错误日志。

验证（2026-12-14）：

- 新断言在 root.75 helper 上失败（`tproxysilentdns` 未记录校验失败），
  root.76 helper 上通过；`test-root-access`、`test-rule-batching`、
  `test-root-capture-policy`、`test-root-ipv6-failclose`、
  `test-tether-clients`、`test-root-uid`、`test-tun2socks-dns`、
  `test-tun2socks-batch`、`test-root-dns6`、`test-stale-listener`、
  `test-tether-sysctl` 全部通过；shellcheck 通过。
- Android NDK 30 交叉编译 helper 通过。
- CI run `49356578005`（head `648eabc`）全绿：check job 18:09:11 →
  18:09:15 UTC；build job 18:09:17 → 18:16:26（7m9s）。
- 产物复检：full 49,079,110 B，sha256
  `f64fa8bbcaeafaf3d3fa5faa51e5f3dbc45b8371ed876acf97caa14fa38f92db`；
  slim 49,129,217 B，sha256
  `9a04177cd00cb15cdb550288922ef6514a448f0c233701ebcd81bcbd3290932e`；
  versionName `1.20.4-root.76`，versionCode `2026120977`，cert
  `857b5056…1278b9`；v2 签名，zipalign `-P 16 4`、14 个库 16 KB ELF
  对齐、四个 helper PIE、slim 50 MiB 上限全部通过。helper sha256
  `cad849e7ea8f34b2c59194542827a27762fe1b1b06217cbf12e2af099e6e9f56`，与
  root.75 的 `0a0d5314…dc05` 不同，确认打包的是新 helper。
- bot5 于 2026-12-14 18:26:17 / 18:26:20 UTC 分别发送 slim 与 full。

## root.75 — DNS 失效保护优先于局域网 RETURN（2026-12-14）

root.73 把 LAN RETURN 放在各后端的 DNS 回退规则之前。核心 DNS 监听不可用
时（或者内核没有 ip6tables nat 表），发往路由器（局域网地址）的 `:53`
会先命中 RETURN：

- 纯 REDIRECT 的 QUIC 链里，按 UID 的 UDP/53 `REJECT` 被 LAN RETURN
  遮住，查询以明文直接发往路由器，而不是让解析器回落 TCP；
- TPROXY/hybrid 的 mangle 链里，本应留在 TPROXY 的 UDP/53 没被 MARK，
  直接走物理网络；
- tether 的 mangle 链同样把客户端 DNS 放回局域网，没有交给透明监听。

实现：

- `helper/root-tun.c`：`install_redir_rules()` 在 DNS DNAT 不可用时，先把
  按 UID 的 UDP/53 `REJECT` 批量装入 QUIC 链，再装 LAN RETURN，最后装
  UDP/443 `REJECT`；局域网 QUIC 仍直连。
- 新增 `install_dns_fallback_marks()`：DNS DNAT 不可用时，把选中 UID 的
  UDP/53 `MARK` 装到 LAN RETURN 之前（IPv4 与 IPv6 各一套）；DNAT 可用
  时原有的 `:53 RETURN` 也提前到 LAN RETURN 之前。
- tether：`add_tether_bypasses()` 只负责 LAN RETURN；每个客户端接口先装
  DNS 规则——DNAT 可用时 `:53 RETURN`，不可用时直接 `TPROXY` 到 7896，
  都位于 LAN RETURN 之前；IPv6 始终走 TPROXY 回退。
- `helper/tests/access-rules-test.c` 新增 `tetherdnsdown` 场景；
  `scripts/test-root-access.sh` 在 allow/nonat/nodns/redirnodns/
  tetherdnsdown 中新增 `before()` 断言，锁定 DNS 规则先于 LAN RETURN。

验证（2026-12-14）：

- 新断言在 root.74 helper 上失败（LAN RETURN 在前），root.75 helper 上
  通过；`test-root-access`、`test-rule-batching`、`test-root-capture-policy`、
  `test-root-ipv6-failclose`、`test-tether-clients`、`test-root-uid`、
  `test-tun2socks-dns`、`test-tun2socks-batch`、`test-root-dns6`、
  `test-stale-listener`、`test-tether-sysctl` 全部通过。
- Android NDK 30 交叉编译 helper 通过。
- CI run `49352034502`（head `2b918d0`）全绿：check job 17:47:16 →
  17:47:19 UTC；build job 17:47:21 → 17:56:59（9m38s）。
- 产物复检：full 49,078,570 B，sha256
  `fa4ad08637e7c834f138b05557c8b3e4edf5b898bdb4e0f693dfb0fa5c203fc1`；
  slim 49,129,217 B，sha256
  `c9e899b4bf3120c60e5a7c82b608b439e8a34c4724e40269fc743057966bda38`；
  versionName `1.20.4-root.75`，versionCode `2026120976`，cert
  `857b5056…1278b9`；v2 签名，zipalign `-P 16 4`、14 个库 16 KB ELF
  对齐通过。helper sha256 `0a0d5314…dc05`，与 root.74 的 `057bd719…a0ef`
  不同，确认打包的是新 helper。
- bot5 于 2026-12-14 17:57:23 / 17:57:27 UTC 分别发送 slim 与 full。

## root.74 — DNS 劫持优先于局域网 RETURN（2026-12-14）

root.73 在 REDIRECT 的 nat 链里把 8 条 LAN RETURN 装在了 DNS DNAT 之前。
Android 的解析器通常指向路由器（局域网地址），该 `:53` 查询会先命中
RETURN，直接走局域网，绕过核心的 fake-IP 与域名规则；纯 REDIRECT 与
hybrid 都受影响。TPROXY 的 LAN 放行在 mangle 链、DNS 在 nat 链，hook
顺序本来就是 DNAT 先；BPF2SOCKS 的 DNS 强代理也在 bypass CIDR 之前。

实现：

- `helper/root-tun.c`：`add_lan_returns()` 增加可选 `batch` 参数；有 batch
  时把 RETURN 追加为规则行而不是立即执行，保持调用方给定的顺序。
  `install_redir_rules()` 把 LAN RETURN 延迟到 DNS DNAT 之后、TCP
  REDIRECT 之前加入同一个 nat batch；无 batch 的逐条回退路径顺序相同。
  REDIRECT/QUIC/TPROXY/tether 的其它调用仍传 NULL，行为不变。
- `scripts/test-root-access.sh`：在 allow 模式下新增 `before()` 断言，
  要求 UDP 与 TCP 的 DNS DNAT 都出现在 `BETTBOX_REDIR` 的 LAN RETURN
  之前；原来的 LAN RETURN 早于 REDIRECT/MARK 断言保留。

验证（2026-12-14）：

- 新断言在 root.73 helper 上失败（RETURN 在前），root.74 helper 上通过；
  `test-root-access`、`test-rule-batching`、`test-root-capture-policy`、
  `test-root-ipv6-failclose`、`test-tether-clients`、`test-root-uid`、
  `test-tun2socks-dns`、`test-tun2socks-batch`、`test-root-dns6`、
  `test-stale-listener`、`test-tether-sysctl` 全部通过。
- Android NDK 30 交叉编译 helper 通过。
- CI run `49348270592`（head `e628e4e`）全绿：check job 17:29:19 →
  17:29:22 UTC；build job 17:29:25 → 17:38:52（9m26s）。
- 产物复检：full 49,077,958 B，sha256
  `30e2dac04c4ba7c76be7b62097a0ce30fea7878db76c8b214086a4d232e33c91`；
  slim 49,129,217 B，sha256
  `465e2b36a429978a23b032128eb0e2cfd58efdb05b6985cf8a1a50f4fa22c8b7`；
  versionName `1.20.4-root.74`，versionCode `2026120975`，cert
  `857b5056…1278b9`；v2 签名，zipalign `-P 16 4`、14 个库 16 KB ELF
  对齐通过。helper sha256 `057bd719…a0ef`，与 root.73 的 `cec56549…b6ff0`
  不同，确认打包的是新 helper。
- bot5 于 2026-12-14 17:39:25 / 17:39:28 UTC 分别发送 slim 与 full。

## root.73 — 局域网目标不再进入任何捕获后端（2026-12-14）

TUN(ROOT) 与 tether 原本就放行私有/链路本地目标，但 REDIRECT、它的
QUIC 拒绝链、TPROXY 与 BPF2SOCKS 没有：被选中代理的 App 访问同一 Wi-Fi
下的 NAS、打印机、路由器、投屏或 Tailscale 节点时，流量会被送进核心；
UDP/443 还会被 QUIC 拒绝链直接 `REJECT`。

实现：

- `helper/root-tun.c`：把各后端分散的私有网段表合成一张
  `g_lan_v4_dst`（`10/8`、`100.64/10`、`127/8`、`169.254/16`、
  `172.16/12`、`192.168/16`、`224/4`、`240/4`）与 `g_lan_v6_dst`
  （`::1/128`、`fe80::/10`、`fc00::/7`、`ff00::/8`）；新增
  `add_lan_returns()` 在指定表/链上按族追加 `-d <cidr> -j RETURN`，
  tether 额外匹配客户端接口。
- TUN 的 throw 路由改用同一张表（补上 `127/8` 与 `::1/128`；回环实际由
  local 表处理，这里是显式兜底）；REDIRECT 的 nat 链、QUIC 的 filter 链、
  TPROXY 的 mangle 链、tether 的 mangle 链都在各自的
  REDIRECT/MARK/REJECT 之前插入这些 RETURN。
- BPF2SOCKS 的配置新增 `bypassPrivateCidrsV4/V6`，直接复用同一张表；
  vendored bpf2socks（`2515e9a`）运行时已支持这两个字段，无需改二进制。
- `helper/tests/rule-batch-test.c`：固定直调 RETURN 增加 16 条
  （REDIRECT 与 QUIC 各 8 条），直调上限从 40 调到 48；每 UID 规则仍必须
  走 restore 文件，批量边界不变。
- `scripts/test-root-access.sh`：逐条断言 REDIR/TPROXY/tether 的 IPv4
  LAN RETURN 与 TPROXY/tether 的 IPv6 RETURN；新增 `before()` 断言
  LAN RETURN 早于 REDIRECT/MARK，`redirnodns` 下 QUIC 的 LAN RETURN 早于
  UDP/443 `REJECT`；并校验 BPF2SOCKS JSON 中的两个 CIDR 列表。
- README 新增「局域网直连（root.73）」小节。没有新增应用补丁，补丁栈与
  root.72 相同；改动只落在 helper、测试与文档。

验证（2026-12-14）：

- 主机回归 `scripts/test-root-access.sh` 与
  `scripts/test-rule-batching.sh` 全绿；Android NDK 交叉编译 helper 通过。
- 用 vendored bpf2socks 同 commit 的 `core/config.c` 解析生成的 JSON：
  `ok v4=8 v6=4 mode=1`。
- CI run `49344499022`（head `21b67e2`）全绿：check job 17:11:36 →
  17:11:42 UTC；build job 17:11:44 → 17:20:12（8m28s）。
- 产物复检：full 49,077,846 B，sha256
  `19727968fefe12380778a88d28a8cff565e1abe31c710d9e59eb6f55e2479b09`；
  slim 49,129,217 B，sha256
  `a9254a3109d299b9ec4a682ba7f263f74ed34c94f26b87a2d1f20fca93144950`；
  versionName `1.20.4-root.73`，versionCode `2026120974`，cert
  `857b5056…1278b9`；v2 签名，zipalign `-P 16 4`、14 个库 16 KB ELF
  对齐、helper `cec56549…b6ff0` 均通过。
- bot5 于 2026-12-14 17:22:04 / 17:22:10 UTC 分别发送 slim 与 full。

## root.72 — 恢复订阅热重载顶部进度条（2026-12-14）

root.42 曾用 0044 在订阅热重载时显示应用栏顶部的横向
`LinearProgressIndicator`；root.59 精简通用补丁栈时把 0044 和其他 16 个
非 ROOT 补丁一起删除（`82002b1`），此后 root.59–root.71 的订阅切换是
静默的：没有重启 splash，也没有顶部进度条，用户看不到切换正在进行。

实现：

- 从 root.42 的 `c75b61b` 原样恢复
  `patches/0044-root-hot-reload-progress.patch`，只改
  `lib/controller.dart` 的 `handleChangeProfile()` 热重载分支：进入时把
  `loadingProvider` 置 true，`finally` 收起；覆盖 `_applyProfile()`、
  `closeConnections`、`flushFakeIP`、`flushDnsCache`，失败恢复原订阅并
  提示。
- 这是 root.59 清理的唯一例外；0046、0048–0062 仍保持删除。VERSIONS
  的补丁索引和「已移除」表已同步，CI release notes 也改为
  「ROOT 捕获相关补丁与订阅热重载顶部进度条」。
- 未改 hot 判定、切换路径、加载态的其他调用点；未恢复其他通用补丁。

验证（2026-12-14）：

- 在干净 v1.20.4 树 `git am` 全部 50 个补丁通过；0044 位于 0043 之后，
  后续补丁不触碰同一 controller 块。
- CI run `49336745175`（head `c842d73`）全绿：check job 16:35:39 →
  16:35:44 UTC；build job 16:35:46 → 16:43:25（7m39s）。
- 产物复检：full 49,077,566 B，sha256
  `307b1147e7f40c07e439cddc037a658ce69347370070bbadbb1fc9fc1e478a04`；
  slim 49,129,217 B，sha256
  `f581b50bff416372b4bec6b05e9f2386dee2445b523dfb38f00d159a4874c0e9`；
  versionName `1.20.4-root.72`，versionCode `2026120973`，cert
  `857b5056…1278b9`；v2 签名（slim v2+v3），zipalign `-P 16 4`、14 个
  库 16 KB ELF 对齐、helper `63f89ac2…178f2` 均通过。
- bot5 于 2026-12-14 16:44:11 / 16:44:17 UTC 分别发送 full 与 slim。

## root.71 — IPv6 guard 半装失败时拆链（2026-12-14）

root.70 让 IPv6 guard 在双栈网络里 fail-close，但在 IPv4-only 主机上仍是
best-effort：`install_redir_ipv6_guard()` 失败时只返回 false，
`install_redir_rules()` 记一条 `IPv6 guard unavailable; no global IPv6
address` 就继续启动 IPv4 REDIRECT。问题是 guard 可能已经挂上 OUTPUT hook、
装好部分豁免规则，只是最后的内核 `-C` 校验没通过；这条半装的
`BETTBOX_REDIR6` 链会留在内核里。若网络之后获得 IPv6（同一 REDIRECT 不会
重启），残链只拒绝部分族，其余 IPv6 流量直连，看起来却像「guard 在工作」。

实现：

- `helper/root-tun.c`：`install_redir_ipv6_guard()` 的失败分支调用
  `cleanup_output_chain(6, "filter", REDIR6_CHAIN)`，先拆 `-D OUTPUT -j
  BETTBOX_REDIR6` hook 再 `-X` 链；IPv4-only 继续启动与双栈拒绝启动两条
  路径都走这里，启动前不再留下半套 guard。
- `helper/tests/access-rules-test.c` + `scripts/test-root-access.sh`：新增
  `T2S_SILENT_REDIR6_REJECT` 桩——`ip6tables -A ... -j REJECT` 返回 0 但
  不记账，让 hook 和豁免装好之后 `-C` 才失败；新增 `redir6partial`
  （只有 `fe80::1`）与 `redir6partial6`（`2001:db8::1`）两个模式。测试
  新增 `before()` 断言：`-D/-X` 必须出现在最终 IPv4 REDIRECT 内核 `-C`
  之前，用来区分「失败 guard 自己清理」与「后端收尾统一拆除」。
- README 的 REDIRECT 段落补充「只有链路本地地址时仍 best-effort 启动，
  但会拆掉半装 guard 链」。

验证（2026-12-14）：

- 15 项 host 回归全部通过；新断言在 root.70 helper 上失败（清理晚于
  IPv4 REDIRECT 校验），在 root.71 helper 上通过。
- CI run `49331662598`（head `4d37377`）全绿：check job 16:12:28 →
  16:12:31 UTC；build job 16:12:33 → 16:19:29（6m56s）。
- 发布产物用 `scripts/verify-apk.sh` 复检：versionName `1.20.4-root.71`，
  versionCode `2026120972`，native-code 仅 `arm64-v8a`，v2 签名，
  zipalign `-P 16 4` 通过，14 个库满足 16 KB ELF 对齐；APK 内
  `libbettbox-root-tunfd.so` 的 sha256 为
  `63f89ac2ea54bb146f63222ed827c02a34fba4971502a86eec300a3047c178f2`，
  与 root.70 的 `a35be460…e154` 不同。
- full: `Bettbox-1.20.4-root.71-arm64-v8a.apk`，49076938 字节，sha256
  `8250a1e752f0cd16a245be8143627e56a7d44174db26d3d3b2644845240b25c4`。
- slim（安装用）: `Bettbox-1.20.4-root.71-arm64-v8a-slim.apk`，
  49129217 字节，sha256
  `942a85d49b27560233f2fc8c278d96bef1ec238011d62c5014b6b97e992b31f4`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过。
- bot5 于 2026-12-14 16:23:46 UTC 分别发送 full 与 slim。

## root.70 — 双栈 IPv6 guard 失败时拒绝启动，IPv4-only 仍 best-effort（2026-12-14）

纯 REDIRECT 的 `install_redir_ipv6_guard()` 会 `REJECT` 捕获应用的 IPv6
TCP、QUIC 与 DNS，但 `install_redir_rules()` 直接丢弃返回值：guard 装不上
时 IPv4 REDIRECT 照常启动。双栈网络里浏览器会选择 IPv6 直连，页面能打开，
连接页却看不到；这与 root.65–root.69 修掉的泄漏同类。

实现：

- `helper/root-tun.c`：新增 `host_has_ipv6()`，读 `/proc/net/if_inet6` 的
  scope 00（全局，含 ULA），跳过 `lo`；链路本地 `fe80::` 不算，IPv4-only
  Wi-Fi 上也有它。guard 失败且存在捕获区间时：
  - 有全局 IPv6：`ok = false`，日志 `IPv6 guard incomplete; refusing to
    start REDIRECT while IPv6 is present`，由 supervisor 回退 TUN2SOCKS；
  - 只有链路本地：日志 `IPv6 guard unavailable; no global IPv6 address`，
    IPv4 REDIRECT 继续启动；
  - 无捕获 UID：日志 `IPv6 guard unavailable (no captured UIDs)`，不阻塞。
- 同函数的内核校验补上第一个捕获区间的 UDP/53 `REJECT`（原先只校验 TCP
  与 UDP/443），与 root.68/root.69 的「不信退出码」一致。
- `helper/tests/access-rules-test.c` + `scripts/test-root-access.sh`：新增
  `T2S_NO_REDIR6_GUARD` 桩与 `redir6guardfail` / `redir6guardfail4` 两个
  模式，测试通过 `-DIPV6_ADDR_PATH` 指向 fixture：
  - `redir6guardfail` 用 `2001:db8::1`（scope 00）断言拒绝启动、
    `install_redir_rules()` 返回 false、且 IPv4 TCP REDIRECT 仍在；
  - `redir6guardfail4` 只有 `fe80::1`（scope 20）断言不拒绝、返回 true，
    IPv4 REDIRECT 正常。
- `test-root-access.sh` 的 `run_mode` 现在会检查测试二进制退出码，错误的
  fail-close 判断不再被静默忽略。

验证（2026-12-14）：

- 15 项 host 回归全部通过；新测试在 root.69 helper 上打印
  `install_redir_rules accepted an incomplete IPv6 guard while IPv6 is
  present` 并失败，确认判据能抓住旧行为。
- CI run `49325295661`（head `35158f5`）全绿：check job 15:43:10 →
  15:43:15 UTC；build job 15:43:18 → 15:51:07（7m49s）。
- 发布产物用 `scripts/verify-apk.sh` 复检：versionName `1.20.4-root.70`，
  versionCode `2026120971`，native-code 仅 `arm64-v8a`，v2 签名，
  zipalign `-P 16 4` 通过，14 个库满足 16 KB ELF 对齐；APK 内
  `libbettbox-root-tunfd.so` 的 sha256 为
  `a35be4607af296df035b05a0a33a3937e5c2f1628c02f84d312b5997e029e154`，
  与 root.69 的 `07f09b4c…d714` 不同。
- full: `Bettbox-1.20.4-root.70-arm64-v8a.apk`，49076862 字节，sha256
  `b6eb66778e627e1e833375bc3c35cd72c11489f354c9003689a4ab6782e26a91`。
- slim（安装用）: `Bettbox-1.20.4-root.70-arm64-v8a-slim.apk`，
  49129217 字节，sha256
  `a11a5dcac731790d73ef0ac1857471ffa747cc7e65e56beb98f5954929963484`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过。
- bot5 于 2026-12-14 15:56:31 / 15:56:33 UTC 分别发送 full 与 slim。

## root.69 — QUIC 与 IPv6 TCP 防护装不上时拒绝启动（2026-12-14）

root.68 把 DNS DNAT 改成以内核 `-C` 校验为准，但同一类「命令返回成功而规则
不存在」还有两处只记日志：流量会绕过代理，表现为页面能打开、连接页却看不到。

- 纯 REDIRECT 没有 UDP 代理，filter 链的 UDP/443 `REJECT` 是 QUIC 唯一的
  约束。`BETTBOX_QUIC` 链建立或校验失败时，`install_redir_rules()` 只打印
  `UDP 443 may leak` 并继续，浏览器 QUIC 直接走物理网络。
- TPROXY/hybrid 用 IPv6 TCP guard 重置捕获应用的 IPv6 TCP，迫使双栈客户端
  回落 IPv4。guard 建立或校验失败时，`install_tproxy_rules()` 只打印
  `v6-only TCP may time out` 并继续，IPv6 TCP 未 mark 直接连出。

实现：

- `helper/root-tun.c`：
  - 纯 REDIRECT 在存在捕获区间且 `quic_ok == false` 时置 `ok = false`，
    日志 `UDP reject guard incomplete; refusing to start REDIRECT`；由
    supervisor 回退 TUN2SOCKS（有 UDP 代理）。
  - TPROXY/hybrid 在 `install_tproxy6_tcp_guard()` 失败且存在捕获区间时置
    `ok = false`，日志 `IPv6 TCP guard incomplete; refusing to let IPv6 TCP
    bypass the tunnel`；没有捕获 UID 时仍只记录
    `IPv6 TCP guard unavailable (no captured UIDs)`，空配置不阻塞启动。
- `helper/tests/access-rules-test.c` + `scripts/test-root-access.sh`：新增
  `redirquicfail` / `tproxy6guardfail` 模式及 `T2S_NO_QUIC` /
  `T2S_NO_V6_GUARD` 桩；桩对 `-C` 探测统一按已接受的 `-A` 行回答，
  才能区分「规则已装」与「退出 0 但规则不存在」。`redirquicfail` 断言
  拒绝启动且 DNS DNAT 仍在；`tproxy6guardfail` 断言拒绝启动且 IPv4 MARK
  仍在、IPv6 guard 未挂。
- README 的 REDIRECT/TPROXY 段落补充 guard 安装或校验失败时的 fail-close。

验证（2026-12-14）：

- 15 项 host 回归全部通过；root.68 helper 在 `redirquicfail` 与
  `tproxy6guardfail` 两条新断言上都失败（`missing stderr: ...`），确认
  判据不是同义反复。
- CI run `49319980945`（head `0bf1221`）全绿：check job 15:18:49 →
  15:18:51 UTC；build job 15:18:54 → 15:26:49（7m55s）。
- 发布产物用 `scripts/verify-apk.sh` 复检：versionName `1.20.4-root.69`，
  versionCode `2026120970`，native-code 仅 `arm64-v8a`，v2 签名，
  zipalign `-P 16 4` 通过，14 个库满足 16 KB ELF 对齐；APK 内
  `libbettbox-root-tunfd.so` 的 sha256 为
  `07f09b4c80edae7103b19e24f18afbf1ada2b34e8ae4fb0a0ea45c8e95d4d714`，
  与 root.68 的 `3962d54d…53c4` 不同，确认打包的是新 helper。
- full: `Bettbox-1.20.4-root.69-arm64-v8a.apk`，49076570 字节，sha256
  `ce9db13f03c7e46199adab4fe1714bd0301759a1b207c706b3cbd8be5aa68924`。
- slim（安装用）: `Bettbox-1.20.4-root.69-arm64-v8a-slim.apk`，
  49129217 字节，sha256
  `d159b0ae4972fbdb9ee2c4dcd053bbb32675ab14e0f3a958bf500045dae20766`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过。
- bot5 于 2026-12-14 15:27:51 / 15:28:01 UTC 分别发送 full 与 slim
  （两个独立文件，不能合并成相册）。

## root.68 — DNS DNAT 以内核校验为准，静默丢规则时保持 fail-close（2026-12-14）

`install_dns_chain()` 与 REDIRECT/热点 nat 链的 `:53` DNAT 都只看 iptables
退出码，但同一文件在 TCP/QUIC 规则上已经写明：部分 iptables 会返回成功而
规则并不存在。DNAT 静默缺失时，`dns_installed` / `g_redir_dns_installed`
仍为 true：

- 纯 REDIRECT 会跳过 root.67 的 UDP/53 `REJECT`，捕获应用的明文 DNS 直连；
- TPROXY/hybrid 会把 `:53 RETURN` 出捕获链，IPv4/IPv6 DNS 直连；
- 热点在 mangle 里先 `RETURN` :53，再安装 nat DNAT；DNAT 静默缺失时客户端
  DNS 直连。

实现：

- `helper/root-tun.c`：DNS DNAT 批量写入后，对第一个捕获区间的 UDP/TCP
  规则做内核 `-C` 校验（批量是事务性的，首条不存在即整批不可信）。校验
  失败时 `install_dns_chain()` 返回 false，REDIRECT 链的 `dns_installed`
  置 false：
  - 纯 REDIRECT 因此安装 root.67 的 UDP/53 `REJECT`；拒绝规则仍无法确认
    时启动失败，由 supervisor 回退 TUN2SOCKS；
  - 纯 TPROXY/hybrid 不再 `RETURN` :53，查询留在 MARK 捕获路径里由 hev
    当普通 UDP 代理；
  - 热点 `install_tether_dns_guard()` 返回 false，`cmd_tether()` 拒绝启动
    热点后端，而不是带着明文 DNS 继续。
- `helper/tests/access-rules-test.c` + `scripts/test-root-access.sh`：新增
  `T2S_SILENT_DNAT` 桩，模拟 iptables 对 `-A ... -j DNAT` 返回 0 但不落
  规则。`redirsilentnat` 断言 QUIC 链出现 UDP/53 `REJECT`；
  `tproxysilentnat` 断言两族都不再 `RETURN` :53 且 MARK 仍在；
  `tethersilentnat` 断言热点 DNS DNAT 校验失败。root.67 的 helper 在
  `redirsilentnat` 上失败
  （`missing: iptables ... BETTBOX_QUIC -p udp --dport 53 ... -j REJECT`）。
- `scripts/test-root-dns6.sh` 的 `-C` 桩改为按已接受的 `-A` 行回答 DNS
  DNAT 探测，保证 `tun` 模式的返回值判据仍有效。
- README 的 REDIRECT/TPROXY/hybrid/热点段落改为“内核 `-C` 校验通过才
  `RETURN`”。

验证（2026-12-14）：

- `test-rule-batching`、`test-root-dns6`、`test-root-ipv6-failclose`、
  `test-root-access`、`test-root-uid`、`test-tun2socks-dns`、
  `test-tun2socks-batch`、`test-root-capture-policy`、`test-tether-clients`、
  `test-hev-tproxy`、`test-hev-tunnel`、`test-hev-tproxy-shape`、
  `test-stale-listener`、`test-tether-sysctl`、`test-ndk-match` 全部通过。
- CI run `49315222187`（head `7863491`）全绿：check job 14:56:53 →
  14:56:57 UTC；build job 14:56:59 → 15:05:43（8m44s），其中 Build 步骤
  14:59:29 → 15:04:21（4m52s），发布步骤随后完成。
- 发布产物用 `scripts/verify-apk.sh` 复检：versionName
  `1.20.4-root.68`，versionCode `2026120969`，native-code 仅
  `arm64-v8a`，v2 签名，zipalign `-P 16 4` 通过，14 个库满足
  16 KB ELF 对齐；APK 内 `libbettbox-root-tunfd.so` 的 sha256 为
  `3962d54db296924389bbd6eceb70158bd183d332a51c58bdd0bc2f57f56b53c4`，
  与 root.67 的 `5022a6b7…a0a1` 不同，确认打包的是新 helper。
- full: `Bettbox-1.20.4-root.68-arm64-v8a.apk`，49076414 字节，
  sha256 `10907f386cd13051ba1d6a4859b662c15a1eddeb8f6953b0d6f40dec83d21b3b`。
- slim（安装用）: `Bettbox-1.20.4-root.68-arm64-v8a-slim.apk`，
  49129217 字节，sha256
  `d606fc135003ba5ee1ba90b28f7fc0730123cc483c7fa1d89840063540ded422`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过。
- bot5 于 2026-12-14 15:07:16 / 15:07:20 UTC 分别发送 full 与 slim
  （两个独立文件，不能合并成相册）。

## root.67 — REDIRECT 缺 DNS DNAT 时拒绝 UDP/53；过滤模式高亮圆角（2026-12-14）

`cmd_redir()` 以 `quic_guard=true` 调用 `install_redir_rules()`，但纯
REDIRECT 没有 UDP 代理。核心 DNS 监听未就绪（`waitForDnsListen()` 超时、
传入空串）或按 UID 的 `:53` DNAT 安装失败时，`dns_installed` 为 false，
函数却仍可能返回成功：选中应用的 IPv4 UDP DNS 直接走物理网络，与
root.65/root.66 修掉的 TPROXY 泄漏同类。IPv6 侧早已由
`install_redir_ipv6_guard()` 的 UDP/53 `REJECT` 挡住，IPv4 没有对应规则。

实现：

- `helper/root-tun.c`：纯 REDIRECT、捕获区间非空但 `:53` DNAT 未装好时，
  在现有 `BETTBOX_QUIC` filter 链按区间追加
  `-p udp --dport 53 -m owner --uid-owner <range> -j REJECT`。解析器回落到
  经 REDIRECT 监听代理的 TCP DNS；`127/8`、root 和 App 自身的 RETURN
  仍在前面。拒绝规则或其所属链无法通过内核 `-C` 校验时令启动失败，
  `VpnPlugin` 的 supervisor 会回退 TUN2SOCKS，避免带着明文 DNS 泄漏继续
  运行。
- `helper/tests/access-rules-test.c` + `scripts/test-root-access.sh`：新增
  `redirnodns` 模式（空 DNS 串、`quic_guard=true`），断言两个捕获区间的
  UDP/53 `REJECT` 与 UDP/443 `REJECT` 都在、nat `:53` DNAT 不在。root.66
  的 helper 对同一断言失败，证明回归覆盖旧行为。
- `patches/0066-root-tether-filter-highlight.patch`：过滤模式选择框的
  `ListItem` 补上与外部边框一致的 16px `RoundedRectangleBorder`。
  `ListTile` 用它设置 `InkWell.customBorder` 和 `Ink` 的 shape，点击高亮
  不再在圆角按钮内显示为方块。
- README 的 REDIRECT 段落与已知限制补充 DNS 降级行为；VERSIONS 补
  0066 索引并把下一个新补丁编号更新为 0067。

验证（2026-12-14）：

- `test-root-access.sh`、`test-root-dns6.sh`、`test-root-ipv6-failclose.sh`、
  `test-rule-batching.sh`、`test-root-uid.sh`、`test-tun2socks-dns.sh`、
  `test-tun2socks-batch.sh`、`test-root-capture-policy.sh`、
  `test-tether-clients.sh`、`test-hev-tproxy.sh`、`test-hev-tunnel.sh`、
  `test-hev-tproxy-shape.sh`、`test-stale-listener.sh`、
  `test-tether-sysctl.sh`、`test-ndk-match.sh` 全部通过。把 helper 临时
  换回 root.66 后 `redirnodns` 断言失败
  （`missing: iptables ... BETTBOX_QUIC -p udp --dport 53 ... -j REJECT`）。
- 49 个补丁已在干净 `5ddc7f0` 树上用 `git am --3way` 顺序验证通过。
- CI run `49309834045`（head `749979d`）全绿：build job 14:31:21 →
  14:39:16 UTC（7m55s），其中 Build 步骤 14:34:05 → 14:38:07（4m02s）；
  发布步骤 14:38:48 完成。
- 发布产物用 `scripts/verify-apk.sh` 复检：versionName
  `1.20.4-root.67`，versionCode `2026120968`，native-code 仅
  `arm64-v8a`，v2 签名，zipalign `-P 16 4` 通过，14 个库满足
  16 KB ELF 对齐；APK 内 `libbettbox-root-tunfd.so` 的 sha256 为
  `5022a6b716676630fb46d6a4f0f4ed692c78c970da760a1b352b403b072a70a1`，
  与 root.66 的 `0f989136…17c4` 不同，确认打包的是新 helper。
- full: `Bettbox-1.20.4-root.67-arm64-v8a.apk`，49075422 字节，
  sha256 `5888b7cd9372a75730242de1d169b32e2fa5d2b3248a9117e757d65030218820`。
- slim（安装用）: `Bettbox-1.20.4-root.67-arm64-v8a-slim.apk`，
  49129217 字节，sha256
  `ee90735788a48f08150fd1fdc230f720925dc237e6a5a8634914348e4493e040`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过。
- bot5 于 2026-12-14 14:40:38 / 14:40:41 UTC 分别发送 full 与 slim
  （两个独立文件，不能合并成相册）。

## root.66 — REDIRECT DNS DNAT 缺失时把 IPv4 DNS 留在 TPROXY 内（2026-12-14）

`install_redir_rules()` 在核心 DNS 监听不可用时只记录
`DNS listen address unusable, DNS is not redirected` 就继续启动——它必须
先把 TCP REDIRECT 装好。随后 `install_tproxy_rules()` 仍然无条件向 IPv4
mangle 链追加 `-p udp/tcp --dport 53 -j RETURN`（位于按 UID 的 MARK
规则之前），默认 REDIRECT 链已经做过 :53 DNAT。两者叠加的结果是：核心
DNS 监听尚未就绪（`waitForDnsListen()` 超时、传入空串）或 DNAT 规则安装
失败时，选中应用的 IPv4 DNS 查询既不进 TPROXY、也没有 DNAT，直接走物理
网络——没有 fake-IP，查询内容对运营商可见。root.65 已为 IPv6 加了同样的
闸门，IPv4 仍会泄漏。

实现：

- `helper/root-tun.c`：`install_redir_rules()` 记录本次是否真的装好了
  按 UID 的 :53 DNAT（监听可用、捕获区间非空、规则/批量写入成功），
  失败时置 false；`install_backend_dns()` 新增 `dns4_hijack` 出参：
  hybrid/TPROXY 读取 REDIRECT 链的结果，纯 TPROXY 还会检查
  `BETTBOX_DNS`，两条链任一可用即视为已劫持。
- `install_tproxy_rules()` 只有 `dns4_hijack` 为真时才追加 v4 的
  UDP/TCP :53 `RETURN`。否则 :53 保持被 MARK，由 hev 当普通 UDP 代理
  解析；TCP :53 仍由 REDIRECT 链接管。日志新增
  `IPv4 DNS DNAT unavailable; UDP/53 stays in TPROXY`，规则日志的
  `dns=` 也会区分 `v4tproxy` / `v6tproxy`。
- `helper/tests/access-rules-test.c` + `scripts/test-root-access.sh`：
  新增 `nodns` 模式（DNS 监听传空串），断言 v4/v6 的 :53 `RETURN`
  都不存在、两个族的按 UID MARK 仍在、REDIRECT/TUN 链没有 DNS DNAT。
  root.65 的 helper 对同一断言失败（回归证明）。
- README 的 TPROXY/hybrid 段落补充 IPv4 的降级行为。

验证（2026-12-14）：

- `bash scripts/test-root-access.sh`、`bash scripts/test-root-dns6.sh`、
  `bash scripts/test-root-ipv6-failclose.sh` 等全部主机回归通过；把 helper
  临时换回 root.65 后 `test-root-access.sh` 的 `nodns` 断言失败
  （`unexpected fragment: iptables -w 2 -t mangle -A BETTBOX_TPROXY
  -p udp --dport 53 -j RETURN`）。
- CI run `49295488873`（head `20d1c8a`）全绿：build 用时 8m22s
  （13:19:00 → 13:27:22 UTC），主机回归、Build、slim、TUN2SOCKS 回归与
  发布全部成功。
- 发布产物用 `scripts/verify-apk.sh` 复检：versionName
  `1.20.4-root.66`，versionCode `2026120967`，native-code 仅
  `arm64-v8a`，v2 签名，zipalign `-P 16 4` 通过，14 个库满足
  16 KB ELF 对齐；APK 内 `libbettbox-root-tunfd.so` 的 sha256 为
  `0f989136…17c4`，与 root.65 的 `a20058d4…13f9` 不同，确认打包的是
  新 helper。
- full: `Bettbox-1.20.4-root.66-arm64-v8a.apk`，49075186 字节，
  sha256 `04013ea3d441a3fdd4611d973ff948d668e6625b23728b1283cde1e0e2754291`。
- slim（安装用）: `Bettbox-1.20.4-root.66-arm64-v8a-slim.apk`，
  49129217 字节，sha256 `88dee7ec…e3340`；v2+v3 签名，
  `zipalign -c -P 16 4` 通过，体积低于 50 MiB 上限。
- bot5 于 2026-12-14 13:28 UTC 分别发送 full 与 slim（两个独立文件，不能合并
  成相册）。

## root.65 — 没有 ip6tables nat 时把 IPv6 DNS 留在 TPROXY 内（2026-12-14）

`install_tproxy_rules()` 先在 v6 mangle 链里无条件追加
`-p udp --dport 53 -j RETURN`（在按 UID 的 MARK 规则之前），随后才调用
`install_backend_dns()` 安装 nat OUTPUT 的 :53 DNAT，并且只把返回值用于
日志里的 `dns=on/off`。Android 内核经常没有 ip6tables nat 表（
`RootCapturePolicy` 的注释也把它当作常见情况），此时 DNAT 链安装失败，
但 mangle 链仍然把 DNS 放行回物理网络：选中的应用在 TPROXY/hybrid 下
用 IPv6 直接解析，既没有 fake-IP，查询也完全绕过代理泄漏。TUN、
TUN2SOCKS 与 BPF2SOCKS 的 DNS 仍进入各自的捕获路径，因此只有
TPROXY/hybrid 受影响。

实现：

- `helper/root-tun.c`：新增 `install_dns6_chain()`，把 IPv6 中继地址的
  选择、`dns_destination()` 归一化和“链是否真的装好”收在一起；安装失败
  时 flush 整个 v6 nat 链，保证结果 all-or-nothing，不会出现部分区间走
  中继、部分区间走 TPROXY。
- `install_backend_dns()` 通过 `dns6_hijack` 出参报告 DNAT 是否生效；
  `install_tproxy_rules()` 在构建 v6 mangle 链之前先装 nat 链，只有
  `dns6_hijack` 为真时才追加 UDP/TCP :53 的 `RETURN`。否则 :53 保持
  被 MARK，由 hev 当普通 UDP 流代理解析；IPv6 TCP guard 仍然拒绝
  捕获 UID 的 TCP，因此 TCP :53 也不会直连。日志新增
  `IPv6 DNS DNAT unavailable; UDP/53 stays in TPROXY`，规则日志的
  `dns=` 在 hybrid 下变为 `redirect+v6tproxy`。
- `helper/tests/access-rules-test.c` + `scripts/test-root-access.sh`：
  新增 `nonat` 模式。stub `ip6tables` 对 `-t nat`（以及对应
  `ip6tables-restore`）返回失败，断言 v6 mangle 链里没有 :53 的
  `RETURN`、按 UID 的 MARK 仍然存在、v4 的 DNS `RETURN` 与 REDIRECT
  链 DNAT 不受影响。旧 helper 对同一测试失败（回归证明）。
- README 的 TPROXY/hybrid 段落补充该降级行为。

验证（2026-12-14）：

- `bash scripts/test-root-access.sh`、`bash scripts/test-root-dns6.sh`、
  `bash scripts/test-root-ipv6-failclose.sh` 均通过；把 helper 临时换回
  root.64 版本后 `test-root-access.sh` 的 `nonat` 断言失败。
- CI run `49292002400`（head `deedb37`）全绿：build 用时 6m44s（13:00:35 → 13:07:19 UTC），
  主机回归、Build、slim、TUN2SOCKS 回归与发布全部成功。
- 发布产物用 `scripts/verify-apk.sh` 复检：versionName
  `1.20.4-root.65`，versionCode `2026120966`，native-code 仅
  `arm64-v8a`，v2 签名，zipalign `-P 16 4` 通过，14 个库满足
  16 KB ELF 对齐；APK 内 `libbettbox-root-tunfd.so` 的 sha256 为
  `a20058d4895b2bab271595542e63f1ed2d315f4c6daa3fb93709ed99233913f9`，与 root.64 的 `b2e6eeb6…3e46` 不同，确认打包的是
  新 helper。
- full: `Bettbox-1.20.4-root.65-arm64-v8a.apk`，49075174 字节，
  sha256 `95148be1ba4dae57f25b33447c335bf2a5759458125f98c91a207a232f526612`。
- slim（安装用）: `Bettbox-1.20.4-root.65-arm64-v8a-slim.apk`，
  49129217 字节，sha256 `20dd6743046cb47f720da3780a6feae9751706adb88d4ec53d0d6b09d313dbe1`；v2+v3 签名，
  `zipalign -c -P 16 4` 通过，体积低于 50 MiB 上限。
- bot5 于 2026-12-14 13:07 UTC 分别发送 full 与 slim（两个独立文件，不能合并
  成相册）。

## root.64 — TUN 的 IPv6 捕获失败时改为黑洞（2026-12-14）

`install_routes()`（TUN helper）和 `tun2socks.sh` 的 `do_up` 都把 IPv6
默认路由与捕获规则串成 `route replace default && install rules`：只要
`ip -6 route replace` 失败（接口刚重建、netlink 瞬时错误等），捕获规则
就完全不被安装，选中的应用 UID 直接落回 netd 的物理 IPv6 默认路由，
流量绕过隧道泄漏；helper 只记一行 "IPv6 routing not installed"。

实现：

- `helper/root-tun.c`：先尝试 IPv6 默认路由，无论成功与否都调用
  `install_capture_rules(6)`；路由失败时向表 100 写入
  `unreachable default`，捕获到的 IPv6 被丢弃而不是泄漏。
- `0065`（`tun2socks.sh`）：`do_up` 同样拆开 `route && rules`，路由失败时
  `ip -6 route replace unreachable default table 100` 后再装规则；
  成功/黑洞分别记录日志。
- `helper/tests/ipv6-failclose-test.c` +
  `scripts/test-root-ipv6-failclose.sh`：用 stub `ip` 分别模拟
  `-6 route replace default` 失败与成功，断言规则仍然安装、失败时表 100
  有 unreachable default 且日志为 "IPv6 black-holed"、成功时没有
  unreachable。
- `.github/workflows/build.yml` 把该回归放到 `scripts/build.sh` 之后
  （脚本半程需要打过补丁的 `work/Bettbox-*` 树），与其它 TUN2SOCKS
  回归同组；README 补充 fail-closed 说明。

验证（2026-12-14）：

- `bash scripts/test-root-ipv6-failclose.sh` 通过；旧 helper/旧脚本对同一
  测试均失败（回归证明）。
- 主机回归 15 个脚本全绿（`test-notification.sh` 需要 APK，本地跳过）。
- 公开仓库 CI run `49281768490`（head `2ef95ea`）全绿：build 用时 7m32s，
  主机回归、Build、slim、TUN2SOCKS 回归与发布全部成功；首个 run
  `49280965718` 因主机回归早于 `build.sh` 找不到 `work/` 树失败，已由
  `2ef95ea` 调整步骤顺序。
- 发布产物用 `scripts/verify-apk.sh` 复检：versionName
  `1.20.4-root.64`，versionCode `2026120965`，native-code 仅
  `arm64-v8a`，v2 签名（cert `857b5056…1278b9`），zipalign `-P 16 4`
  通过，14 个库均满足 16 KB ELF 对齐；APK 内
  `libbettbox-root-tunfd.so` 的 sha256 为 `b2e6eeb6…3e46`，与 root.63 的
  `b3dc5459…d69b` 不同，确认打包的是新 helper。
- full: `Bettbox-1.20.4-root.64-arm64-v8a.apk`，49075054 字节，sha256
  `d9c279e97be6bc5dbf58b1b7f6339299825b1daf07d7f0a81ee8f854a335c5c8`。
- slim（安装用）: `Bettbox-1.20.4-root.64-arm64-v8a-slim.apk`，49125121
  字节，sha256
  `ac0e09bd16c81ab9ceff0ab237d6941499e181c70bc93d9d89cbe86719ff2481`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过，体积低于 50 MiB 上限。
- bot5 于 2026-12-14 12:16 UTC 分别发送 full 与 slim（两个独立文件，
  不能合并成相册）。

## root.63 — 恢复 TUN(ROOT) 的 fake-IP DNS 劫持（2026-12-14）

root.42 为修正 TPROXY/REDIRECT 的 DNS 家族归一化，把
`dns_destination()` 改成严格的 `host:port` 解析：没有冒号直接返回 false。
TUN(ROOT) 传给 helper 的却是核心配置里的裸 fake DNS 地址
（`198.51.100.2` 与 `fdfe:dcba:9876::2`，见 `core/state` 的
`DefaultDnsAddress`/`DefaultDnsAddress6` 与 `RootPlugin.startTun`），
不带端口。IPv4 因无冒号被拒；IPv6 把最后一个 `:2` 当成端口，剩下的
`fdfe:dcba:9876:` 无法通过 `inet_pton`。`install_dns_chain()` 因此从未
真正安装 nat OUTPUT 的 :53 DNAT——TUN 模式自 root.42 起 DNS 查询按普通
UDP 走代理或被直连，fake-IP 与 IPv6 DNS 劫持完全失效。

实现：

- `helper/root-tun.c`：`dns_destination()` 先按链的地址族把整串当作裸
  地址（或 `[addr]`）解析，缺省端口取 53；不是裸地址才退回 `host:port`。
  保留 `0.0.0.0`/`::` → 本族回环、跨族拒绝与端口范围校验；
  `127.0.0.1:15353`、`[::1]:15353`、`[::]:15353` 行为不变。
- `helper/tests/dns6-rules-test.c`：新增 `dest` 模式，断言裸 IPv4/IPv6、
  方括号裸地址、通配归一化、跨族与非法端口拒绝；新增 `tun` 模式，用
  `RootPlugin.kt` 的原样参数驱动 `install_dns_chain(4/6)`。
- `scripts/test-root-dns6.sh`：断言 TUN 模式真实安装
  `--to-destination 198.51.100.2:53` 与 `[fdfe:dcba:9876::2]:53` 的
  UDP/TCP DNAT，并运行 `dest` 表。
- `README.md`：补充 TUN 的 DNS 劫持目标与裸地址默认端口。

验证（2026-12-14）：

- `bash scripts/test-root-dns6.sh` 通过；`dest` 表另以
  AddressSanitizer/UBSan 运行通过。
- 主机回归 14 个脚本全绿（`test-notification.sh` 需要 APK，本地跳过）。
- 公开仓库 CI run `49276421376`（head `89e094d`）全绿：build 用时 8m26s，
  主机回归、Build、slim、发布全部成功。
- 发布产物用 `scripts/verify-apk.sh` 复检：versionName
  `1.20.4-root.63`，versionCode `2026120964`，native-code 仅
  `arm64-v8a`，v2 签名（cert `857b5056…1278b9`），zipalign `-P 16 4`
  通过，14 个库均满足 16 KB ELF 对齐；APK 内
  `libbettbox-root-tunfd.so` 的 sha256 与 root.62 不同，确认打包的是
  新 helper。
- full: `Bettbox-1.20.4-root.63-arm64-v8a.apk`，49074938 字节，
  sha256 `1a6c14121bfda82a4e62f8ae64f214c6cefcc427dc40e32c2a4f5bcbda0e3bb4`。
- slim（安装用）: `Bettbox-1.20.4-root.63-arm64-v8a-slim.apk`，49125121
  字节，sha256
  `406ca1c5b8f65a85c50cae51c051b019373cd9ddfb279d05abfa81800be21de3`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过，体积低于 50 MiB 上限。
- bot5 于 2026-12-14 11:42 UTC 分别发送 full 与 slim（两个独立文件，
  不能合并成相册）。

## root.62 — 热点接口重建后重新劫持 DNS（2026-12-14）

`0035` 的热点/USB/蓝牙捕获把客户端的 IPv4 DNS 在 nat PREROUTING DNAT 到
核心的 `127.0.0.1` 监听，并靠每网卡的 `route_localnet` 让内核接受这个回环
目的地址。helper 每 5 秒扫描一次 `ap+`/`rndis+` 等接口，但只在第一次看到
某个名字时打开 sysctl，之后按名字跳过。

`route_localnet` 属于 netdev：热点/USB/蓝牙关闭时网卡被删除，配置随之
消失；再打开时 Android 复用同名网卡（`ap0`、`rndis0`…），内核项回到默认
0，而 helper 仍记得这个名字。结果 VPN 运行期间关开一次热点，所有客户端
的 DNS 查询都被 DNAT 到 127.0.0.1 后当作 martian 丢弃，直到重启 VPN。

实现：

- `helper/root-tun.c`：每次扫描读取
  `/proc/sys/net/ipv4/conf/<iface>/route_localnet` 的当前值，只有不是 1
  时才写入并记录日志；移除按名字记忆的 `g_tether_sysctl_*` 列表。清理
  路径继续扫描当前热口并写回 0。
- 新增 `scripts/test-tether-sysctl.sh` 与
  `helper/tests/tether-sysctl-test.c`：include 真 helper 源码，把
  `/proc/net/dev` 与 sysctl 根目录指向临时树，覆盖首次打开、重复扫描、
  同名网卡重建、不可解析值、网卡消失竞态与清理六个场景；CI 首段主机回归
  增加该步。
- README 热点小节说明网卡重建后会自动重新打开，无需重启 VPN。

验证（2026-12-14）：

- 十四个主机回归全部通过：`test-hev-tproxy`、`test-hev-tunnel`、
  `test-hev-tproxy-shape`、`test-root-dns6`、`test-rule-batching`、
  `test-stale-listener`、`test-tether-sysctl`、`test-root-uid`、
  `test-tun2socks-dns`、`test-tun2socks-batch`、`test-root-access`、
  `test-root-capture-policy`、`test-tether-clients`、`test-ndk-match`。
- 公开仓库 CI run `49268831332`（head `32338b4`）全绿：build 用时 6m57s，
  新增 Tether sysctl 回归与原有主机回归、Build、slim、发布全部成功。
- 发布产物用 `scripts/verify-apk.sh` 与 `scripts/check-apk-align.sh` 复检：
  versionName `1.20.4-root.62`，versionCode `2026120963`，native-code 仅
  `arm64-v8a`，v2 签名（cert `857b5056…1278b9`），zipalign `-P 16 4`
  通过，14 个库均满足 16 KB ELF 对齐。
- full: `Bettbox-1.20.4-root.62-arm64-v8a.apk`，49074814 字节，
  sha256 `6051328c63911073901f776d7f3b59cf6b5ab6730858390754dbc84cf431185b`。
- slim（安装用）: `Bettbox-1.20.4-root.62-arm64-v8a-slim.apk`，49125121
  字节，sha256
  `c35917fc856a7500dc4d9cdd637d09f9b470623d515f8dfaecc46918a01de0ae`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过，体积低于 50 MiB 上限。
- bot5 于 2026-12-14 10:56 UTC 分别发送 full 与 slim（两个独立文件，
  不能合并成相册）。

## root.61 — TPROXY 重建后保留按应用归属（2026-12-14）

`0042` 让 TPROXY 的 IPv4 TCP 走核心 REDIRECT 监听器，因此核心仍能看到原始
客户端五元组，`RootUidResolver` 可以从 `/proc/net` 反查 UID。`VpnPlugin`
首次启动时确实为 TPROXY 启动了 resolver，但另外两处没有跟上：

- 访问控制热生效、运行中后端切换、看门狗恢复都会走 `applyRootCapture`。
  它在重建捕获后只对 TUN/REDIRECT/hybrid 重启 resolver，TPROXY 被跳过，
  TCP 连接从此没有按应用归属，直到用户重启代理。
- `resolverProcess` 的 `rootCapture` 判断仍把 TPROXY 当作仅令牌后端，
  即使 resolver 正在运行也不会查询 `/proc/net`；TPROXY TCP 因此一直只能
  拿到空包名。

实现（`0064`）：

- 新增纯策略 `RootCapturePolicy.needsUidResolver`，统一判定 TUN、
  REDIRECT、hybrid、TPROXY 需要 resolver；TUN2SOCKS/BPF2SOCKS 继续走
  helper 的 `uid:<n>:<token>` 用户名。
- 首次启动（`performStartCore`）、`applyRootCapture` 重建和
  `resolverProcess` 回调三处都改用同一策略。
- 回调里显式 UID 提示优先于 `/proc/net` 查询：TPROXY UDP 仍用令牌，
  TPROXY TCP 才走 resolver，两种 flow 在同一后端下都能正确归属。
- 更新 `RootUidResolver` 文档注释，说明 TPROXY 只对 TCP 半边生效。

验证（2026-12-14）：

- 补丁栈 47/47 在干净 `v1.20.4` 树（`5ddc7f0`）上 `git am --3way` 通过，
  无冲突、无空提交。
- `RootCapturePolicyTest` 69 项通过（新增 8 项：4 个需要 resolver 的后端
  与 4 个不需要的取值）；`test-root-capture-policy` 新增接线断言：启动、
  重建、回调三处都使用统一策略，且令牌 UID 优先于 `/proc` 查询。
- 十三个主机回归全部通过：`test-hev-tproxy`、`test-hev-tunnel`、
  `test-hev-tproxy-shape`、`test-root-dns6`、`test-rule-batching`、
  `test-stale-listener`、`test-root-uid`、`test-tun2socks-dns`、
  `test-tun2socks-batch`、`test-root-access`、`test-root-capture-policy`、
  `test-tether-clients`、`test-ndk-match`。
- 公开仓库 CI run `49257097569`（head `3c41d51`）全绿：build 8m28s，
  六步 UID/token 回归、Build、slim、七步主机回归与发布全部成功。
- 发布产物用 `scripts/verify-apk.sh` 与 `scripts/check-apk-align.sh` 复检：
  versionName `1.20.4-root.61`，versionCode `2026120962`，native-code 仅
  `arm64-v8a`，v2 签名（cert `857b5056…1278b9`），zipalign `-P 16 4`
  通过，14 个库均满足 16 KB ELF 对齐。
- full: `Bettbox-1.20.4-root.61-arm64-v8a.apk`，49073174 字节，
  sha256 `e4de88033fa2c68c866bff2470afcdfe7a35c0cf68ccd32d028588874dc16b82`。
- slim（安装用）: `Bettbox-1.20.4-root.61-arm64-v8a-slim.apk`，49125121
  字节，sha256
  `952004d3cd47f52d2e46d8d50ff1a2002e5f81272d26692faebef904e5b62126`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过，体积低于 50 MiB 上限。
- bot5 于 2026-12-14 09:52 UTC 分别发送 full 与 slim（两个独立文件，
  不能合并成相册）。

## root.60 — 热点客户端失联可自恢复（2026-12-14）

`0035` 的热点/USB/蓝牙捕获 helper 是独立进程。它退出时本机捕获和 UI 都
仍然正常，但所有经过热点的客户端会被黑洞，没有任何提示；`0047` 的看门狗
只检查本机 helper（`isCaptureAlive`），看不到 tether helper。

实现（`0063`）：

- 新增纯策略 `RootCapturePolicy.tetherNeedsRecovery`：只有 ROOT 模式、
  用户开启热点捕获、本机捕获存活、tether helper 已退出，且距上次尝试
  ≥ 60 秒时才重启；本机捕获死亡仍走原有恢复流程，恢复时会一并重建
  tether helper。
- `RootPlugin.isTetherEnabled` / `isTetherAlive` / `restartTether`：
  `restartTether` 在 lifecycle 锁内复核运行状态、偏好与 helper 存活，
  避免与停止、后端切换或另一次恢复竞争。
- 看门狗每 5 秒轮询，重启前先记录尝试时间并 `appWarn`；helper 起不来时
  按冷却节流，不会每个 tick 都重启。首次检查不受冷却影响（`0` 表示
  尚未尝试）。
- 新增 7 项纯策略单测（61 项总计）和 3 条接线断言；CI 增加
  `test-tether-clients` 与 `test-ndk-match` 两步，这两个回归之前只在
  本地跑。

验证（2026-12-14）：

- 补丁栈 46/46 在干净 `v1.20.4` 树（`5ddc7f0`）上 `git am --3way` 通过，
  无冲突、无空提交。
- `RootCapturePolicyTest` 61 项通过；`test-tether-clients` 通过；
  `test-ndk-match` 21 项通过。
- 公开仓库 CI run `49249418676`（head `dc2cb58`）全绿：build 8m15s，
  新增的 Tether client parser、NDK match guard 两步与原有主机回归、
  Build、slim、发布全部成功。
- 发布产物用 `scripts/verify-apk.sh` 与 `scripts/check-apk-align.sh` 复检：
  versionName `1.20.4-root.60`，versionCode `2026120961`，native-code 仅
  `arm64-v8a`，v2 签名（cert `857b5056…1278b9`），zipalign `-P 16 4`
  通过，14 个库均满足 16 KB ELF 对齐。
- full: `Bettbox-1.20.4-root.60-arm64-v8a.apk`，49073218 字节，
  sha256 `01f88330bb2d94499f74795112d4109b0f4a21d7ef431e5ac02ad275907776cc`。
- slim（安装用）: `Bettbox-1.20.4-root.60-arm64-v8a-slim.apk`，49125121
  字节，sha256
  `dce5824c59367cf206eaf18d1f763a76a327eba99979093a26d0048f7802a8cd`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过，体积低于 50 MiB 上限。
- bot5 于 2026-12-14 09:07 UTC 分别发送 full 与 slim（两个独立文件，
  不能合并成相册）。

## root.59 — 只保留 ROOT 捕获补丁（2026-12-14）

root.50–root.58 在 ROOT 捕获之外还带了一批未开 ROOT 也能用的功能（域名
测试全套、节点数、期望状态码、TV 出站模式、富通知、分应用清除、智能关停
修复等），以及若干上游 bug 修复。维护目标调整为：本仓库只服务 ROOT 用户，
通用功能与上游 bug 不再由这里分叉维护。

变更：

- 删除 17 个补丁：`0044`、`0046`、`0048`–`0062`。删除清单、对应的上游
  issue 与理由见 `VERSIONS.md`「已移除的通用补丁」。
- 保留 45 个补丁：六后端与热切换、按应用 UID 归属、fake-IP/DNS/QUIC、
  访问控制热生效、IPv6-only 回退、热点/USB/蓝牙捕获与 MAC 过滤、helper
  看门狗、arm64-only 与 16 KB 页对齐等。
- 上游后续修复这些 issue 时会随基线更新自然进入，不再重复实现；换基线
  时若补丁上下文冲突，以上游为准，只保留 ROOT 捕获 hunk。
- README 的补丁边界与 CI 版本号说明同步更新；release notes 标注本包不含
  通用功能补丁。

验证（2026-12-14）：

- 补丁栈 45/45 在干净 `v1.20.4` 树（`5ddc7f0`）上 `git am --3way` 通过，
  无冲突、无空提交。
- `flutter analyze --no-pub` 无问题，删补丁后没有悬空引用。
- 十三个主机回归全部通过：`test-root-access`、`test-root-dns6`、
  `test-root-capture-policy`（54 项）、`test-rule-batching`、
  `test-stale-listener`、`test-root-uid`、`test-tether-clients`、
  `test-tun2socks-batch`、`test-tun2socks-dns`、`test-hev-tunnel`、
  `test-hev-tproxy`、`test-hev-tproxy-shape`、`test-ndk-match`
  （21 项，NDK 28.2.13676358）。
- 公开仓库 CI run `49245359485`（head `dcbbdf6`）全绿：build 13m31s，
  主机回归、Build、slim、发布全部成功。首次 run 因 Maven Central
  `429 Too Many Requests` 失败，属依赖源瞬时限流，非代码问题，rerun 通过。
- 发布产物用 `scripts/verify-apk.sh` 与 `scripts/check-apk-align.sh` 复检：
  versionName `1.20.4-root.59`，versionCode `2026120960`，native-code 仅
  `arm64-v8a`，v2 签名（cert `857b5056…1278b9`），zipalign `-P 16 4`
  通过，14 个库均满足 16 KB ELF 对齐。
- full: `Bettbox-1.20.4-root.59-arm64-v8a.apk`，49072574 字节，
  sha256 `bee3d99d4bbf4414c1c7132aa48e1159552197cb4b850b570d7deca712068aca`。
- slim（安装用）: `Bettbox-1.20.4-root.59-arm64-v8a-slim.apk`，49125121
  字节，sha256
  `a51cfe60eeaea84de1935ab41441a5a4f6df6f02e225fcec97757ae428a64ec6`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过，体积低于 50 MiB 上限。
- bot5 于 2026-12-14 08:53 UTC 分别发送 full 与 slim（两个独立文件，
  不能合并成相册）。

## root.58 — 记住域名测试范围（2026-12-14）

root.57 的范围 chip 每次重新打开页面都会回到「全部节点」，只想测某个
地区组的用户每次都要重选，快速返回再进入时还容易误测整个订阅。

实现（`0062`）：

- 范围 chip 的选择写入工具箱存储（key `domainTestTarget`），重新打开
  域名测试页时恢复上次的组/节点；开始测试时也会保存一次。
- 新增 `encodeDomainTestTarget` / `decodeDomainTestTarget` 纯函数和 1 项
  单测：缺失、非 JSON、字段类型不对、未知范围或空组名都回退默认，不会
  因坏数据卡住页面。
- 存储加载期间用户已手动选过范围时不再覆盖；测试进行中也不覆盖。
- 订阅切换后失效的范围仍由 `normalizeDomainTestTarget` 在开始测试时回退
  到全部节点。

验证（2026-12-14）：

- 补丁栈 0001–0062 在干净 `v1.20.4` 树上 `git am --3way` 通过。
- `flutter analyze` 无问题。
- `flutter test test/common/domain_test_test.dart
  test/pages/batch_target_test.dart test/pages/toolbox_tv_test.dart`
  共 18 项全部通过。
- 十三个主机回归全部通过：`test-root-access`、`test-root-dns6`、
  `test-root-capture-policy`（54 项）、`test-rule-batching`、
  `test-stale-listener`、`test-root-uid`、`test-tether-clients`、
  `test-tun2socks-batch`、`test-tun2socks-dns`、`test-hev-tunnel`、
  `test-hev-tproxy`、`test-hev-tproxy-shape`、`test-ndk-match`
  （21 项，NDK 28.2.13676358）。
- `scripts/build.sh` 全量构建通过：`verify-apk` ok，versionName
  `1.20.4-root.58`，versionCode `2026120959`，native-code 仅
  `arm64-v8a`，v2 签名（cert `857b5056…1278b9`），zipalign
  `-P 16 4` 通过，14 个库均满足 16 KB ELF 对齐。
- full: `Bettbox-1.20.4-root.58-arm64-v8a.apk`，49107030 字节，
  sha256 `a61c5326fc2f05bc82572287365b55b1cd86c72db9e07d8f07e0c2e0e0cad104`。
- slim（安装用）: `Bettbox-1.20.4-root.58-arm64-v8a-slim.apk`，49157889
  字节，sha256
  `c510f521cbcb5b526a96c895b23d9df6e81b7503948043cd8425b460446c3194`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过，体积低于 50 MiB 上限。
- 本环境没有 Android 真机/模拟器，范围恢复只验证到 analyze、单元测试
  与 APK 打包层面，未做真机点按联调。
- bot5 于 2026-12-14 06:51 UTC 分别发送 full 与 slim（两个独立文件，
  不能合并成相册）。

## root.57 — 域名测试可选测试范围（2026-12-13）

域名测试默认一次跑完当前订阅的全部节点，节点多时既慢，又会对目标站点
发出几十次并发请求；用户通常只关心某个地区组或单个落地节点。

实现（`0061`）：

- 输入框下新增范围 chip，复用批量测速的「选择检测范围」弹层，可在
  全部节点 / 某个代理组 / 单个节点之间切换。
- 切换范围后清空旧结果，避免 chip 显示的范围与列表里的结果不一致；
  开始新测试仍会按新范围重新收集节点。
- 新增纯函数 `normalizeDomainTestTarget` 与 1 项单测：订阅切换或更新后
  失效的组/节点自动回退到全部节点，不会静默测 0 个节点。

验证（2026-12-13）：

- 补丁栈 0001–0061 在干净 `v1.20.4` 树上 `git am --3way` 通过。
- `flutter analyze` 无问题。
- `flutter test test/common/domain_test_test.dart
  test/pages/batch_target_test.dart test/pages/toolbox_tv_test.dart`
  共 17 项全部通过。
- 十三个主机回归全部通过：`test-root-access`、`test-root-dns6`、
  `test-root-capture-policy`（54 项）、`test-rule-batching`、
  `test-stale-listener`、`test-root-uid`、`test-tether-clients`、
  `test-tun2socks-batch`、`test-tun2socks-dns`、`test-hev-tunnel`、
  `test-hev-tproxy`、`test-hev-tproxy-shape`、`test-ndk-match`
  （21 项，NDK 28.2.13676358）。
- `scripts/build.sh` 全量构建通过：`verify-apk` ok，versionName
  `1.20.4-root.57`，versionCode `2026120958`，native-code 仅
  `arm64-v8a`，v2 签名（cert `857b5056…1278b9`），zipalign
  `-P 16 4` 通过，14 个库均满足 16 KB ELF 对齐。
- 首次构建在 `packageRelease` 阶段因 `android/local.properties` 签名键
  粘连（`storePassword=androidstorePassword=android`）报密码错误；修复
  `scripts/build.sh` 后重建通过（见上方构建说明）。
- full: `Bettbox-1.20.4-root.57-arm64-v8a.apk`，50779102 字节，
  sha256 `882b3480add3087b1a3d4e213ae9e85bcbc21f2d2a0e2943d1ef1abcc0c9626c`。
- slim（安装用）: `Bettbox-1.20.4-root.57-arm64-v8a-slim.apk`，50833153
  字节，sha256 `8b6973df504b0a16768b918dc9e7e6941cd46af944478411912ce87514327fd5`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过，体积低于 50 MiB 上限。
- 本环境没有 Android 真机/模拟器，范围 chip 只验证到 analyze、纯函数
  单测与 APK 打包层面，未做真机点按联调。
- bot5 于 2026-12-14 00:03 UTC 分别发送 full 与 slim（两个独立文件，
  不能合并成相册）。

## root.56 — 域名测试只看失败节点（2026-12-13）

大批量测试后，失败节点被埋在成功列表末尾；想核对失败项得滚动很久。

实现（`0060`）：

- 结果摘要下新增失败筛选 chip（显示失败数），点选后列表只保留不可达
  节点；再次点选恢复全部。
- 汇总与复制仍使用完整结果，筛选只影响展示。
- 新增纯函数 `filterDomainTestDelays` 与 1 项单测；开始新测试时自动关闭
  筛选，失败数为 0 时隐藏 chip，避免出现空列表。

验证（2026-12-13）：

- 补丁栈 0001–0060 在干净 `v1.20.4` 树上 `git am --3way` 通过。
- `flutter analyze` 无问题。
- `flutter test test/common/domain_test_test.dart
  test/pages/batch_target_test.dart test/pages/toolbox_tv_test.dart`
  共 16 项全部通过。
- 十三个主机回归全部通过：`test-root-access`、`test-root-dns6`、
  `test-root-capture-policy`（54 项）、`test-rule-batching`、
  `test-stale-listener`、`test-root-uid`、`test-tether-clients`、
  `test-tun2socks-batch`、`test-tun2socks-dns`、`test-hev-tunnel`、
  `test-hev-tproxy`、`test-hev-tproxy-shape`、`test-ndk-match`
  （21 项，NDK 28.2.13676358）。
- `scripts/build.sh` 全量构建通过：`verify-apk` ok，versionName
  `1.20.4-root.56`，versionCode `2026120957`，native-code 仅
  `arm64-v8a`，v2 签名（cert `857b5056…1278b9`），zipalign
  `-P 16 4` 通过，14 个库均满足 16 KB ELF 对齐。
- full: `Bettbox-1.20.4-root.56-arm64-v8a.apk`，50779138 字节，
  sha256 `d936740e25373f119a8a511f155a097be20681b3d66e99c057ad4da62f5bcfa0`。
- slim（安装用）: `Bettbox-1.20.4-root.56-arm64-v8a-slim.apk`，50833153
  字节，sha256 `387604d2be272dbc9f0a142ab96bbfcdb110ef228be0e845530b64129e2fde71`；v2+v3 签名，`zipalign -c -P 16 4` 通过，
  体积低于 50 MiB 上限。
- 本环境没有 Android 真机/模拟器，失败筛选 chip 只验证到 Dart 单测、
  analyze 与 APK 打包层面，未做真机点按联调。
- bot5 于 2026-12-13 23:41 UTC 分别发送 full 与 slim（两个独立文件，
  不能合并成相册）。

## root.55 — 分应用代理一键清除选择（2026-12-13）

分应用代理的选择列表只能在「设置」弹层里清除，主界面没有入口；误选一批
应用后逐个取消很麻烦。

实现（`0059`）：

- 主界面搜索、智能选择旁新增清除按钮，带确认弹窗；没有选中应用时按钮
  置灰。
- 清除逻辑抽成纯函数 `clearAccessControlSelection`：只清空当前模式
  （允许/拒绝）列表，保留另一模式；同步移除被清除的手动包名，避免
  `[Manual]` 残留；设置弹层复用同一逻辑。
- 新增 3 项单测覆盖白名单、黑名单与空列表。

验证（2026-12-13）：

- 补丁栈 0001–0059 在干净 `v1.20.4` 树上 `git am --3way` 通过。
- `flutter analyze` 无问题。
- `flutter test test/common/access_control_test.dart
  test/pages/batch_target_test.dart test/pages/toolbox_tv_test.dart`
  共 12 项全部通过。
- 十三个主机回归全部通过：`test-root-access`、`test-root-dns6`、
  `test-root-capture-policy`（54 项）、`test-rule-batching`、
  `test-stale-listener`、`test-root-uid`、`test-tether-clients`、
  `test-tun2socks-batch`、`test-tun2socks-dns`、`test-hev-tunnel`、
  `test-hev-tproxy`、`test-hev-tproxy-shape`、`test-ndk-match`
  （21 项，NDK 28.2.13676358）。
- `scripts/build.sh` 全量构建通过：`verify-apk` ok，versionName
  `1.20.4-root.55`，versionCode `2026120956`，native-code 仅
  `arm64-v8a`，v2 签名（cert `857b5056…1278b9`），zipalign
  `-P 16 4` 通过，14 个库均满足 16 KB ELF 对齐。
- full: `Bettbox-1.20.4-root.55-arm64-v8a.apk`，50776894 字节，
  sha256 `a8691a34a59b0cd1ad3ed267fc082066a33b7ca1154136242eff60ffa54012e5`。
- slim（安装用）: `Bettbox-1.20.4-root.55-arm64-v8a-slim.apk`，50829057
  字节，sha256 `523b3b6e76e0de87bdde748e22b181c24af04b36eb6b877ce3cbfd11650b0142`；v2+v3 签名，`zipalign -c -P 16 4` 通过，
  体积低于 50 MiB 上限。
- 本环境没有 Android 真机/模拟器，清除按钮与确认弹窗只验证到单测、
  analyze 与 APK 打包层面，未做真机点按联调。
- bot5 于 2026-12-13 23:25 UTC 分别发送 full 与 slim（两个独立文件，
  不能合并成相册）。

## root.54 — 域名测试只重测失败节点（2026-12-13）

域名测试一次跑全部节点，几十上百个节点里往往只有几个超时；想复测失败项
只能整批重跑，浪费流量和时间。

实现（`0058`）：

- 结果页在有失败节点时显示重试按钮，只把不可达节点重新加入测试；已成功
  节点的结果保留，不会被清空。
- 流式进度改为按「已返回的不同节点数」计算，重测时从 0 开始且不会对同一
  节点重复计数。
- 新增纯函数 `domainTestFailedNames`；`mergeDomainTestDelays` 保留不在本次
  目标集合里的旧结果，重测只覆盖本次节点；整批结束后仍按延迟排序。
- 测试进行中隐藏重试按钮，避免重复提交。

验证（2026-12-13）：

- 补丁栈 0001–0058 在干净 `v1.20.4` 树上 `git am --3way` 通过。
- `flutter analyze` 无问题。
- `flutter test test/common/domain_test_test.dart
  test/pages/batch_target_test.dart test/pages/toolbox_tv_test.dart`
  共 15 项全部通过。
- 十三个主机回归全部通过：`test-root-access`、`test-root-dns6`、
  `test-root-capture-policy`（54 项）、`test-rule-batching`、
  `test-stale-listener`、`test-root-uid`、`test-tether-clients`、
  `test-tun2socks-batch`、`test-tun2socks-dns`、`test-hev-tunnel`、
  `test-hev-tproxy`、`test-hev-tproxy-shape`、`test-ndk-match`
  （21 项，NDK 28.2.13676358）。
- `scripts/build.sh` 全量构建通过：`verify-apk` ok，versionName
  `1.20.4-root.54`，versionCode `2026120955`，native-code 仅
  `arm64-v8a`，v2 签名（cert `857b5056…1278b9`），zipalign
  `-P 16 4` 通过，14 个库均满足 16 KB ELF 对齐。
- full: `Bettbox-1.20.4-root.54-arm64-v8a.apk`，50773302 字节，
  sha256 `eca89ee2f363278c569239da2d65cf1ae8b021a40e7a028429d90679d11a7820`。
- slim（安装用）: `Bettbox-1.20.4-root.54-arm64-v8a-slim.apk`，50824961
  字节，sha256 `18ef4b2909f3f90212283a80eb455dc621a6379c8ad3c97140ede11394c2ad19`；v2+v3 签名，`zipalign -c -P 16 4` 通过，
  体积低于 50 MiB 上限。
- 本环境没有 Android 真机/模拟器，失败重测只验证到 Dart 单测、analyze
  与 APK 打包层面，未做真机点按联调。
- bot5 于 2026-12-13 23:10 UTC 分别发送 full 与 slim（两个独立文件，
  不能合并成相册）。

## root.53 — 域名测试记住最近目标（2026-12-13）

域名测试上线后每次都要重新输入或粘贴目标地址；工具箱其他工具已经有统一的
历史条，但域名测试没有接入，常用域名无法复用。

实现（`0057`）：

- 域名测试接入 `ToolHistoryStore`，新增 `ToolHistoryKey.domain`。每次开始
  测试时把规范化后的 URL 写入历史（最多 10 条，自动去重）。
- 页面打开时优先用最近一次 URL 预填输入框；没有历史时仍使用设置里的
  全局测试地址。历史为空或全是空白时回退到全局地址。
- 输入框下方复用 `ToolHistoryBar`：点历史 chip 会填入并立即开始测试，
  清空按钮同步清理本地历史。测试进行中隐藏历史条，避免误触。
- 新增纯函数 `domainTestInitialUrl` 与单测，覆盖最近地址、空白地址与
  无历史三种情况。

验证（2026-12-13）：

- 补丁栈 0001–0057 在干净 `v1.20.4` 树上 `git am --3way` 通过。
- `flutter analyze` 无问题。
- `flutter test test/common/domain_test_test.dart
  test/pages/batch_target_test.dart test/pages/toolbox_tv_test.dart`
  共 15 项全部通过。
- 十三个主机回归全部通过：`test-root-access`、`test-root-dns6`、
  `test-root-capture-policy`（54 项）、`test-rule-batching`、
  `test-stale-listener`、`test-root-uid`、`test-tether-clients`、
  `test-tun2socks-batch`、`test-tun2socks-dns`、`test-hev-tunnel`、
  `test-hev-tproxy`、`test-hev-tproxy-shape`、`test-ndk-match`
  （21 项，NDK 28.2.13676358）。
- `scripts/build.sh` 全量构建通过：`verify-apk` ok，versionName
  `1.20.4-root.53`，versionCode `2026120954`，native-code 仅
  `arm64-v8a`，v2 签名（cert `857b5056…1278b9`），zipalign
  `-P 16 4` 通过，14 个库均满足 16 KB ELF 对齐。
- full: `Bettbox-1.20.4-root.53-arm64-v8a.apk`，50771670 字节，
  sha256 `9bc8801b7e6cc07d033e4cc93f96b09b6a3226da4b6af433ba8e2308aa93f75f`。
- slim（安装用）: `Bettbox-1.20.4-root.53-arm64-v8a-slim.apk`，50824961
  字节，sha256 `c1d743d13243ce4660475bc60bab3178463c809eebcccdb58efc56d45ba91473`；v2+v3 签名，`zipalign -c -P 16 4` 通过，
  体积低于 50 MiB 上限。
- 本环境没有 Android 真机/模拟器，历史条与一键重测只验证到 Dart 单测、
  analyze 与 APK 打包层面，未做真机点按联调。
- bot5 于 2026-12-13 22:56 UTC 分别发送 full 与 slim（两个独立文件，
  不能合并成相册）。

## root.52 — 域名测试实时进度与精确取消（2026-12-13）

root.51 的「停止」已经能取消原生批量测速，但还有两个缺口：原生批量只在
全部节点跑完后一次性返回结果，测试过程中页面看不到已经完成的节点；而
`cancelDelayTests` 会取消所有在跑的批量，离开域名测试页时可能顺带中断
代理页正在进行的测速。

实现（`0056`）：

- 域名测试页监听核心已有的 `Delays` 事件，只合并 URL 与节点名都属于本次
  测试的结果；每完成一个节点就更新进度条与结果列表，全部结束后再用批量
  返回的完整结果校正排序。
- `cancelDelayTests` 支持携带本次测试的完整 target 集合。Go 侧只把节点
  集合完全一致的批量标记为 stale 并取消，其他页面的单节点/分组测速不受
  影响；target 为空时保留原来的「取消全部」语义，供核心重载等场景使用。
- 取消后仍复用 `cancelDelayBatches` 的 stale 机制：不再启动新节点，迟到
  的 `pushDelay` 与最终结果不会写回延迟数据。
- 新增 Dart 纯函数 `mergeDomainTestDelays`，覆盖同 URL、同名节点、其他
  域名与其他节点三类过滤；Go 新增精确匹配与「必须整批匹配」两项单测。

验证（2026-12-13）：

- 补丁栈 0001–0056 在干净 `v1.20.4` 树上 `git am --3way` 通过。
- `go test -run 'TestCancel|TestResetDropsStale' -count=1 .` 通过。
- `flutter analyze` 无问题。
- `flutter test test/common/domain_test_test.dart
  test/pages/batch_target_test.dart test/pages/toolbox_tv_test.dart`
  共 14 项全部通过。
- 十三个主机回归全部通过：`test-root-access`、`test-root-dns6`、
  `test-root-capture-policy`（54 项）、`test-rule-batching`、
  `test-stale-listener`、`test-root-uid`、`test-tether-clients`、
  `test-tun2socks-batch`、`test-tun2socks-dns`、`test-hev-tunnel`、
  `test-hev-tproxy`、`test-hev-tproxy-shape`、`test-ndk-match`
  （21 项，NDK 28.2.13676358）。
- `scripts/build.sh` 全量构建通过：`verify-apk` ok，versionName
  `1.20.4-root.52`，versionCode `2026120953`，native-code 仅
  `arm64-v8a`，v2 签名（cert `857b5056…1278b9`），zipalign
  `-P 16 4` 通过，14 个库均满足 16 KB ELF 对齐。
- full: `Bettbox-1.20.4-root.52-arm64-v8a.apk`，50776558 字节，
  sha256 `9f2d781b1c5db65dfab13c1f8453b4780a5ca22021ebc457f79378e02555bc43`。
- slim（安装用）: `Bettbox-1.20.4-root.52-arm64-v8a-slim.apk`，50829057
  字节，sha256 `767a80a4731062877931068393fd5d28451c0b4e9213a16f8b8934a4fbe930b9`；v2+v3 签名，`zipalign -c -P 16 4` 通过，
  体积低于 50 MiB 上限。
- 本环境没有 Android 真机/模拟器，实时进度与精确取消只验证到 Go 单测、
  Dart analyze/目标测试与 APK 打包层面，未做真机点按联调。
- bot5 于 2026-12-13 22:41 UTC 分别发送 full 与 slim（两个独立文件，
  不能合并成相册）。

## root.51 — 域名测试可真正取消批量测速（2026-12-13）

root.50 的域名测试页在测试中提供「停止」按钮，但它只结束页面等待：
Dart 侧的 `cancelDelayTests()` 只取消代理页共享的单节点测速协调器，原生
批量 `asyncTestDelays` 仍会继续跑完；离开页面还会误伤其他页面的单节点
测速。核心已有批量取消逻辑（`cancelDelayBatches`），只是没有暴露给 Dart。

实现（`0055`）：

- 新增 `ActionMethod.cancelDelayTests` / Go `cancelDelayTestsMethod`：
  调用 `cancelDelayBatches()` 取消所有在跑的延迟批量，把对应 key 标为
  stale，后续 `pushDelay` 和结果回调不再污染延迟数据。
- Dart 桥新增 `ClashInterface.cancelDelayTests()` 与
  `ClashCore.cancelDelayTests()`；域名测试页的停止按钮与 `dispose` 改为
  调用该原生接口，不再调用代理页的单节点协调器，避免误取消其他页面。
- 取消后原生批量仍会返回已完成节点的部分结果；页面用 session 序号丢弃
  迟到结果，不会在停止后闪回。
- 复用已有的纯 Go 单测 `TestCanceledBatchStopsLaunchingTests` 与
  `TestResetDropsStaleBatchDelays`：取消后不再启动新测试，stale 结果被
  丢弃。

验证（2026-12-13）：

- 补丁栈 0001–0055 在干净 `v1.20.4` 树上 `git am --3way` 通过。
- `go test -run 'TestCanceledBatch|TestResetDropsStale' -count=1 .` 通过。
- `flutter analyze` 无问题。
- `flutter test test/common/domain_test_test.dart
  test/pages/batch_target_test.dart test/pages/toolbox_tv_test.dart`
  共 13 项全部通过。
- 十三个主机回归全部通过：`test-root-access`、`test-root-dns6`、
  `test-root-capture-policy`（54 项）、`test-rule-batching`、
  `test-stale-listener`、`test-root-uid`、`test-tether-clients`、
  `test-tun2socks-batch`、`test-tun2socks-dns`、`test-hev-tunnel`、
  `test-hev-tproxy`、`test-hev-tproxy-shape`、`test-ndk-match`
  （21 项，NDK 28.2.13676358）。
- `scripts/build.sh` 全量构建通过：`verify-apk` ok，versionName
  `1.20.4-root.51`，versionCode `2026120952`，native-code 仅
  `arm64-v8a`，v2 签名（cert `857b5056…1278b9`），zipalign
  `-P 16 4` 通过，14 个库均满足 16 KB ELF 对齐。
- full: `Bettbox-1.20.4-root.51-arm64-v8a.apk`，50769402 字节，
  sha256 `a627d93f0ef95ca0e66ca1fd6d57137ee372ecf079a78b7ef569c91997cacb3b`。
- slim（安装用）: `Bettbox-1.20.4-root.51-arm64-v8a-slim.apk`，50820865
  字节，sha256 `8ad5a63aa3f1145bbea3da0f8bda81f9e2910b09c2b5d44935022821419df2fd`；v2+v3 签名，`zipalign -c -P 16 4` 通过，
  体积低于 50 MiB 上限。
- 本环境没有 Android 真机/模拟器，取消路径只验证到 Go 单测、Dart
  analyze/目标测试与 APK 打包层面，未做真机点按联调。
- bot5 于 2026-12-13 22:24 UTC 分别发送 full 与 slim（两个独立文件，
  不能合并成相册）。

## root.50 — 自定义域名连通性测试（2026-12-13）

上游 issue #717：用户希望测试当前订阅的各个节点对自定义域名的连通性与
延迟，用来判断哪个地区的节点访问某站点相对更快。此前只有设置里的全局
测试链接，代理页只能逐个节点测速，无法一次看到全部节点对某个域名的
结果。

实现（`0054`）：

- 工具箱新增「域名测试」：输入域名或 http(s) URL（裸域名自动补全
  `https://`），用当前订阅的全部节点批量请求该地址；结果按延迟升序、
  失败项按名称排在后面，显示节点类型与具体延迟，并可一键复制文本结果。
- 复用批量测速的节点收集与并发上限；期望状态码沿用 root.47 的设置，
  默认为空（接受任意 HTTP 响应），因此拦截页返回的 403/404 仍算连通，
  与代理页延迟测试语义一致。需要严格判定时可在设置中收紧状态码。
- 输入校验拒绝空值、含空白、非 http(s) 或缺少主机的地址；纯函数
  `normalizeDomainTestUrl` / `isDomainTestReachable` /
  `sortDomainTestDelays` 抽到 `lib/common/domain_test.dart`，新增
  `test/common/domain_test_test.dart`（4 项）。
- 批量节点收集从测速页移到 `lib/common/batch_nodes.dart`，测速页、
  流媒体解锁页和域名测试共用同一份展开与去重逻辑。
- 页面复用工具页组件与 `TvTextField`，遥控器可用方向键聚焦、确认键
  开始测试；测试中「停止」只结束本页等待，原生批量请求没有取消接口，
  已提交的测试会在后台跑完、结果被丢弃。
- 新增英、简中、繁中、日、韩、俄、波斯七套文案。

验证（2026-12-13）：

- 补丁栈 0001–0054 在干净 `v1.20.4` 树上 `git am --3way` 通过。
- `flutter analyze` 无问题。
- `flutter test test/common/domain_test_test.dart
  test/pages/batch_target_test.dart test/pages/toolbox_tv_test.dart`
  共 13 项全部通过（域名纯函数 4 项、批量目标 4 项、工具页 TV 交互
  5 项）。
- 十三个主机回归全部通过：`test-root-access`、`test-root-dns6`、
  `test-root-capture-policy`（54 项）、`test-rule-batching`、
  `test-stale-listener`、`test-root-uid`、`test-tether-clients`、
  `test-tun2socks-batch`、`test-tun2socks-dns`、`test-hev-tunnel`、
  `test-hev-tproxy`、`test-hev-tproxy-shape`、`test-ndk-match`
  （21 项，NDK 28.2.13676358）。
- `scripts/build.sh` 全量构建通过：`verify-apk` ok，versionName
  `1.20.4-root.50`，versionCode `2026120951`，native-code 仅
  `arm64-v8a`，v2 签名（cert `857b5056…1278b9`），zipalign
  `-P 16 4` 通过，14 个库均满足 16 KB ELF 对齐。
- full: `Bettbox-1.20.4-root.50-arm64-v8a.apk`，50770150 字节，
  sha256 `da9cf5c0149dfb05208740c5376b3e0320be89b8bf8aa90c9cc0ca0fcc83326a`。
- slim（安装用）: `Bettbox-1.20.4-root.50-arm64-v8a-slim.apk`，50820865
  字节，sha256 `73676e7547f13cc23de4a2f0fd031f9b475b48213f5407326cfd65fabc1b19e2`；v2+v3 签名，`zipalign -c -P 16 4` 通过，
  体积低于 50 MiB 上限。
- 本环境没有 Android 真机/模拟器，域名测试页只验证到 analyze、纯函数
  单测、TV 焦点路径与 APK 打包层面，未做真机联调。
- bot5 于 2026-12-13 22:10 UTC 分别发送 full 与 slim（两个独立文件，
  不能合并成相册）。

## root.49 — 通知栏显示更多内容（2026-12-13）

上游 issue #743：通知栏只有一行总速率，看不到当前配置，也没有常用操作。
NekoBox 风格的通知会显示配置名与代理/直连分项速率，并可直接停止、切换
配置或重置连接。

实现（`0053`）：

- 前台服务通知标题显示当前配置名；折叠态保留总速率，展开
  （`BigTextStyle`）后分行显示代理与直连的上行/下行速率。原有
  `networkSpeedNotification` 开关语义不变。
- 流量分项在原生侧计算：mihomo 统计同时提供代理计数与总量计数，
  `getTrafficSplitPair` 在同一采样点读取两者，直连 = 总量 − 代理并在
  0 处截断，避免 Dart 侧两次读数产生漂移。新增纯 Go 单测
  `core/traffic_split_test.go`。
- 新增三个通知动作：停止（显式广播到非导出 `NotificationActionReceiver`）、
  切换配置（直接 activity `PendingIntent`，复用 `HomeWidgets.EXTRA_ACTION`
  打开应用内配置切换面板）、重置连接（新增 JNI `closeConnections`）。
- 通知节流改为按分项变化触发，一次 tick 只发一条更新；VPN 与 root
  服务共用 `BaseServiceInterface` 的同一构建逻辑。
- 新增英、简中、繁中三套动作与分项标签。

验证（2026-12-13）：

- 补丁栈 0001–0053 在干净 `v1.20.4` 树上 `git am --3way` 通过。
- `go test -run TestDirectTraffic -count=1 .` 通过（5 个分项用例：
  纯代理、纯直连、混合、代理超总量截断、零值）。
- `flutter analyze` 无问题。
- 新增 `scripts/test-notification.sh`：在 APK 上校验 receiver 声明且
  `exported=false`、三个动作字符串、通知 helper 保留，以及
  `libmeta.so`/`libcore.so` 中的分项与重置符号；10 项全部通过。
- 十三个主机回归全部通过：`test-root-access`、`test-root-dns6`、
  `test-root-capture-policy`（54 项）、`test-rule-batching`、
  `test-stale-listener`、`test-root-uid`、`test-tether-clients`、
  `test-tun2socks-batch`、`test-tun2socks-dns`、`test-hev-tunnel`、
  `test-hev-tproxy`、`test-hev-tproxy-shape`、`test-ndk-match`
  （21 项，NDK 28.2.13676358）。
- `scripts/build.sh` 全量构建通过：`verify-apk` ok，versionName
  `1.20.4-root.49`，versionCode `2026120950`，native-code 仅
  `arm64-v8a`，v2 签名（cert `857b5056…1278b9`），zipalign
  `-P 16 4` 通过，14 个库均满足 16 KB ELF 对齐。
- full: `Bettbox-1.20.4-root.49-arm64-v8a.apk`，50762270 字节，
  sha256 `115ef85d37acdfb32294e6a1e835a85ac5f0e971257a5f574d6d0c220bb97d0f`。
- slim（安装用）: `Bettbox-1.20.4-root.49-arm64-v8a-slim.apk`，50812673
  字节，sha256
  `3d5cf2577f40072838bcd56bdc4f05fdd8ce37edd9fcbbcc8f731138ff57edc6`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过，体积低于 50 MiB 上限。
- 本环境没有 Android 真机/模拟器，通知的展示与三个动作只验证到
  APK/manifest/dex/so 及主机测试层面，未做真机点按联调。
- bot5 于 2026-12-13 21:49 UTC 分别发送 full 与 slim（两个独立文件，
  不能合并成相册）。

## root.48 — TV 端出站模式可切换（2026-12-13）

上游 issue #745：电视端一旦启用直连模式就切不回去。出站模式卡片的每个
条目（V1）和紧凑分段按钮（V2）都在 `InkWell` 外再包了一层可聚焦的
`Focus`：遥控器方向键会把焦点停在这层没有动作的包装上，高亮正常但确认
键不触发 `changeMode`。同时电视默认首页没有出站模式卡片，直连模式下
代理页只剩一行提示，缺少可聚焦的切换入口。

实现（`0052`）：

- 卡片条目与分段按钮改用 `FocusStateBuilder`（`canRequestFocus: false`
  + `skipTraversal: true`），焦点直接落在 `InkWell`，确认键走标准
  `ActivateIntent` 触发切换；TV 高亮样式保持不变。
- 代理页 AppBar 新增出站模式按钮，图标随当前模式变化；直连模式隐藏全部
  分组时仍然可用。
- 直连模式空状态从纯文字 `NullStatus` 改为 `DirectModeEmptyStatus`，
  带一个「出站模式」按钮，遥控器可直接打开模式面板。
- 抽出 `OutboundModeOption` / `OutboundModeSegment` /
  `DirectModeEmptyStatus`，便于做真实焦点与按键测试。

验证（2026-12-13）：

- 补丁栈 0001–0052 在干净 `v1.20.4` 树上 `git am --3way` 通过。
- `flutter analyze` 无问题。
- 新增 `test/views/dashboard/outbound_mode_tv_test.dart`（3 项）：卡片
  条目、分段按钮、直连空状态按钮都用 Tab + Enter 验证焦点落在
  `InkWell` 且回调被触发；`test/pages/home_tv_test.dart` 同时通过。
- 本环境没有 Android TV 真机，遥控器路径用 widget test 覆盖（Tab 代替
  方向键、Enter 代替确认键），未做真机联调。
- 十三个主机回归全部通过：`test-root-access`、`test-root-dns6`、
  `test-root-capture-policy`（54 项）、`test-rule-batching`、
  `test-stale-listener`、`test-root-uid`、`test-tether-clients`、
  `test-tun2socks-batch`、`test-tun2socks-dns`、`test-hev-tunnel`、
  `test-hev-tproxy`、`test-hev-tproxy-shape`、`test-ndk-match`
  （21 项，NDK 28.2.13676358）。
- `scripts/build.sh` 全量构建通过：`verify-apk` ok，versionName
  `1.20.4-root.48`，versionCode `2026120949`，native-code 仅
  `arm64-v8a`，v2 签名（cert `857b5056…1278b9`），zipalign
  `-P 16 4` 通过，14 个库均满足 16 KB ELF 对齐。
- full: `Bettbox-1.20.4-root.48-arm64-v8a.apk`，50760022 字节，
  sha256 `0108dd0ef0693651ef1bce45f1b042d9c5f44d1a37e4049ca769123809267dc0`。
- slim（安装用）: `Bettbox-1.20.4-root.48-arm64-v8a-slim.apk`，50812673
  字节，sha256
  `7fd7bd711ec36ca5c5a196cce174d0674894057eae36734d3c0b8365ed5dbf94`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过，体积低于 50 MiB 上限。
- bot5 于 2026-12-13 21:26 UTC 分别发送 full 与 slim（两个独立文件，
  不能合并成相册）。

## root.47 — 延迟测试支持期望状态码（2026-12-13）

上游 issue #724：代理页的延迟测试只要收到任意 HTTP 响应就判定节点可用，
Captive Portal 或拦截页返回的 200/403 也会显示为绿色，无法反映真实
连通性。Mihomo 的 URLTest 本身支持 expected 状态码范围，应用此前没有
暴露设置，原生单测与批量测速也都没有传该参数。

实现（`0051`）：

- 设置 → 内核配置 → 常规 → 测试链接下新增「期望状态码」输入项：支持
  单个 `204`、列表 `200/204` 或 `200,204`、范围 `200-299`、`*` 或
  留空；最多 28 段，状态码限制 100–599，范围起点不得大于终点。非法
  输入由输入对话框校验拦截，并提示合法示例。
- `expectedStatus` 存入 `AppSettingProps`，默认空字符串（等同于上游
  「接受任意 HTTP 响应」）。值变化时清空已缓存的延迟结果，避免旧设置
  下的绿色数值继续显示。
- Dart 桥的 `getDelay` / `getDelays` 与 `ClashInterface.asyncTestDelay`
  新增 `expected` 参数；单节点测速、整组测速与批量请求池把同一份设置
  写进 `DelayTestTarget` 并参与相等/哈希，不同期望值的同名目标不会
  互相复用缓存结果。
- 原生侧 `testProxyDelay` 用 `utils.NewUnsignedRanges[uint16]` 解析
  `expected`；解析失败（旧配置或手改偏好）回退为 nil，即接受任意状态，
  不会让整次测速失败。

验证（2026-12-13）：

- 补丁栈 0001–0051 在干净树 `git am` 通过；`build_runner` 与
  `intl_utils:generate` 重新生成后，`flutter analyze` 无错误。
- `test/common/string_test.dart` 新增合法格式与非法格式/越界值两组用例；
  `test/views/proxies/delay_test_coordinator_test.dart` 新增「不同期望
  状态的目标互不复用」用例；`core/delays_test.go` 的
  `TestExpectedStatusRanges` 覆盖空值、`*`、单值、列表、范围与非法值
  回退。
- 十三个主机回归全部通过：`test-root-access`、`test-root-dns6`、
  `test-root-capture-policy`（54 项）、`test-rule-batching`、
  `test-stale-listener`、`test-root-uid`、`test-tether-clients`、
  `test-tun2socks-batch`、`test-tun2socks-dns`、`test-hev-tunnel`、
  `test-hev-tproxy`、`test-hev-tproxy-shape`、`test-ndk-match`
  （21 项，NDK 28.2.13676358）。
- `scripts/build.sh` 全量构建通过：`verify-apk` ok，versionName
  `1.20.4-root.47`，versionCode `2026120948`，native-code 仅
  `arm64-v8a`，v2 签名（cert `857b5056…1278b9`），zipalign
  `-P 16 4` 通过，14 个库均满足 16 KB ELF 对齐。
- full: `Bettbox-1.20.4-root.47-arm64-v8a.apk`，50724270 字节，
  sha256 `92890fc047bf474b3db46a062431834b7320a104bf7f711d81f27232c88421df`。
- slim（安装用）: `Bettbox-1.20.4-root.47-arm64-v8a-slim.apk`，50775809
  字节，sha256
  `ceaa4ab19519359337a2a4e7918c73a927f360515b38381d739b6a7e1aee9a0c`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过，体积低于 50 MiB 上限。
- bot5 于 2026-12-13 20:57 UTC 分别发送 full 与 slim（两个独立文件，
  不能合并成相册）。

## root.46 — 配置卡片显示节点数（2026-12-13）

上游 issue #746：配置页的单条订阅卡片只显示流量与更新时间，无法一眼
比较各订阅的节点规模，需要点进代理页才能看到；合并配置卡片已经显示
合并后的节点数。

实现（`0050`）：

- `profileNodeCountProvider` 按配置 ID 懒加载节点数：bundle 直接返回
  `bundle.report.proxies`，普通配置调用 core 的 `getProfileSnippet`，
  与 override 编辑页共用同一条 snippet 解析路径，统计内联 `proxies`
  数量，不引入新的原生接口；core 尚未初始化时先返回 null，初始化完成
  后自动重新统计。
- provider 以 `lastUpdateDate` 与 bundle 报告为缓存键：卡片滚动、切换
  页面或重复构建不会反复解析同一订阅；配置更新后自动重新统计。解析
  失败（文件缺失、core 未就绪等）返回 null，卡片保持原样，不显示 0。
- `ProfileItem` 底部文案追加本地化的「N 个节点」，bundle 卡片保持原有
  「合并 X 个配置 · Y 个节点」不变；同时清理空片段，缺更新时间时不再
  留下多余的分隔符。

验证（2026-12-13）：

- 补丁栈 0001–0050 在干净树 `git am` 通过；`build_runner` 重新生成
  4 个 `lib/models/generated/*` 与 `lib/providers/generated/config.g.dart`
  后，`flutter analyze` 无错误。
- 新增 `test/views/profiles/profile_item_node_count_test.dart`（3 项）：
  节点数展示、无更新时间时的分隔符、未知节点数不显示占位。
- 十三个主机回归全部通过：`test-root-access`、`test-root-dns6`、
  `test-root-capture-policy`（54 项）、`test-rule-batching`、
  `test-stale-listener`、`test-root-uid`、`test-tether-clients`、
  `test-tun2socks-batch`、`test-tun2socks-dns`、`test-hev-tunnel`、
  `test-hev-tproxy`、`test-hev-tproxy-shape`、`test-ndk-match`
  （21 项，NDK 28.2.13676358）。
- `scripts/build.sh` 全量构建通过：`verify-apk` ok，versionName
  `1.20.4-root.46`，versionCode `2026120947`，native-code 仅
  `arm64-v8a`，v2 签名（cert `857b5056…1278b9`），zipalign
  `-P 16 4` 通过，14 个库均满足 16 KB ELF 对齐。
- full: `Bettbox-1.20.4-root.46-arm64-v8a.apk`，50719746 字节，
  sha256 `b51650decccc1d8c899e139343c0efddda7589e132b46a466309bcb527fd9c6d`。
- slim（安装用）: `Bettbox-1.20.4-root.46-arm64-v8a-slim.apk`，
  50771713 字节，sha256
  `331c9aeb95ee2b1f708498cfc85edd4e0dab19f0ca654c13e76f21d43cad472e`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过，体积低于 50 MiB 上限。
- bot5 于 2026-12-13 20:35 UTC 分别发送 full 与 slim（两个独立文件，
  不能合并成相册）。

## root.45 — 智能关停不再被模式切换唤醒，并清除运行时钟（2026-12-13）

上游 issue #738：开启智能启停后，进入匹配网络会挂起内核；此时切换
代理模式，`changeMode()` → `updateClashConfig()` →
`_updateClashConfig()` 在写参数前发现 `isSmartStopped()` 为真，主动
调用 `resumeCore()`，把健康检查、WireGuard 与 overlay 全部唤醒。
界面仍显示“已挂起”，内核却已经恢复。

实现（`0048`）：删除 `_updateClashConfig()` 里的提前 `resumeCore()`。
参数仍通过 `updateConfig` 写入正在挂起的 core（该命令不检查挂起态），
模式选择保留；手动启动或离开匹配网络时由 `performStartCore()` 的
`resumeCore()` 正常恢复并应用。

上游 issue #737：Android 原生智能关停只把 `GlobalState` 置为 `STOP`
并调用 `Core.suspended(true)`，没有走 Dart 的 `handleStop()`，因此
`globalState.startTime` 与 `runTimeProvider` 保留旧值。后果是关停期间
应用内请求仍走本地代理（`runTime != null`）而立即失败，恢复后首页计时
把挂起时段也算进去。

实现（`0049`）：`_syncSmartStopped()` 读到原生 `isSmartStopped=true`
时清空 `startTime` 与 `runTimeProvider`（`null` 表示未运行）；下次启动
或智能恢复由 `handleStart()` 建立新的计时起点。

验证（2026-12-13）：

- 补丁栈 0001–0049 在干净树 `git am` 通过；`build_runner` 重新生成
  4 个 `lib/models/generated/*` 文件后，`flutter analyze` 无错误。
- 十三个主机回归全部通过：`test-root-access`、`test-root-dns6`、
  `test-root-capture-policy`（54 项）、`test-rule-batching`、
  `test-stale-listener`、`test-root-uid`、`test-tether-clients`、
  `test-tun2socks-batch`、`test-tun2socks-dns`、`test-hev-tunnel`、
  `test-hev-tproxy`、`test-hev-tproxy-shape`、`test-ndk-match`
  （21 项，NDK 28.2.13676358）。
- `scripts/build.sh` 全量构建通过：`verify-apk` ok，versionName
  `1.20.4-root.45`，versionCode `2026120946`，native-code 仅
  `arm64-v8a`，v2 签名（cert `857b5056…1278b9`），zipalign
  `-P 16 4` 通过，14 个库均满足 16 KB ELF 对齐。
- full: `Bettbox-1.20.4-root.45-arm64-v8a.apk`，50,711,742 字节，
  sha256 `edb766a649a44db0c9a1770efe82450d7fc7c4068aa4a2579e37aea468196ce1`。
- slim（安装用）: `Bettbox-1.20.4-root.45-arm64-v8a-slim.apk`，
  50,763,521 字节，sha256
  `e4ecfbc1f85e176ee72e09170f7e4924f0f6bafbdc34181970d481c69370bc53`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过，体积低于 50 MiB 上限。
- bot5 于 2026-12-13 19:51 UTC 分别发送 full 与 slim（两个独立文件，
  不能合并成相册）。

## root.44 — 捕获 helper 死亡后的自动恢复（2026-12-13）

REDIRECT、TPROXY、hybrid 与 tether helper 会在代理子进程退出时自行
退出并清理规则，TUN/TUN2SOCKS helper 会在 app 进程消失时退出。app 侧
此前没有观察者：core 继续运行、通知栏与界面仍显示“已连接”，但内核
捕获已经消失，所有流量被静默黑洞，用户只能手动断开再重连。root.30
的启动族选择与 root.32 的网络变化检查只处理后端选择，不处理运行期
helper 死亡。

实现（`0047`）：

- `RootCapturePolicy.recoveryOrder(preferred, tried)` 给出恢复候选：
  请求的后端排第一，允许一次瞬时崩溃后的重启；`tried` 里已经失败的
  后端被排除；返回空列表表示本轮已经试遍，调用方必须停止而不能无限
  重启。
- `RootPlugin.isCaptureAlive()` 按当前后端检查真正持有捕获的 helper
  进程（TUN、TUN2SOCKS、REDIRECT、TPROXY、hybrid、BPF2SOCKS）；
  `running == false` 时直接返回 false，避免把正常停止误判为崩溃。
- `VpnPlugin` 新增看门狗：启动宽限 4 秒后每 5 秒检查一次 helper；
  死亡时在 `backendSwitchLock` 内重新确认存活，先重启请求的后端一次，
  再按正常回退顺序尝试。任一后端连续存活 60 秒才清空“已尝试”集合，
  因此立即崩溃的后端不会被无限重试。全部候选失败时停止 core、
  root 捕获与 UID resolver，把运行态置 `STOP` 并通知启动失败，而不是
  继续显示已连接。
- `handleStop()` 取消看门狗并清空集合；启动成功和每次
  `applyRootCapture()` 成功后重新调度；用户手动切换后端成功时清空
  集合，让下一次故障可以重新尝试之前失败的后端。

验证（2026-12-13）：

- `RootCapturePolicyTest` 增至 54 项，覆盖恢复顺序、已尝试排除与候选
  耗尽；`test-root-capture-policy.sh` 接线断言覆盖看门狗的恢复路径、
  锁内复核，以及 `RootPlugin` 对每个后端的存活检查。
- 十三个主机回归全部通过：`test-root-access`、`test-root-dns6`、
  `test-root-capture-policy`（54 项）、`test-rule-batching`、
  `test-stale-listener`、`test-root-uid`、`test-tether-clients`、
  `test-tun2socks-batch`、`test-tun2socks-dns`、`test-hev-tunnel`、
  `test-hev-tproxy`、`test-hev-tproxy-shape`、`test-ndk-match`
  （21 项，NDK 28.2.13676358）。
- 补丁栈 0001–0047 在干净树 `git am` 通过；恢复逻辑使用真实
  `RootCapturePolicy.kt` 编译运行，不是源码字符串断言。
- `scripts/build.sh` 全量构建通过：`verify-apk` ok，versionName
  `1.20.4-root.44`，versionCode `2026120945`，native-code 仅
  `arm64-v8a`，v2 签名（cert `857b5056…1278b9`），zipalign
  `-P 16 4` 通过，14 个库均满足 16 KB ELF 对齐。
- full: `Bettbox-1.20.4-root.44-arm64-v8a.apk`，50,711,674 字节，
  sha256 `d09a08ab417d4affc2eddeef74e0e5eea6b406ac04115785013942f56fc18a27`。
- slim（安装用）: `Bettbox-1.20.4-root.44-arm64-v8a-slim.apk`，
  50,763,521 字节，sha256
  `db195d2f58e47a304d8a5be5b80b9d73eca670ec45b10ed53e81708975bbddc4`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过，体积低于 50 MiB 上限。
- bot5 于 2026-12-13 19:29 UTC 分别发送 full 与 slim（两个独立文件，
  不能合并成相册）。

## root.43 — 纯 IPv6 网络回退与分应用选择清空（2026-12-13）

root.42 让 TPROXY/hybrid 的本机 IPv4 TCP 改走 REDIRECT，并对选中 UID
的 IPv6 TCP 安装 REJECT，指望双栈客户端在收到 RST 后回退 IPv4。这个
前提在纯 IPv6 网络上不成立：没有 IPv4 默认路由可回退，若用户选择
TPROXY、hybrid 或 REDIRECT，设备会表现为“已连接但 TCP 全部失败”。
root.30 的启动选择与 root.30 之后的网络变化检查只覆盖了 `redir`，
TPROXY/hybrid 在移动网络切到 IPv6-only 时仍会保留。

实现一（`0045`）：

- `RootCapturePolicy` 新增 `requiresIpv4ForTcp()`，把 `redir`、
  `tproxy`、`hybrid` 统一标记为“IPv6 TCP 不可用、需要 IPv4 回退”；
  `preferredForNetwork()` 与 `networkChangeTarget()` 改用它判断。
- `VpnPlugin.scheduleRootNetworkCheck()` 对这三种后端都注册网络变化
  检查，地址族稳定后仍交给 `switchRootBackend()` 在切换锁内复核；
  纯 IPv6 时切到 TUN2SOCKS。本机运行态的后端记录随实际捕获更新，
  本次连接保持 TUN2SOCKS；持久化设置不变，下次启动或手动切换时
  再按用户选择评估。
- 持久化的用户设置不被改写；回退只影响本次运行的后端。

功能二（`0046`，对应上游 issue #732）：

- 分应用代理设置页的“操作”区新增“清空已选”按钮，当前列表为空时
  禁用；点击后弹确认框，确认后只清空当前模式（允许/排除）的列表，
  并删除对应的 manual 条目，ROOT 模式与 VpnService 模式共用。
- 文案同时写入 `arb/intl_{en,zh_CN,zh_TC,ja,ko,ru,fa}.arb` 真源，再用
  `intl_utils:generate` 重新生成 `lib/l10n/l10n.dart` 与
  `lib/l10n/intl/messages_*.dart`；不直接手改生成文件，避免下一次
  构建被覆盖。

验证与交付（2026-12-13）：

- 十三个主机回归全部通过：`test-root-access`、`test-root-dns6`、
  `test-root-capture-policy`（49 项）、`test-rule-batching`、
  `test-stale-listener`、`test-root-uid`、`test-tether-clients`、
  `test-tun2socks-batch`、`test-tun2socks-dns`、`test-hev-tunnel`、
  `test-hev-tproxy`、`test-hev-tproxy-shape`、`test-ndk-match`
  （21 项，NDK 28.2.13676358）。
- 补丁栈 0001–0046 在干净树 `git am` 通过；`intl_utils:generate`
  后 `l10n` 生成文件无差异，`build_runner` 按补丁后的模型源码重新
  生成 4 个 `lib/models/generated/*` 文件（构建产物，不进入补丁栈）。
- `flutter analyze` 无告警。
- `scripts/build.sh` 全量构建通过：`verify-apk` ok，versionName
  `1.20.4-root.43`，versionCode `2026120944`，native-code 仅
  `arm64-v8a`，v2 签名（cert `857b5056…1278b9`），zipalign
  `-P 16 4` 通过，14 个库均满足 16 KB ELF 对齐。
- full: `Bettbox-1.20.4-root.43-arm64-v8a.apk`，50,710,218 字节，
  sha256 `9a0ff65a0e003460fd1783ae7ae66918719cbf7b107c017c219659136c4e5fc4`。
- slim（安装用）: `Bettbox-1.20.4-root.43-arm64-v8a-slim.apk`，
  50,763,521 字节，sha256 `0586a6676684f1870800fd630dc670b7711e4de8be25b2b04066634e897b9cb1`；v2+v3 签名，
  `zipalign -c -P 16 4` 通过，体积低于 50 MiB 上限。
- 修复发布闸门 `verify-apk.sh`：helper 存在性检查用
  `unzip -l | grep -q`，在 `pipefail` 下 `grep` 先退出会让 `unzip`
  收到 SIGPIPE，随机误报 helper 缺失（root.43 首次 slim 校验即触发，
  full/slim 各 30 次重复压测零失败后确认）。
- bot5 于 2026-12-13 19:08 UTC 分别发送 full 与 slim（两个独立文件，
  不能合并成相册）。

## root.42 — TPROXY 本机 TCP 走 REDIRECT 与 DNS 家族归一化（2026-12-13）

root.41 设备日志（`root-tun.log`）显示 TPROXY 规则已安装，但 hev 的
`hev-tproxy.log` 只有 UDP 会话，TCP 完全没有流量；同时每轮启动都打印
`cannot install all DNS redirect rules (family=4 dns=[::]:15353)`，随后
仍记录 `dns=on`。用户还反馈热点 MAC 过滤的「过滤模式」按钮没有边框，
以及热重载切换订阅时缺少顶部横向进度提示。

根因一：本机 TCP 的 `connect()` 在 mangle `OUTPUT` 之前就完成路由
选择，`OUTPUT` 里打的 `0x4b42` 标记不会把已建立的 TCP 连接送到
TPROXY 监听器（netns 已复现：UDP 能到，TCP 不能）。root.41 的
PREROUTING `TPROXY --on-port` 只对重新进入 PREROUTING 的转发流量
（热点）有效，对手机本机 TCP 永远不生效。

实现一：

- pure TPROXY 与 hybrid 一样，先启动 core 的 REDIRECT 监听
  （`DEFAULT_REDIR_PORT=7894`），再由 helper 的 `install_redir_rules()`
  安装 IPv4 TCP `REDIRECT` 与 IPv4 DNS DNAT；`install_tproxy_rules()`
  只负责 IPv4/V6 UDP 的 mark、v6 DNS DNAT 和 PREROUTING 目标规则，
  不再给 IPv4 TCP 打 mark。
- IPv6 TCP 同样无法从本机 socket 到达透明监听器，因此对访问控制选中
  的 UID 在 filter `OUTPUT` 安装 `BETTBOX_TPROXY6` REJECT 规则；
  loopback、link-local、ULA、multicast 目标例外，热点转发不经过该
  链。双栈客户端会回退到 IPv4，由 REDIRECT 捕获。
- `RootPlugin.startTproxy()` 负责启动/停止 7894 监听并把端口传给
  helper；`VpnPlugin` 在 TPROXY 模式也启动 `RootUidResolver`，让
  REDIRECT 后的 TCP 连接仍能归属到应用。
- 清理（`CLEAN_TPROXY`）同时移除 REDIR、QUIC、REDIR6 与 v6 guard，
  避免切换后端后旧规则残留。

根因二：core 在双栈监听时上报 `[::]:15353`，旧 `dns_destination()`
只做字符串替换，把 IPv6 字面量原样交给 IPv4 iptables，所有地址段都
`Invalid address format`；而 `install_dns_chain()` 返回 void，调用方
仍打印 `dns=on`。

实现二：

- `dns_destination(family, ...)` 按地址族归一化：IPv4 的
  `[::]` / `::` / `0.0.0.0` / 空 host 映射到 `127.0.0.1`，IPv6 的
  `::` 映射到 `::1`，跨族地址直接判定不可用。
- `install_dns_chain()`、`install_backend_dns()` 改为返回 bool；
  `install_tproxy_rules()` 只有规则真正安装成功才记录 `dns=on`，
  REDIRECT 模式继续由 `install_redir_rules()` 记录实际 DNAT 目标。
- 当 Kotlin 只提供一个双栈监听地址时，IPv6 链复用它并归一化为
  `[::1]:15353`；纯 IPv4 监听不会生成指向死端口的 v6 链。

UI（`0043`、`0044`）：

- 热点 MAC 过滤的「过滤模式」选择器外层补回 `outlineVariant` 描边
  （`DecoratedBox` + 16px 圆角），保持内置选项面板和原有间距。
- 热重载切换订阅时设置 `loadingProvider`，复用应用栏顶部的
  `LinearProgressIndicator`；切换失败时恢复原订阅并提示，成功路径
  覆盖 closeConnections/flushFakeIP/flushDnsCache，最后统一收起进度条。

验证与交付（2026-12-13）：

- 十三个主机回归全部通过：`test-root-access`、`test-root-dns6`、
  `test-root-capture-policy`、`test-rule-batching`、`test-stale-listener`、
  `test-root-uid`、`test-tether-clients`、`test-tun2socks-batch`、
  `test-tun2socks-dns`、`test-hev-tunnel`、`test-hev-tproxy`、
  `test-hev-tproxy-shape`、`test-ndk-match`。`test-root-dns6` 新增
  `redirwild` 模式，直接复现 root.41 的 `[::]:15353` → v4 DNAT 场景。
- `flutter analyze lib/views/config/network.dart lib/controller.dart`
  无告警；补丁栈 0001–0044 在干净树 `git am` 通过。
- `scripts/build.sh` 全量构建通过：`verify-apk` ok，versionName
  `1.20.4-root.42`，versionCode `2026120943`，native-code 仅
  `arm64-v8a`，v2 签名（cert `857b5056…1278b9`），zipalign
  `-P 16 4` 通过，14 个库均满足 16 KB ELF 对齐。
- full: `Bettbox-1.20.4-root.42-arm64-v8a.apk`，50,744,586 字节，
  sha256 `6a23e57a71422f339111369df5ff939dd1e05da4d7bf3fa30e4a93956721a826`。
- slim（安装用）: `Bettbox-1.20.4-root.42-arm64-v8a-slim.apk`，
  50,796,289 字节，sha256
  `08f07568792a7883b6ce592fa232317cc7d3da6d27c3455c4bb6b08fab16ed04`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过，体积低于 50 MiB 上限。
- bot5 于 2026-12-13 17:01 UTC 分别发送 full 与 slim（两个独立文件，
  不能合并成相册）。

## root.41 — TPROXY PREROUTING 目标规则与 DNS 端口回退（2026-12-13）

用户装 root.40 后 TPROXY 能启动但「完全没有网」，同时报告
`Start DNS server(TCP) error: listen tcp 0.0.0.0:15353: bind: address
already in use`（UDP 同样），并要求热点客户端过滤的「过滤模式」使用
应用内置的选择器。

根因一：`install_tproxy_rules()` 只在 mangle `OUTPUT` 给选中的 UID 打
`0x4b42` 标记，再用 table 1088 把带标记的包策略路由到 lo，但从未安装
`TPROXY --on-port`。TPROXY target 只能出现在 mangle `PREROUTING`；缺少
它时，包被路由到 lo 后没有 socket 认领，TCP/UDP 全部被丢弃。root.40
之前 hev 因 SIGILL 根本没启动，所以这个规则缺口没有暴露；root.40 修好
可执行文件后，表现就是「能启动、完全没有网」。

实现一：

- `helper/root-tun.c` 新增 `BETTBOX_TPROXY_PRE` 链，由
  `ensure_pre_hook()` 挂在 mangle `PREROUTING` 第 1 条，对
  `-m mark --mark 0x4b42/0xffff` 的 TCP 与 UDP 执行
  `-j TPROXY --on-port <port> --tproxy-mark 0x4b42/0xffff`。IPv4 与
  IPv6 都安装；pure TPROXY 与 hybrid 共用同一套规则。
- `cleanup_rules()` 在 `CLEAN_TPROXY`/`CLEAN_HYBRID`/`CLEAN_ALL` 下删除
  v4/v6 的 `PREROUTING` 跳转并 `-X` 该链，避免旧链在下次启动时继续
  把标记流量送给已退出的监听器。
- 启动校验用 `-C` 复查 PREROUTING 跳转以及 v4 TCP、v6 UDP 的完整
  TPROXY 参数（含 `--on-port` 与 mark），不再只相信命令行退出码。
- `scripts/test-root-access.sh` 断言 v4/v6 的 `-N`、`-I PREROUTING 1`、
  两条 TPROXY 目标规则，以及清理时的 `-D`/`-X`；测试桩驱动的是真实
  `install_tproxy_rules()` 与 `cleanup_rules()`。

根因二：DNS `15353` 冲突来自 `ReCreateServer` 的发布顺序。旧代码先在
`address` 里登记新地址、创建 `server`，再把 UDP/TCP bind 丢进
goroutine。配置连续更新时，第二次 `Shutdown()` 只能看到 nil 监听器，
第一次的 goroutine 随后才绑定旧地址；等下一次 bind 时端口已被自己占
住，日志就是 `address already in use`。

实现二（`0041-root-dns-port-fallback.patch`）：

- `core/Clash.Meta/dns/server.go` 引入 `serverMu`，在锁内同步 bind UDP
  与 TCP，两个监听器都成功后才赋值并启动 `ActivateAndServe()`。
  `address` 记录实际绑定地址，`requested` 记录配置请求地址。
- 如果配置端口被其他进程（或升级前的残留 core）占用，退回到
  `127.0.0.1:<临时端口>`；`getDnsListen` 改为返回
  `dns.ListenAddr()` 的实际地址，`:53` DNAT 始终指向活着的解析器。
- 新增 `dns/server_bind_test.go`：占用端口后必须回退且 UDP/TCP 端口
  一致；端口空闲时必须使用配置地址。`go test ./dns` 全绿。

UI（`0040-root-tether-filter-mode-ui.patch`）：

- 热点 MAC 过滤对话框的「过滤模式」不再使用
  `DropdownButtonFormField`，改为 `ListItem<String>.options` +
  `OptionsDelegate`，点击后打开应用内置的自适应选项面板，与
  fake-IP 过滤模式等设置项保持一致。仅替换该选择器，未重做对话框。
- `flutter analyze lib/views/config/network.dart` 无告警。

验证与交付（2026-12-13）：

- 十三个主机回归全部通过，另加 `go test ./dns`。补丁栈在干净克隆上
  依次 `git am` 通过（0001–0041）。
- `scripts/build.sh` 全量构建通过：`verify-apk` ok，versionName
  `1.20.4-root.41`，versionCode `2026120942`，native-code 仅
  `arm64-v8a`，v2 签名（cert `857b5056…1278b9`），zipalign
  `-P 16 4` 通过，14 个库均满足 16 KB ELF 对齐。四个 exec helper
  均为 PIE：TPROXY 入口 `0x8C80`，root TUN 入口 `0x89B0`。
- APK 内 helper 已确认包含 `BETTBOX_TPROXY_PRE` 字符串，
  `libmeta.so` 已包含新的 DNS 监听日志路径，说明打包的是本版代码。
- full: `Bettbox-1.20.4-root.41-arm64-v8a.apk`，50,743,566 字节，
  sha256 `d67cd7843cedd16f1f5b2391cffdeed79312f2fa1736e83297fc8339ed1f379e`。
- slim（安装用）: `Bettbox-1.20.4-root.41-arm64-v8a-slim.apk`，
  50,796,289 字节，sha256
  `0ab03549dde8975d16bd2b931268561b43078765ceed8f00e3f416688f6ab3d1`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过，体积低于 50 MiB 上限。
- bot5 于 2026-12-13 15:42 UTC 分别发送 full 与 slim（两个独立文件，
  不能合并成相册）。

## root.40 — TPROXY 独立可执行文件（2026-12-13）

设备日志（root.39，`Bettbox_2026-12-13 (1).log`）里 TPROXY 与 hybrid
都无法启动：`child /data/local/tmp/bettbox-hev-tproxy exited during startup
(status 4)`，`hev-tproxy.log` 为空。状态 4 是 SIGILL。

根因在产物形状，不在规则或参数：`vendor/arm64-v8a/libhev-socks5-tproxy-cli.so`
一直按上游默认的 `BUILD_SHARED_LIBRARY` 构建，是动态库。helper 用
`execv()` 启动它，内核按 ELF 入口跳转，而动态库入口是 0（或未定义的
初始化桩），于是立即 SIGILL。此前这个文件只被当作 `lib*.so` 打包，
名字与「共享库」一致，掩盖了它必须可执行的事实。TUN 与 REDIRECT 的
helper 早已是 `BUILD_EXECUTABLE` 的 PIE，所以只有 TPROXY/hybrid 坏。

实现：

- 新增 `vendor/patches/hev-tproxy-android-exec.patch`：在
  hev-socks5-tproxy 的 `Android.mk` 中增加 `hev-socks5-tproxy-bin`
  模块，使用 `BUILD_EXECUTABLE` + PIE；原共享库目标保留，避免影响
  上游其他使用方。
- `scripts/build-hev-tproxy.sh` 改为构建该可执行目标，安装时仍命名为
  `libhev-socks5-tproxy-cli.so`（`scripts/build.sh` 只把 `lib*.so`
  复制进 `jniLibs`，Android 也只解压 `lib*.so`）。安装前校验 ELF 类型
  必须是 `pie executable`、入口非 0、带 `PT_INTERP`，并把归一化
  sha256 固定为
  `5c94d6a74354d1582f6a4e7284e35d59526243f0c042edbc9b1ef9685444da53`；
  形状不符时拒绝落盘。
- `scripts/test-hev-tproxy-shape.sh` 新增主机回归：检查 PIE 类型、
  入口、`PT_INTERP`、16 KB LOAD 对齐，以及 `uid-token-file` /
  `uid:%d:%s` 字符串确实编译进产物。
- `scripts/verify-apk.sh` 从只查存在改为检查全部会被 `execv()` 的
  helper（`libhev-socks5-tunnel-cli.so`、`libhev-socks5-tproxy-cli.so`、
  `libbpf2socks.so`、`libbettbox-root-tunfd.so`）都必须是入口非 0 的
  PIE 可执行文件。用旧的 root.39 APK 反向验证过：新门槛会拒绝它。
- `.github/workflows/build.yml` 接入形状测试。

验证：

- 十一个主机回归全部通过：`test-hev-tproxy`、`test-hev-tunnel`、
  `test-hev-tproxy-shape`、`test-root-dns6`、`test-rule-batching`、
  `test-stale-listener`、`test-root-uid`、`test-tun2socks-dns`、
  `test-tun2socks-batch`、`test-root-access`、`test-root-capture-policy`。
- `scripts/build.sh` 全量构建通过：`verify-apk` ok；四个 helper 均为
  PIE（TPROXY 入口 `0x8C80`），16 KB ELF 对齐 14 个库，v2 签名，
  native-code 仅 `arm64-v8a`。
- APK 内 `lib/arm64-v8a/libhev-socks5-tproxy-cli.so` 与
  `vendor/arm64-v8a/libhev-socks5-tproxy-cli.so` 同 hash，确认打包的是
  新产物而不是缓存的旧 DSO。

内置 WebUI 说明：root.39 设备日志已显示
`[app/WebUI] Upgrading v1.20.4-root.37 to v1.20.4-root.39` 与
`Extracted v1.20.4-root.39`，说明 APK 内置的 Zashboard 解压流程正常。
root.40 未改 UI 代码；若用户仍认为「没有使用内置」，需要具体界面或
截图才能定位，不能在缺少证据时猜改。

交付 APK（2026-12-13，full + slim 已发送）：

- full: `Bettbox-1.20.4-root.40-arm64-v8a.apk`, 50,766,762 字节,
  sha256 `6088caacd1d67e4ca8e65c186f0eb444706a1f80863832f0351d801a240871c1`；
  v2 签名, cert SHA-256 `857b5056…1278b9`。
- slim（安装用）: `Bettbox-1.20.4-root.40-arm64-v8a-slim.apk`,
  50,820,865 字节, sha256
  `07aa5666c3238a81d56a2960f6d28851a0e76236ca052db8bccd4f5658d8bf45`；
  v2+v3 签名，`zipalign -c -P 16 4` 通过，native-code 仅 `arm64-v8a`。
- identity: `com.appshub.bettbox.root`, versionName `1.20.4-root.40`,
  versionCode `2026120941`。
- bot5 单文件发送：slim 于 2026-12-13 13:51:34 UTC 发送成功，full 于
  13:51:40 UTC 发送成功；同样不能合并成相册。
