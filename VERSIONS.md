# 版本记录

上游基线：appshubcc/Bettbox v1.20.4（`5ddc7f0`），上游 versionCode
`2026120901`。

## 规则

- 每条交付对应 `root.N`（N 从 1 递增），APK versionName 为
  `1.20.4-root.N`，versionCode 为上游 + N（root.33 实测 `2026120934`）。
- 从 root.28 起每次交付：提交源码后打 annotated tag `root.N`，tag message
  记录 versionCode 与全量/slim 产物的 sha256。
- `work/` 与 `dist/` 是可重建的构建缓存与产物，不进入 git。
- root.1–root.35 的详细变更、验签、产物大小与 sha256 见 `BUILD-NOTES.md`
  对应小节；导入前的真实代码提交历史见 `history/`。

## 补丁栈索引

| # | 补丁 | 内容 |
|---|------|------|
| 0001 | `0001-root-root-mode-patch-stack.patch` | root: ROOT mode patch stack (TUN(ROOT) + TUN2SOCKS + REDIRECT) |
| 0002 | `0002-root-fakeip-dns-hijack.patch` | root: make fake-IP work in every root backend |
| 0003 | `0003-root-resolve-process-owner.patch` | root: resolve process owner for root capture |
| 0004 | `0004-root-backend-lifecycle.patch` | root: serialize backends and fix hev hooks |
| 0005 | `0005-root-t2s-explicit-up.patch` | root: make TUN2SOCKS rule setup observable and resilient |
| 0006 | `0006-root-hot-switch-backend.patch` | root: hot-swap capture backend without restarting the core |
| 0007 | `0007-root-t2s-interface-detect.patch` | root: detect TUN2SOCKS interface without sysfs |
| 0008 | `0008-root-log-connection-history.patch` | root: log connection-history loads |
| 0009 | `0009-root-verify-quic-reject-rule.patch` | root: verify QUIC reject rule at startup |
| 0010 | `0010-root-block-ipv6-bypass-redirect.patch` | root: block IPv6 bypass in REDIRECT mode |
| 0011 | `0011-root-fix-t2s-uid-mksh.patch` | root: fix TUN2SOCKS uid range check under mksh |
| 0012 | `0012-root-tproxy-bpf2socks.patch` | root: add TPROXY and BPF2SOCKS capture backends |
| 0013 | `0013-root-hot-switch-tip.patch` | root: suppress restart tip after live backend swap |
| 0014 | `0014-root-fcm-port-detect.patch` | root: detect FCM by Google MCS ports without fake-IP |
| 0015 | `0015-root-fcm-tests.patch` | root: cover hostless FCM detection in tests |
| 0016 | `0016-root-fcm-sni.patch` | root: detect FCM over 443 by sniffed SNI |
| 0017 | `0017-root-redir-udp-log.patch` | root: stop reporting expected redir UDP EPERM as a failure |
| 0018 | `0018-root-tun-routing-diag.patch` | root: dump TUN routing and default network changes |
| 0019 | `0019-root-hybrid-backend.patch` | root: add REDIRECT+TPROXY hybrid capture backend |
| 0020 | `0020-root-hybrid-uid-resolver.patch` | root: attribute hybrid TCP connections to the originating app |
| 0021 | `0021-root-bpf2socks-uid-auth.patch` | root: attribute BPF2SOCKS TCP connections to the originating app |
| 0022 | `0022-root-bpf2socks-udp-attribution.patch` | root: attribute BPF2SOCKS UDP datagrams to the originating app |
| 0023 | `0023-root-bpf2socks-uid-token.patch` | root: authenticate BPF2SOCKS UID claims with a per-run token |
| 0024 | `0024-root-t2s-uid-attribution.patch` | root: attribute TUN2SOCKS sessions to the originating app |
| 0025 | `0025-root-t2s-ipv6-dns.patch` | root: hijack IPv6 DNS in TUN2SOCKS |
| 0026 | `0026-root-tproxy-ipv6-dns.patch` | root: hijack IPv6 DNS in TPROXY and hybrid |
| 0027 | `0027-root-uid-lookup-gaps.patch` | root: close process lookup gaps in TUN and REDIRECT |
| 0028 | `0028-root-access-control.patch` | root: honor per-app access control in every backend |
| 0029 | `0029-root-access-reload.patch` | root: apply access-control changes without restarting the proxy |
| 0030 | `0030-root-ipv6-only-fallback.patch` | root: fall back from REDIRECT on IPv6-only networks |
| 0031 | `0031-root-network-adapt.patch` | root: adapt capture backend when the network becomes IPv6-only |
| 0032 | `0032-root-switch-noncancel.patch` | root: finish automatic backend swap when a network update cancels the check |
| 0033 | `0033-root-arm64-only.patch` | root: package only arm64-v8a |
| 0034 | `0034-root-access-reload-tip.patch` | root: suppress restart tip after access-control reload |

root.33 不含新补丁，只修复 helper 的 16KB 页对齐并在构建时校验全部
arm64 原生库。

root.34 新增 0033：Gradle 打包只保留 arm64-v8a。此前 full APK 因插件
AAR 带入 armeabi-v7a/x86_64 库而声明了三个 ABI，但这些 ABI 没有 Flutter
引擎，安装后启动即崩溃；slim 靠事后剔库掩盖了这一点。root.34 起 full 与
slim 都只声明 arm64-v8a，full 也从约 55.2 MB 降到与 slim 相当。

root.35 起 0008 只保留连接历史的诊断日志与异常兜底，不再修改连接页的
默认 tab；连接页恢复上游默认的「活动」页。同时新增 0034：ROOT 模式下
访问控制热重载后不再显示「重启 VPN」；VpnService 模式仍保留原提示
（应用列表在 `VpnService.Builder` 中必须重建）。

## 最近交付

root.35（2026-12-13），tag `root.35`：

- 恢复连接页上游默认 tab（补丁 0008 只保留诊断日志与异常兜底）。
- 新增 0034：ROOT 模式分应用代理热重载后不再误弹「重启 VPN」；
  VpnService 模式仍保留该提示。
- full `Bettbox-1.20.4-root.35-arm64-v8a.apk`，50,744,674 B，sha256
  `3c431fdcc54ef31f2799cab9a524d14f1f0703047ce00c22dbd05ba978145a5c`
- slim `Bettbox-1.20.4-root.35-arm64-v8a-slim.apk`，50,796,289 B，sha256
  `317710ed8210ceefcd04dae4baf74fdd9fd022154b01dfb0f3f7f1929bc6a357`
- versionCode `2026120936`，cert SHA-256 `857b5056…1278b9`

root.34（2026-12-13），tag `root.34`：

- full `Bettbox-1.20.4-root.34-arm64-v8a.apk`，50,744,790 B，sha256
  `f006dc3214fbaa85b76ce3ce11d90d0180a74aa1147d4517e51a29d25e629f6f`
- slim `Bettbox-1.20.4-root.34-arm64-v8a-slim.apk`，50,796,289 B，sha256
  `562cf665e768aec21ac64c9f064c45fd6ac54c30df8c36307e4d41f7df123690`
- versionCode `2026120935`，cert SHA-256 `857b5056…1278b9`
