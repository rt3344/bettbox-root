# 版本记录

当前上游：appshubcc/Bettbox v1.20.6 正式版（`95850991`，上游
versionCode `2026122401`），上一交付为 `1.20.5-root.102` 与
`1.20.5-pre2-root.102`（tag `root.102`）。root.103 使用新的独立
release 签名（证书 SHA-256
`d7602d9794a27dc7a7b0a7eec20f3a1099930d0dae5b3864f7385d621ba8201d`），
与 root.102 及更早版本的旧 debug 证书不兼容，升级前必须卸载旧版；
root.103 同时移除 slim 包、修复分应用代理热重载、热切换/停止清理与
全量捕获模式下 UID 0 DNS 绕过，补丁栈共 72 个补丁文件（0001–0088），
已 rebase 到 v1.20.6（`95850991`），CI run `51875751564`（head
`7e63be4`）check + test + 8 个 build + publish 全绿，已构建、校验并
发布为 `root-v1.20.6-r103`（结果见下）。
补丁栈最初 rebase 到预发行版 v1.20.5-pre2（`0574c713`，上游
versionCode `2026120901`），并在其与 v1.20.5 上均构建验证。root.100 的
补丁（0078–0082）已合入补丁栈，但该版 CI 未完成、没有发布或交付；
root.101 新增 0083，让 Gradle 按构建参数选择 ABI，CI 改为矩阵构建上游
Android 全部 8 个变体（android / android-standard × arm64-v8a /
armeabi-v7a / x86_64 / universal），当时并为普通版 arm64 生成 slim 包，
该 slim 包已在 root.103 移除；上游版本跟随更新但补丁栈不变时沿用同一个
root.N。上一个正式基线为 v1.20.4（`5ddc7f0`），其 root.97 交付已发送。
root.98/root.99 误加了冷启动与后台返回入口条，实际需求是热切换 ROOT
后端时显示顶部循环加载条；0080 撤掉后台返回条、0081 撤掉冷启动强制
包装（保留可见循环条组件）、0082 在热换后端期间置加载状态。

## 规则

- 每条交付对应 `root.N`（N 从 1 递增），APK versionName 为
  `<上游版本>-root.N`（例如 `1.20.4-root.N`、`1.20.5-pre2-root.N`），
  versionCode 为上游 + N（root.33 实测 `2026120934`）。跟随新上游版本
  （包括预发行版）只改变前面的上游版本号，不递增 `root.N`；只有补丁栈
  变更才递增 `root.N`。
- 从 root.28 起每次交付：提交源码后打 annotated tag `root.N`，tag message
  记录 versionCode 与全量/slim 产物的 sha256。GitHub release tag 按
  `root-<上游 tag>-r<N>` 命名（例如 `root-v1.20.5-pre2-r98`），因此跟随
  上游更新而复用的同一个 `root.N` 在不同上游版本上不会冲突。
- `work/` 与 `dist/` 是可重建的构建缓存与产物，不进入 git。
- root.1–root.46 的详细变更、验签、产物大小与 sha256 见 `BUILD-NOTES.md`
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
| 0035 | `0035-root-tether-capture.patch` | root: proxy hotspot and USB tethering clients |
| 0036 | `0036-root-tether-mac-filter.patch` | root: add optional MAC filter for tether capture |
| 0037 | `0037-root-tether-client-scan.patch` | root: add tether client scan for MAC filter |
| 0038 | `0038-root-stale-tproxy-recovery.patch` | root: reap stale TPROXY listeners before binding |
| 0039 | `0039-root-tun2socks-rule-batching.patch` | root: batch TUN2SOCKS rule installation |
| 0040 | `0040-root-tether-filter-mode-ui.patch` | root: use built-in option sheet for tether filter mode |
| 0041 | `0041-root-dns-port-fallback.patch` | root: bind DNS listeners synchronously and fall back when 15353 is busy |
| 0042 | `0042-root-tproxy-tcp-redirect.patch` | root: capture TPROXY IPv4 TCP through REDIRECT |
| 0043 | `0043-root-tether-filter-border.patch` | root: outline the tether filter mode selector |
| 0044 | `0044-root-hot-reload-progress.patch` | root: show the top progress bar during profile hot reload (restored in root.72) |
| 0045 | `0045-root-ipv6-only-backend-fallback.patch` | root: fall back to TUN2SOCKS on IPv6-only networks |
| 0047 | `0047-root-capture-watchdog.patch` | root: recover from a dead capture helper |
| 0063 | `0063-root-tether-watchdog.patch` | root: restart a dead tether helper |
| 0064 | `0064-root-tproxy-uid-resolver.patch` | root: keep TPROXY per-app attribution after a live rebuild |
| 0065 | `0065-root-t2s-ipv6-failclose.patch` | root: black-hole IPv6 in TUN2SOCKS when capture routing fails |
| 0066 | `0066-root-tether-filter-highlight.patch` | root: match the tether filter selector highlight to its rounded border |
| 0067 | `0067-root-t2s-dns-verify.patch` | root: fail TUN2SOCKS when the DNS :53 DNAT is not installed |
| 0068 | `0068-root-t2s-dns-hook-verify.patch` | root: verify the TUN2SOCKS DNS chain is hooked into OUTPUT |
| 0069 | `0069-root-t2s-ipv6-rules-failclose.patch` | root: fail TUN2SOCKS when IPv6 policy rules cannot be installed |
| 0070 | `0070-root-t2s-ipv6-default-verify.patch` | root: verify the IPv6 capture default route before writing ready |
| 0071 | `0071-root-t2s-ipv4-default-verify.patch` | root: verify the IPv4 capture default route before writing ready |
| 0072 | `0072-root-t2s-rule-verify.patch` | root: verify the capture policy rules reached the kernel |
| 0073 | `0073-root-t2s-dns-all-ranges.patch` | root: verify every captured DNS range reached the kernel |
| 0074 | `0074-root-hot-reload-bar-visible.patch` | root: keep the hot-reload progress bar visible for a minimum time |
| 0075 | `0075-root-hot-reload-bar-solid.patch` | root: paint a solid hot-reload bar when animations are off |
| 0076 | `0076-root-tether-stale-status-and-rule-count.patch` | root: clear a stale tether status and count rules with trailing space |
| 0077 | `0077-root-cold-start-no-fallback.patch` | root: keep cold start on the selected backend |
| 0078 | `0078-root-startup-looping-bar.patch` | root: show a looping bar while the app starts |
| 0079 | `0079-root-entry-bar-on-resume.patch` | root: show the entry bar when a cached app returns |
| 0080 | `0080-root-remove-resume-entry-bar.patch` | root: remove the resume-only entry bar |
| 0081 | `0081-root-visible-looping-loading-bar.patch` | root: keep a visible looping bar for loading states |
| 0082 | `0082-root-hot-switch-loading-bar.patch` | root: show the top loading bar while hot-switching the backend |
| 0083 | `0083-root-select-abi-filters.patch` | root: select packaged ABIs per build (arm64-v8a / armeabi-v7a / x86_64 / universal) |
| 0084 | `0084-root-bound-uid-resolver-and-teardown.patch` | root: bound UID resolver work and stop waiting in teardown |
| 0085 | `0085-root-access-reload-from-provider.patch` | root: apply access-control changes from provider updates |
| 0086 | `0086-root-clean-hot-switch-teardown.patch` | root: tear down hot switches and services cleanly |
| 0087 | `0087-root-require-release-signing.patch` | root: require release signing for release builds |
| 0088 | `0088-root-capture-uid0-dns.patch` | root: hijack root UID DNS in capture-all mode |

root.59 起补丁栈只保留 ROOT 捕获相关改动。root.72 按运营者反馈恢复了
0044（订阅热重载顶部进度条）；root.95 新增 0074，给该进度条加最短可见
时长（800 ms）；root.97 新增 0075，把热重载期间的不确定进度条改成
确定值满格条（系统关闭动画时不确定条可能只画零宽段），并把最短可见
时长延长到 1200 ms。root.97 新增 0076：每次启动热点共享前清掉上一次
失败留下的 `root.status`，并让 `tun2socks.sh` 的 `ip rule show` 计数
接受 HyperOS 输出末尾的空格。新增 0077：冷启动只尝试用户选中的
后端，启动失败就停止并提示，不再自动改用其他捕获后端；智能续连与
看门狗恢复仍保留原有的回退顺序。
root.98 新增 0078：进入应用初始化期间在移动端顶栏显示向右循环滑动的
加载条（`startupLoading` + `LoopingLoadingBar`），最短可见 1200 ms，
系统关闭动画时仍继续滑动；普通 `loadingProvider` 状态也复用该循环条。
root.99 新增 0079：Android 缓存 Flutter engine 时，从后台/最近任务再次
进入不会重跑 Dart 初始化；`EntryLoadingGate` 监听 `paused`/`hidden` 后的
`resumed`，短暂复用 `startupLoading` 显示入口条 1200 ms。
root.100 纠正误读：用户要的是热切换 ROOT 后端时显示顶部循环加载条，
冷启动横条本就是原版自带。0080 撤销 0079 的后台返回条；0081 去掉
0078 的 `startupLoading` 包装，恢复原版冷启动流程但保留不受系统关闭
动画影响的 `LoopingLoadingBar`；0082 在
`AppController.switchRootBackend()` 调用原生热换期间用 `LoadingPulse`
置 `loadingProvider`（最短可见 1200 ms，异常也会收起）并写
`[app/RootSwitch] start/done` 日志。
root.101 新增 0083：把 0033 写死的 `abiFilters = arm64-v8a` 改为从
`BETTBOX_ABI_FILTERS` 读取，按构建选择单个 ABI 或 universal 的三个
ABI；补充 armeabi-v7a / x86_64 的 vendored helper，构建脚本与 CI 按
上游矩阵生成全部 8 个 Android 变体、沿用上游命名并汇总
`sha256sums.txt`。
root.102 新增 0084：ROOT 进程归属查询不再在一把锁内同步等待 root
shell；`RootUidLookup` 合并并发未命中、每次最多等待 100 ms 后
fail-open、查询失败后退避 1 s，停止时立即唤醒等待者；Go `TunHandler`
对解析回调只做 `TryAcquire` 不再排队，`protect` 使用独立可取消信号量，
关闭先移除 hook、立即返回并用 `callbackGate` 等活跃回调退出后再释放
JNI 全局引用，修复 REDIRECT 断流、内存堆积与关闭无响应。
root.103 新增 0085–0088：0085 把 ROOT 访问控制的实时重载触发从离开
访问控制页移到 VpnSetting provider，按有效选择防抖 300 ms 并同步 Dart
与 Kotlin 的 effective 语义；0086 用 capture epoch、原子 tun fd 取走、
服务绑定锁与无条件清理修复热切换/停止后的代理、service 与通知残留；
0087 移除 release 的 debug 签名回退，强制 release keystore；0088 在
全量捕获（all）模式下让 UID 0 的 DNS 经 DNAT 进入 fake-IP/DNS，修复
Google Play 等 root UID 解析绕过捕获导致的更新卡住（allow/deny 仍保留
UID 0 放行）。同一版移除 slim 包，CI 只构建上游全部 8 个 Android 变体，
并以独立 4096-bit RSA release keystore 签名。
其余 0046、0048–0062 仍从补丁栈删除，编号保留不复用，被删内容见下表
「已移除的通用补丁」。

## 已移除的通用补丁（root.59）

这些补丁在 VpnService 模式（未开 ROOT）下也生效，属于上游通用功能或
上游 bug 修复，不属于本仓库的 ROOT 职责。删除后不再维护；上游修复后
会随基线更新自然进入。

| # | 原内容 | 上游 issue | 处理 |
|---|--------|-----------|------|
| 0046 | 访问控制弹层清空已选应用 | #732 | 删除，通用 UI 便利 |
| 0048 | 智能关停被模式切换意外唤醒 | #737 / #738 | 删除，通用 bug 修复 |
| 0049 | 智能关停暂停后 Dart 时钟未清零 | #737 | 删除，通用 bug 修复 |
| 0050 | 配置卡片显示节点数 | #746 | 删除，通用 UI |
| 0051 | 延迟测试支持期望状态码 | #724 | 删除，通用功能 |
| 0052 | TV 端出站模式可切换 | #745 | 删除，通用 bug 修复 |
| 0053 | 通知栏流量分栏与操作 | #743 | 删除，通用 UI |
| 0054 | 工具箱「域名测试」 | #717 | 删除，通用功能 |
| 0055 | 取消原生批量延迟测试 | #724 后续 | 删除，通用功能 |
| 0056 | 域名测试实时结果与精确取消 | #717 后续 | 删除，通用功能 |
| 0057 | 记住最近域名测试目标 | #717 后续 | 删除，通用功能 |
| 0058 | 只重测域名测试失败节点 | #717 后续 | 删除，通用功能 |
| 0059 | 分应用代理一键清除 | #732 后续 | 删除，通用 UI |
| 0060 | 域名测试只看失败结果 | #717 后续 | 删除，通用功能 |
| 0061 | 域名测试可选范围 | #717 后续 | 删除，通用功能 |
| 0062 | 记住域名测试范围 | #717 后续 | 删除，通用功能 |

0044 已在 root.72 恢复为 49 个补丁栈中的正式成员，不再属于已移除列表。

`vendor/patches/` 存放第三方 helper 的构建补丁，不进入应用补丁栈，
由各自的构建脚本显式应用：`hev-tproxy-android-exec.patch`（root.40，
把 hev-socks5-tproxy 构建为 PIE 可执行文件）以及既有的
`hev-socks5-tunnel-uid-auth.patch`、`hev-tproxy-uid-auth.patch`、
`hev-tproxy-uid-auth-core.patch`、`bpf2socks-uid-auth.patch`。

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

root.36 新增 0035：ROOT 模式可选的「热点共享捕获」。它为热点、USB 与
蓝牙共享客户端单独启动一个 hev-socks5-tproxy（端口 7896、mark
`0x5442`、路由表 1089），在 PREROUTING 对 `ap+`/`swlan+`/`softap+`/
`rndis+`/`usb+`/`ncm+`/`bt-pan` 做 TCP/UDP TPROXY；IPv4 DNS 在 nat
PREROUTING DNAT 到核心回环监听，并按接口临时打开 `route_localnet`，
再用 INPUT 链只放行该 DNS、丢弃其余 127/8 访问。设置中默认关闭，切换后
需重启 VPN；主捕获后端不受影响，tether helper 失败只记警告。

root.37 新增 0036：热点捕获的可选客户端 MAC 过滤，支持「关闭」「仅列表
内」「排除列表内」三种模式，最多 16 个 MAC。过滤在 TPROXY 与 DNS DNAT
之前执行：未进入代理的客户端仍可正常上网，但不会被代理或 DNS 劫持。
过滤只决定是否进入代理，不阻断客户端联网，也不应作为强安全边界。

root.38 新增 0037：MAC 过滤对话框可扫描热点/USB/蓝牙客户端，列出 IP、
MAC、接口与邻居状态，点按把 MAC 加入列表，最多仍为 16 个。扫描以 root
执行 `ip neigh show`，只保留 tether 接口前缀并校验 MAC；ROOT 权限或
`ip` 不可用时明确提示失败，仍可手动输入。解析器为纯 Kotlin，带主机回归。

root.38 同时修复 TPROXY/hybrid/tether 的陈旧监听器回收：旧代码用
`hev-socks5-tproxy` 匹配 `/data/local/tmp/bettbox-hev-tproxy`，永远匹配
不到，删除 pid 文件后监听器会继续占用 7895/7896，导致后续启动报
「cannot start hev-socks5-tproxy」。现在 marker 与实际 argv[0] 一致，
helper 启动前还会扫描 `/proc` 按可执行文件路径回收无 pid 文件的孤儿；
安装 helper 改为先写临时文件再 rename，避免覆盖运行中二进制时的
ETXTBSY。状态文件失败时日志会附带 helper 尾部，便于下次定位。

root.39 不新增后端，只把规则安装批量化：helper 用
`iptables-restore --noflush` 与 `ip -batch` 一次写入每个 UID 段；
TUN2SOCKS 的 shell 脚本（新增 0039）用同样的 `ip -batch` /
`iptables-restore` 处理策略路由与 DNS DNAT，清理用 `ip -force -batch`。
每个表/地址族从数百个进程降到 1 个；平台缺少 restore 工具或拒绝参数时
按行回退到旧路径。设备日志中后端切换的 15–23 秒主要来自这里。

root.40 修复 TPROXY/hybrid 无法启动。设备日志里的
`exited during startup (status 4)` 是 SIGILL：随包的
`libhev-socks5-tproxy-cli.so` 过去按共享库构建，helper 却用 `execv()`
执行它，动态库入口无效，进程刚起就死。新增
`vendor/patches/hev-tproxy-android-exec.patch`，让
`hev-socks5-tproxy` 以 `BUILD_EXECUTABLE` 构建 PIE；打包名仍是
`lib*.so` 以便解压，但构建与发布门槛都要求它是入口非 0、带
`PT_INTERP` 的可执行文件。`verify-apk.sh` 现在检查全部四个被 exec 的
helper，`test-hev-tproxy-shape.sh` 覆盖产物形状与 UID 归属字符串。
内置 WebUI 的解压流程在 root.39 日志中已确认正常，root.40 未改 UI。

root.41 修复 TPROXY/hybrid「能启动但完全无网」。root.40 让 hev 真正
开始监听后暴露了规则缺口：helper 只在 mangle `OUTPUT` 打 `0x4b42`
标记并用 table 1088 把流量路由到 lo，却没有任何 `TPROXY --on-port`
目标规则，包到达 lo 后没有 socket 认领，TCP/UDP 全部被丢弃。现在新增
`BETTBOX_TPROXY_PRE` 链挂在 mangle `PREROUTING` 第 1 条，对带标记的
TCP/UDP 执行 TPROXY；清理与启动 `-C` 校验同步覆盖，主机回归断言
v4/v6 的安装、校验与删除。

同一版修复 DNS `15353` 冲突。`ReCreateServer` 原先把 UDP/TCP 的 bind
放进 goroutine，配置连续更新时第二次 shutdown 看不到尚未发布的监听器，
旧 goroutine 随后绑定旧地址，下一次 bind 就报 `address already in use`。
现在在 `serverMu` 下同步 bind 两个监听器后再发布，并让 `getDnsListen`
返回实际绑定地址；若 15353 被其他进程占用，自动退回 `127.0.0.1` 的
临时端口，`:53` DNAT 跟随真实端口，而不是继续指向死端口。

热点 MAC 过滤的「过滤模式」改用应用内置的 `ListItem.options` +
`OptionsDelegate` 自适应选项面板，不再使用 Material 下拉框。

## 最近交付

root.103（2026-12-25 / 2026-12-26），tag `root.103`，上游 v1.20.6
（正式版）；补丁栈最初在 v1.20.5（正式版）与 v1.20.5-pre2（预发行版）上
验证，随后 rebase 到 v1.20.6（`95850991`）：

- 新增 0085：`VpnSetting.onUpdate` 在有效 ROOT 访问选择变化时防抖
  300 ms 调用 `scheduleRootAccessReload()`，不再依赖离开访问控制页；
  `sameRootSelection` / `sameEffectiveAccess` 只比较实际安装的规则（关闭
  开关时忽略模式和两份列表，启用时只看当前模式的活动有序列表），排序、
  过滤、手动输入和非活动列表不触发重载。
- 新增 0086：热切换或停止时无条件清理两个 service、解绑并释放绑定，
  清理 watcher、通知、回调与 helper；capture epoch 阻止过期
  start/connected 回调复活已停止会话，`RootPlugin.takeTunFd()` 原子取走
  并清零 fd；通知平台调用使用固定锁序
  `notificationPlatformLock -> notificationLock`。
- 新增 0087：release 构建缺少 release keystore 或签名属性时直接失败，
  不再回退 debug 签名；`scripts/build.sh` 同样强制四个
  `ANDROID_*` 仓库 secrets，`scripts/verify-apk.sh` 固定校验新 release
  证书 SHA-256 `d7602d9794a27dc7a7b0a7eec20f3a1099930d0dae5b3864f7385d621ba8201d`。
- 新增 0088：helper 与 `tun2socks.sh` 在访问控制关闭（all）时去掉
  UID 0 DNS 的 `RETURN`，为 root UID 添加 UDP/TCP :53 DNAT 并纳入安装后
  内核 `-C` 校验与规则计数，修复 Google Play 更新卡住；allow/deny 保持
  UID 0 放行。
- 移除 `scripts/slim-apk.sh`、CI slim 步骤与发布资产，只保留 8 个上游
  矩阵 APK、8 个 `.sha256` sidecar 与 `sha256sums.txt`。
- 新签名与 root.102 及更早版本不同，旧版必须先卸载再安装，本地配置与
  数据会丢失。
- v1.20.6 重放同时修复三处 SDK 36 Kotlin 编译问题：`VpnPlugin` 的
  `ServiceConnection` 显式声明类型以避开自引用递归推断；`BettboxService`
  去掉不存在于普通 `Service` 的 `SERVICE_INTERFACE` 判断；保留上游带条件
  的 `setHttpProxy` 调用（SDK 36 的 `ProxyInfo` 参数为非空，不能传
  `null`）。
- 72 个补丁在干净 v1.20.6 树 `git am --3way` 全部成功且最终树一致；
  15 个主机/源码树回归脚本全部通过。
- CI run `51875751564`（head `7e63be4`）check + test + 8 个 build +
  publish 全绿，`2026-12-26 01:27:32 UTC` 发布非 prerelease
  `root-v1.20.6-r103`：versionName `1.20.6-root.103`，versionCode
  `2026122504`；8 个 APK、8 个同名 `.sha256` sidecar 与 `sha256sums.txt`
  （sha256 `66363d0bf19facf80c1cade849f3dce67fb00e744d1c3cff6531b1b70e335bac`）
  全部生成并通过发布前校验。完整资产清单与 sha256 见 `BUILD-NOTES.md`
  root.103 节。

root.102（预发行版 2026-12-20、正式版 2026-12-21），tag `root.102`，
上游 v1.20.5（正式版）与 v1.20.5-pre2（预发行版）：

- 新增 0084：`RootUidLookup` 把 ROOT `/proc/net` 查询从调用线程的
  `synchronized` 锁中移出，按协议合并并发未命中，每个连接最多等待
  100 ms 后 fail-open，查询失败后退避 1 s，缓存快照 50 ms，`stop()`
  立即唤醒所有等待者；`RootUidResolver` 只委托查询并在停止时非阻塞关闭
  shell。Go `TunHandler` 的解析回调改用 `TryAcquire(1)` 不再排队，
  `protect` 使用独立可取消信号量；`close()` 先移除 hook、取消上下文并
  立即返回，由 `callbackGate` 等活跃回调退出后再释放 JNI 全局引用，修复
  REDIRECT 运行一段时间后断流、Go 堆约 100 MB 增长及关闭无响应。
- 新增宿主回归 `scripts/test-root-uid-lookup.sh`：用 `kotlinc` 编译真实
  `RootUidProc.kt` + `RootUidLookup.kt` 并运行
  `scripts/tests/RootUidLookupTest.kt` 的 29 项行为检查，同时运行
  `scripts/tests/CallbackGateTest.go` 并检查 `lib_android.go` 的
  `TryAcquire` / gate / 关闭顺序接线；已接入 `.github/workflows/build.yml`
  源树回归；CI 的 check 与 test job 也全部成功。
- 预发行版 CI run `50610477990`（head `5dc1402`）check + test + 8 个
  build + publish 全绿，`2026-12-20 10:10:42 UTC` 发布 GitHub pre-release
  `root-v1.20.5-pre2-r102`：
  - full `Bettbox-1.20.5-pre2-root.102-android-arm64-v8a.apk`，
    49367420 B，sha256
    `cf173af8ca6aaf262a2556e5e3e53ab8f4a952c8e103b414fdcd0f3d43e7f49a`
  - slim `Bettbox-1.20.5-pre2-root.102-android-arm64-v8a-slim.apk`，
    49420647 B，sha256
    `2a3de87468f263440017ae37429a15d0fa76c2fb09e8126e809acb70416ac806`
  - versionName `1.20.5-pre2-root.102`，versionCode `2026121003`
  - bot5 于 2026-12-21 `01:34:53 / 01:34:58 UTC` 分别发送 full 与 slim。
- 正式版 CI run `50707852618`（head `5dc1402`）check + test + 8 个
  build + publish 全绿，`2026-12-21 01:40:51 UTC` 发布
  `root-v1.20.5-r102`（非 prerelease）：
  - full `Bettbox-1.20.5-root.102-android-arm64-v8a.apk`，49428528 B，
    sha256
    `a3510d01d60a4ae188dc6f146e089b82b938808b8c3d1cc27f0a507f221d9d51`
  - slim `Bettbox-1.20.5-root.102-android-arm64-v8a-slim.apk`，49482087 B，
    sha256
    `1721dab96e4a3a0817c08fe12eca1ed456e1165a479c5dd47d2c6f09e7c5af0f`
  - versionName `1.20.5-root.102`，versionCode `2026121903`
  - bot5 于 2026-12-21 `01:44:38 / 01:44:41 UTC` 分别发送 full 与 slim。
- 其余 7 个矩阵 APK（普通 armeabi-v7a / x86_64 / universal 与
  standard arm64 / armeabi-v7a / x86_64 / universal）在同一
  release 中，完整文件名、大小与 sha256 见 `BUILD-NOTES.md` root.102
  节。两个 release 的 `sha256sums.txt`（pre2
  `80f6c39f…43648b`，stable `ca6a4184…4b904`）、18 个 `.sha256`
  sidecar 与全部 18 个 APK 均已下载校验；`scripts/verify-apk.sh` 对
  9 个 pre2 与 9 个 stable APK 全部通过（包名
  `com.appshub.bettbox.root`、v2 签名且 slim 另有 v3、cert SHA-256
  `857b5056…1278b9`、`zipalign -P 16 4`、64 位 ELF 16 KB 对齐、四个
  exec helper 均为入口非 0 的 PIE、slim ≤ 52428800 B）。
- 普通版 `libmeta.so` tags 为
  `no_easytier,no_tailscale,no_zerotier,no_fake_tcp,with_low_memory`，
  standard 为 `with_gvisor`；pre2 与 stable 的普通 arm64 full/slim
  `classes.dex` 均含 `RootUidLookup` / `RootUidResolver`。
- slim 比 full 约大 53 KiB（pre2 +53227 B、stable +53559 B）并非打包了
  更多 ABI：当前 full 已是单 ABI，slim 重新 `zipalign` + `apksigner sign`
  增加 `META-INF/MANIFEST.MF`、`*.SF`、`*.RSA` JAR 签名条目（压缩后约
  57 KB），签名块因去掉 SourceStamp、增加 v3 反而缩小 8 KiB，净增约
  53 KiB；仍低于 Bot API 50 MiB 上限。

root.101（2026-12-20），tag `root.101`，上游 v1.20.5（正式版）与
v1.20.5-pre2（预发行版）：

- 新增 0083：Gradle 的 ABI 过滤由 `BETTBOX_ABI_FILTERS` 决定（替换
  0033 写死的 arm64-v8a），`scripts/build.sh` 支持
  `ABI=arm64-v8a|armeabi-v7a|x86_64|universal` 与 `STANDARD=true|false`，
  补齐 armeabi-v7a / x86_64 的 vendored helper；CI 改为 8 项矩阵
  （`android` / `android-standard` × 3 个 ABI + universal），仅普通
  arm64 任务额外构建 slim APK。发布包含 9 个 APK、9 个 `.sha256`
  sidecar 与 `sha256sums.txt`；普通 arm64 发送 full 与 slim，standard
  APK（arm64 约 57 MiB）超过 Telegram 50 MiB 单文件上限，因此不生成
  standard slim。`APP_ASSET_SUFFIX` 保持不设置，应用内更新仍关闭。
- 新补丁 0083 与前版 root.100 的 0078–0082 合并交付（root.100 未单独
  发布）；67 个补丁（0001–0083）在干净 v1.20.5-pre2（`0574c713`）与
  v1.20.5（`1424c808`）树 `git am --3way` 均通过。
- 预发行版 CI run `50604278614`（head `1693894`）check + test + 8 个
  build + publish 全绿，`09:11:02 UTC` 发布 GitHub pre-release
  `root-v1.20.5-pre2-r101`：
  - full `Bettbox-1.20.5-pre2-root.101-android-arm64-v8a.apk`，
    49362952 B，sha256
    `f2269a75149e5bf0004e3ff794f2937920e9f32b755d65d232892076a9e3abd7`
  - slim `Bettbox-1.20.5-pre2-root.101-android-arm64-v8a-slim.apk`，
    49416551 B，sha256
    `dacf87b31e0ec793d70f16398b10ccf83b8e1cece2d590aa6f92d4d15eb610b5`
  - versionName `1.20.5-pre2-root.101`，versionCode `2026121002`
  - bot5 于 2026-12-20 `09:13:00 / 09:13:03 UTC` 分别发送 full 与 slim。
- 正式版 CI run `50605816677`（head `1693894`）check + test + 8 个
  build + publish 全绿，`09:24:13 UTC` 发布 `root-v1.20.5-r101`：
  - full `Bettbox-1.20.5-root.101-android-arm64-v8a.apk`，49416056 B，
    sha256
    `a1f581771b0fe637047082fd376595190fc4c6de6ccac01c1d52e165ac75a0e0`
  - slim `Bettbox-1.20.5-root.101-android-arm64-v8a-slim.apk`，49469799 B，
    sha256
    `0c4753243e03a4a869b92ea459c35ab86a864e875251e7523880583bd201a0d7`
  - versionName `1.20.5-root.101`，versionCode `2026121902`
  - bot5 于 2026-12-20 `09:26:11 / 09:26:14 UTC` 分别发送 full 与 slim。
- 其余 7 个矩阵 APK（普通 armeabi-v7a / x86_64 / universal 与
  standard arm64 / armeabi-v7a / x86_64 / universal）在同一
  release 中，完整文件名、大小与 sha256 见 `BUILD-NOTES.md` root.101
  节。两个 release 的 `sha256sums.txt`、18 个 `.sha256` sidecar 与全部
  18 个 APK 均已下载校验；`scripts/verify-apk.sh` 对 9 个 pre2 与 9 个
  stable APK 全部通过（包名 `com.appshub.bettbox.root`、v2 签名、cert
  SHA-256 `857b5056…1278b9`、`zipalign -P 16 4`、64 位 ELF 16 KB 对齐、
  四个 exec helper 均为 PIE 且入口非 0、slim ≤ 52428800 B）。
- `libapp.so` 已确认含 `[app/RootSwitch] start backend=`；`libmeta.so`
  普通版 tag `no_easytier,no_tailscale,no_zerotier,no_fake_tcp,with_low_memory`，
  standard tag `with_gvisor`。

root.100（未发布，并入 root.101）：上游 v1.20.5 与 v1.20.5-pre2 的
0078–0082 修复热切换 ROOT 后端顶部加载条，CI 在发布前取消，没有
release 或 tag；这些补丁与 root.101 的 0083 一起发布。

- 纠正需求：热换 ROOT 后端时顶部没有横向循环加载条；冷启动横条是
  原版自带，不应改动入口流程。
- 0080 移除 0079 的后台返回入口条（`EntryLoadingGate` 及测试）。
- 0081 移除 0078 的 `startupLoading` 包装与 `init()` 强制最少 1200 ms
  逻辑，恢复原版冷启动；保留 `LoopingLoadingBar`，让普通 `loadingProvider`
  加载状态在系统关闭动画时仍能显示循环滑动条，热重载继续用满格确定条。
- 0082 修复热换后端无反馈：`AppController.switchRootBackend()` 在调用原生
  `switchRootBackend` 前把 `loadingProvider` 置 true，`LoadingPulse` 保证
  最短可见 1200 ms 并在成功、失败或异常时都收起；成功仍刷新 IP 检测，
  写 `[app/RootSwitch] start backend=...` / `done backend=... ok=...` 日志。
- 新增 `test/state/loading_pulse_test.dart`（最短可见、耗时更长立即收起、
  异常清理）；`test/widgets/scaffold_test.dart` 覆盖普通 loading 状态显示
  循环条、桌面隐藏、热重载满格条；定向 15 项 Flutter 测试与 `dart analyze`
  全通过。
- 66 个补丁在干净 v1.20.5-pre2（`0574c713`）与 v1.20.5（`1424c808`）
  树 `git am --3way` 均通过，pre2 结果树与 rebased 树一致。

root.99（2026-12-20），tag `root.99`，上游 v1.20.5（正式版）与
v1.20.5-pre2（预发行版）：

- 新增 0079：`EntryLoadingGate` 监听 `paused`/`hidden` 后的 `resumed`，
  在 Android 缓存 Flutter engine 的应用重新进入前台时复用
  `startupLoading` 显示 1200 ms 的 `LoopingLoadingBar`；初次冷启动、
  仅 `inactive` 不触发，冷启动进行中返回不提前收起，`dispose` 清理
  timer；触发时记录 `[app/Entry] foreground bar start duration=1200ms`。
- 新增状态与组件回归测试：生命周期转移/最短可见/再次进入重新计时/
  冷启动保护，以及真实 `CommonScaffold` 顶栏后台返回出现循环条并收起；
  `dart analyze` 与定向 17 项 Flutter 测试全通过。
- 63 个补丁在干净 v1.20.5-pre2 树与 v1.20.5 树 `git am --3way` 均通过，
  对应源文件与 rebased 树一致。
- 预发行版 CI run `50567337457`（head `02b3203`）check + build 全绿，
  `02:02:14 UTC` 发布 GitHub pre-release `root-v1.20.5-pre2-r99`：
  - full `Bettbox-1.20.5-pre2-root.99-arm64-v8a.apk`，49364072 B，sha256
    `94e5215c0e828b3a7ff592142c996d2794f23b23b089f9ded0758b8d6d282c18`
  - slim `Bettbox-1.20.5-pre2-root.99-arm64-v8a-slim.apk`，49416551 B，
    sha256 `49dcb21096419dbfdd89e973af854e85e1a8d515da095ce6871162d4e0b42e0d`
  - versionName `1.20.5-pre2-root.99`，versionCode `2026121000`
  - bot5 于 2026-12-20 `02:04:09 / 02:04:12 UTC` 分别发送 full 与 slim。
- 正式版 CI run `50567346815`（head `02b3203`）check + build 全绿，
  `02:12:25 UTC` 发布 `root-v1.20.5-r99`：
  - full `Bettbox-1.20.5-root.99-arm64-v8a.apk`，49416688 B，sha256
    `c9ab981128f8e0447dc6c8d83249e523d505eff9344de0521c7a4b09d6b3e425`
  - slim `Bettbox-1.20.5-root.99-arm64-v8a-slim.apk`，49469799 B，
    sha256 `1c253728ca8d9fb90d766ab3de8473ffef22739a00522af7a4925ef2a9f25544`
  - versionName `1.20.5-root.99`，versionCode `2026121900`
  - bot5 于 2026-12-20 `02:12:57 / 02:13:00 UTC` 分别发送 full 与 slim。
- 全部产物 cert SHA-256 `857b5056…1278b9`，full/slim 均通过
  `verify-apk.sh`；`libapp.so` 含 `EntryLoadingGate`、
  `[app/Entry] foreground bar start duration=1200ms` 与
  `LoopingLoadingBar`。

root.98（2026-12-18），tag `root.98`，上游 v1.20.5（正式版）与
v1.20.5-pre2（预发行版）：

- 新增 0078：进入应用初始化阶段在移动端顶栏显示 `LoopingLoadingBar`
  横向向右循环滑动的加载条；`startupLoading` 与 `loadingProvider`
  分离，其他加载操作清零不会提前收起；启动加载最短可见 1200 ms，
  使用 `AnimationBehavior.preserve`，系统关闭动画时仍持续滑动。
- 订阅热重载仍使用 6 dp 满格确定值进度条；普通 `loadingProvider`
  加载状态也使用循环滑动条，桌面视图不显示；新增纯几何函数与组件
  测试覆盖循环方向、关闭动画、启动/结束收起、桌面隐藏与热重载条。
- 62 个补丁在干净 v1.20.5-pre2 树 `git am --3way` 通过，产物树一致；
  同一补丁栈随后由 CI 应用到 v1.20.5 正式版构建成功。
- 预发行版 CI run `50226148765`（head `0ee58b1`）check + build 全绿，
  发布 GitHub pre-release `root-v1.20.5-pre2-r98`：
  - full `Bettbox-1.20.5-pre2-root.98-arm64-v8a.apk`，49356360 B，sha256
    `5ac12dbf732ef528f939d356d9d11828527a2df1cce5f28d37e1c608ecbdab28`
  - slim `Bettbox-1.20.5-pre2-root.98-arm64-v8a-slim.apk`，49408359 B，
    sha256 `85cc8e98fe825c18514a93e0f2c445087f2dabb73d2f11648870d59e7c91e368`
  - versionName `1.20.5-pre2-root.98`，versionCode `2026120999`
  - bot5 于 2026-12-18 `14:31:14 / 14:31:19 UTC` 分别发送 full 与 slim。
- 正式版由定时 CI run `50252246884`（head `0ee58b1`）自动构建，
  `08:05:48 UTC` 发布 `root-v1.20.5-r98`：
  - full `Bettbox-1.20.5-root.98-arm64-v8a.apk`，49410788 B，sha256
    `80b466d52fd91d5f705b625aec477d2f4a81b34979ad2e5c45ec2dfece162938`
  - slim `Bettbox-1.20.5-root.98-arm64-v8a-slim.apk`，49461607 B，sha256
    `0f2d3fac2d5dde3fa5e2bc789ae829efcaf913d3ca19e4f520950a60b89ae212`
  - versionName `1.20.5-root.98`，versionCode `2026121899`
  - bot5 于 2026-12-18 `14:34:12 / 14:34:18 UTC` 分别发送 full 与 slim。
- 全部产物 cert SHA-256 `857b5056…1278b9`，full/slim 均通过
  `verify-apk.sh`。

root.97（2026-12-16），tag `root.97`：

- 订阅热重载顶部进度条改为确定值满格条（6 dp），最短可见 1200 ms，
  并输出 `[app/HotReload] start profile=...` / `done elapsed=...ms`
  日志。
- 修复 tether 启动前残留上次失败的 `root.status` 导致热点共享循环退出。
- 修复 HyperOS `ip rule show` 输出末尾带空格时 TUN2SOCKS 误判策略规则
  缺失、拒绝启动。
- helper 兼容 iptables-legacy 回读的 `--set-xmark 0x.../0x...`，
  `mark_target_matches` / `mark_token_matches` 改为数值匹配。
- 冷启动只尝试用户选中的后端，失败即停止并提示，不再自动回退；
  智能续连和看门狗仍保留回退顺序。
- CI 改为每 30 分钟检测上游 release；跟随上游新版本时只改前面的版本号，
  后面的 `root.N` 是补丁版本，保持不变。
- full `Bettbox-1.20.4-root.97-arm64-v8a.apk`，49110662 B，sha256
  `685c811387027cf89d5d3726725cf1c6753866ff1bfc43b21df351f078041d35`
- slim `Bettbox-1.20.4-root.97-arm64-v8a-slim.apk`，49161985 B，sha256
  `6e3756e718fda6b1431aba5733639e77f7f42f0b5a21074bccfa56be2c1fc13f`
- versionCode `2026120998`，cert SHA-256 `857b5056…1278b9`
- bot5 于 2026-12-16 `17:25:35 / 17:25:40 UTC` 分别发送 full 与 slim。

root.96（2026-12-16），tag `root.96`：

- 修复逐 UID 校验的误报：iptables 把 `--uid-owner N-N` 存成 min=max，
  `-S` 回读为 `--uid-owner N`；旧校验按字符串比对 `N-N`，导致 DNS
  DNAT、TCP REDIRECT、TUN capture 全部被判缺失，所有 iptables 后端
  拒绝启动。改为数值区间比较（`uid_owner_matches`），四处校验统一复用。
- 修复 TPROXY 与 tether 校验的选项顺序误报：HyperOS 在 `--on-port`
  后补 `--on-ip 0.0.0.0`，并把 `-i`/`-d` 回读顺序交换；旧校验按固定
  子串比对，TPROXY PREROUTING、tether mangle、tether INPUT DROP 被
  误判缺失。新增 `rule_arg_matches` 分词匹配，三处校验统一复用。
- 新增主机回归：fake iptables 的 `-S` 按真实内核归一化单 UID 区间、
  补 `--on-ip`、交换 `-i`/`-d`；旧 helper 失败、新 helper 通过。
- full `Bettbox-1.20.4-root.96-arm64-v8a.apk`，49169754 B，sha256
  `706854247b6ba9bd3d7a23ff8c29df8129bfef596656ee7fafc66023fbba25d9`
- slim `Bettbox-1.20.4-root.96-arm64-v8a-slim.apk`，49223425 B，sha256
  `f97dc6742c836d14c60452f3ef54298fc95a5622c5a2a47a9a790a0d4e5b0d1e`
- versionCode `2026120997`，cert SHA-256 `857b5056…1278b9`
- bot5 于 2026-12-16 `04:45:50 / 04:45:52 UTC` 分别发送 full 与 slim。

root.95（2026-12-15），tag `root.95`：

- 热重载顶部进度条（0044）加最短可见时长 800 ms：从订阅选择弹窗
  切换时，弹窗退场动画期间切换若已完成，进度条仍会显示到弹窗关闭
  之后，不再一闪而过或完全看不到。
- 新增 0074；干净 v1.20.4 树 `git am` 58 个补丁通过；helper 未改动。
- full `Bettbox-1.20.4-root.95-arm64-v8a.apk`，49169162 B，sha256
  `6eb446928ac90bf41c8ee9ee71934ccbf27e66ea86a377786196e5c6483c5a53`
- slim `Bettbox-1.20.4-root.95-arm64-v8a-slim.apk`，49219329 B，sha256
  `f910bc278cc7d3bc563e428c1f06f54c21552a27707e00fb62293bb0861ebfa4`
- versionCode `2026120996`，cert SHA-256 `857b5056…1278b9`
- bot5 于 2026-12-15 16:41:15 / 16:41:19 UTC 分别发送 full 与 slim。
root.94（2026-12-15），tag `root.94`：

- TPROXY 的策略路由不再只信 `ip rule add` / `ip route add` 的退出码：
  两者都是 netlink 写，部分 `ip` 构建会以 0 接受却从不落地。缺 rule 时
  capture 表不会被选中，缺 route 时被 MARK 的包没有到 lo 的默认路由；
  两种情况下 hev 都报告 ready，透明监听器收不到任何包。现在每个 family
  安装后读 `ip rule show` 核对 pref + fwmark + lookup table，并读
  `ip route show default table 1088` 要求 `local default dev lo`；缺失时
  点名 family 与 missing 掩码（0x1=rule，0x2=route）并拒绝启动。
- 新增 `tproxyrule4/6` / `tproxyroute4/6` 场景主机回归；root.93 helper
  在四个新场景上全部误接受。
- 镜像仓因账号轮换由 `Hi0721yep/bettbox-root` 迁到
  `rt3344/bettbox-root`；Workflow、签名 key 与产物名不变。
- full `Bettbox-1.20.4-root.94-arm64-v8a.apk`，49169070 B，sha256
  `f21a1c2e4b79506d625c793afc4c5255dd912242c6e898b9326ed45dd58bfa18`
- slim `Bettbox-1.20.4-root.94-arm64-v8a-slim.apk`，49219329 B，sha256
  `86c85ccb1c694f9b77b153d310a8e06b8689509c55e182f4b0a61c4a4d4d31c3`
- versionCode `2026120995`，cert SHA-256 `857b5056…1278b9`
- bot5 于 2026-12-15 16:29 UTC 分别发送 full 与 slim。
root.93（2026-12-15），tag `root.93`：

- tether（热点/USB 共享）的 MAC 旁路不再只信 `add_tether_mac_bypass()`
  的写入数量：它忽略 iptables 退出码，也从不回读链。旁路 RETURN 被以 0
  接受却静默丢弃时语义反转——allow 模式把未列出的客户端送进代理，deny
  模式代理本应旁路的客户端。现在每个 family 的 mangle 链与 DNS nat 链各
  一次 `iptables -S` 读完整链：allow 模式要求否定 RETURN 覆盖每个 MAC，
  deny 模式要求每个 MAC 都有独立且未否定的 RETURN；缺失时点名 family、
  chain 与 MAC 并拒绝启动。
- 新增 `tethermacdeny` / `tethermacallow` 场景主机回归；root.92 helper 在
  新断言上失败；iptables stub 支持按模式与 MAC 静默丢弃旁路规则。
- 构建仓迁移：`Good-Day857` 账号被 GitHub 封禁后，公开仓重建为
  `Hi0721yep/bettbox-root`，沿用同一个 debug 签名 key（cert 不变）。
- full `Bettbox-1.20.4-root.93-arm64-v8a.apk`，49085082 B，sha256
  `51bdb8f8d28296107dbbfd0ea95bd7fb6a3764d8500bffe5dbbbe89dd0c05d4c`
- slim `Bettbox-1.20.4-root.93-arm64-v8a-slim.apk`，49137409 B，sha256
  `6950b1ed1526ad9c82a001e283244d65c87a8ac3b7b5a5ee4f3818e7ea4b273a`
- versionCode `2026120994`，cert SHA-256 `857b5056…1278b9`
- bot5 于 2026-12-15 16:09 UTC 分别发送 full 与 slim。
root.92（2026-12-14），tag `root.92`：

- TPROXY 的 PREROUTING 目标链不再只探测 IPv4 TCP 与 IPv6 UDP：IPv4 UDP
  规则承载所有被 MARK 的代理 UDP（含 DNS 兜底路径），若被以 0 接受却
  静默丢弃，策略路由仍把包送到 lo，但没有 socket 接管，流量被黑洞而后端
  报告 ready；IPv6 TCP 规则缺失同样不可见。现在用一次
  `iptables -t mangle -S BETTBOX_TPROXY_PRE` 读取整链，要求 tcp/udp 两个
  协议都有 mark + TPROXY 目标；缺失时点名 family 与 missing 掩码并拒绝
  启动。
- 新增 `tproxypre4udp` / `tproxypre6tcp` 场景主机回归；root.91 helper 在
  新断言上失败；iptables stub 支持按 family/协议静默丢弃目标规则。
- full `Bettbox-1.20.4-root.92-arm64-v8a.apk`，49084590 B，sha256
  `ecfb25f4da3aaeb2eddf8debbd9f1fdf018c102dbc396d504a5bd76d3c870cf4`
- slim `Bettbox-1.20.4-root.92-arm64-v8a-slim.apk`，49137409 B，sha256
  `4033beb55f8dfa236848563900208f8309c0955d00182b5b13b16eb54661401b`
- versionCode `2026120993`，cert SHA-256 `857b5056…1278b9`
- bot5 于 2026-12-14 23:58 UTC 分别发送 full 与 slim。
root.91（2026-12-14），tag `root.91`：

- tether（热点/USB 共享）不再只探测第一个接口模式：后续模式
  （swlan+/softap+/rndis+/usb+/...）的通用 TCP/UDP TPROXY、DNS
  RETURN / 兜底 TPROXY，以及 DNS guard 的 DNAT、INPUT ACCEPT、回环
  DROP 被以 0 接受却静默丢弃时，原探测仍然通过，那些接口下的客户端会
  绕过代理、明文解析 DNS，或访问 127.0.0.0/8 的其他服务。现在分别用
  一次 `iptables -t mangle -S BETTBOX_TETHER`、`-t nat -S
  BETTBOX_TETHER_DNS`、`-t filter -S BETTBOX_TETHER_IN` 读取整链，按
  `-i` 逐模式核对全部必需规则；缺失时点名接口与 missing 掩码并拒绝
  启动 tether 后端。
- 新增 `tethertcp4range` / `tetherudp6range` / `tetherdns4range` /
  `tetherdns6range` / `tetherdnatrange` / `tetherinputrange` /
  `tetherdroprange` 场景主机回归；root.90 helper 在新断言上失败；
  iptables stub 支持按接口/协议静默丢弃这些规则。
- full `Bettbox-1.20.4-root.91-arm64-v8a.apk`，49084558 B，sha256
  `912372395560acaae1be39e17a439fe408f35464c1d6458a9ce76181bc64d767`
- slim `Bettbox-1.20.4-root.91-arm64-v8a-slim.apk`，49137409 B，sha256
  `79686663fdefb7371ed8dbea608de80e3ebad431ba220250fc8f802051cafd21`
- versionCode `2026120992`，cert SHA-256 `857b5056…1278b9`
- bot5 于 2026-12-14 23:21:28（full）/ 23:21:22（slim）UTC 分别发送 full 与 slim。
root.90（2026-12-14），tag `root.90`：

- TPROXY 的 IPv6 TCP 守卫不再只探测第一个捕获区间：逐条回退会为每个
  区间单独调用 ip6tables；后一个区间的通用 TCP REJECT 或 TCP/53 REJECT
  （IPv6 DNS DNAT 不可用时）被以 0 接受却静默丢弃时，首个区间的探测仍然
  通过，该应用的 IPv6 TCP 会走物理网络、完全绕过代理，TCP/53 还会明文
  解析。现在用一次 `ip6tables -t filter -S BETTBOX_TPROXY6` 读取链，
  要求每个区间都有通用 TCP REJECT，且在无 IPv6 DNS DNAT 时还有
  TCP/53 REJECT；缺失时点名区间与 missing 掩码并拒绝启动。
- 新增 `tproxy6rejectrange` / `tproxy6dnsrange` 场景主机回归；root.89
  helper 在新断言上失败；iptables stub 支持按区间静默丢弃这两类 REJECT。
- full `Bettbox-1.20.4-root.90-arm64-v8a.apk`，49082926 B，sha256
  `f68fd2e56b024fc6cfa1910a0dcd1b3a110a82ecc609b005ce6787cf39054a11`
- slim `Bettbox-1.20.4-root.90-arm64-v8a-slim.apk`，49133313 B，sha256
  `9a7f4c5da9919aa2ca0cb4e777aad7c01fa8125076d7bbe11bde67add1b505bd`
- versionCode `2026120991`，cert SHA-256 `857b5056…1278b9`
- bot5 于 2026-12-14 22:57:17 / 22:57:23 UTC 分别发送 full 与 slim。

root.89（2026-12-14），tag `root.89`：

- TPROXY 主路径的 per-UID UDP MARK 不再只探测 IPv4 的第一个捕获区间，
  IPv6 的 MARK 也不再完全不验：逐条回退会为每个区间单独调用 iptables；
  后一个区间的 MARK 被以 0 接受却静默丢弃时，首个区间的探测仍然通过，
  该应用的 UDP 不进透明监听器；IPv6 缺失时直接绕过代理。现在用一次
  `iptables -t mangle -S BETTBOX_TPROXY` 读取链，对 IPv4 与 IPv6 都要求
  每个区间都有主 UDP MARK（拒绝任何带 `--dport` 的行，避免把 DNS 兜底
  规则误当主规则）；缺失时点名 family/chain/range 并拒绝启动。
- 新增 `tproxyudprange` / `tproxyudp6range` 场景主机回归；root.88 helper
  在新断言上失败；iptables stub 支持按区间静默丢弃无 dport 的 MARK。
- full `Bettbox-1.20.4-root.89-arm64-v8a.apk`，49083322 B，sha256
  `8567066e1934c31ea053509c65dfc8cdf2f99227ee60f41a3f9a529203b59f02`
- slim `Bettbox-1.20.4-root.89-arm64-v8a-slim.apk`，49137409 B，sha256
  `1240e4afbd814660d33684eae8ed4f12b94103dd99c875a2eb89bdc2b4df821a`
- versionCode `2026120990`，cert SHA-256 `857b5056…1278b9`
- bot5 于 2026-12-14 22:44:04 / 22:44:10 UTC 分别发送 full 与 slim。

root.88（2026-12-14），tag `root.88`：

- TPROXY 在 DNS DNAT 不可用时安装的兜底 MARK 不再只探测第一个捕获区间：
  逐条回退会为每个区间单独调用 iptables；后一个区间的 MARK 被以 0 接受却
  静默丢弃时，首个区间的探测仍然通过，该区间应用的 :53 会先命中 LAN
  RETURN，走物理网络明文发出。现在用一次 `iptables -t mangle -S
  BETTBOX_TPROXY` 读取链，要求每个区间都有 `-p udp --dport 53 ...
  -j MARK --set-mark 0x4b42`，缺失时点名区间并拒绝启动；IPv4 与 IPv6
  兜底 MARK 都覆盖。
- 新增 `tproxydnsrange` 场景主机回归；root.87 helper 在新断言上失败；
  iptables stub 支持按区间静默丢弃 MARK。
- full `Bettbox-1.20.4-root.88-arm64-v8a.apk`，49083302 B，sha256
  `f749b1951db0e9fc98670e9222a7e576871457f6a3b5a4f5128c4bdde39f53a5`
- slim `Bettbox-1.20.4-root.88-arm64-v8a-slim.apk`，49137409 B，sha256
  `4a18fba93cf9ad13d45fab4c30d66c3b57b6af8327ca16eb55817940efe11e98`
- versionCode `2026120989`，cert SHA-256 `857b5056…1278b9`
- bot5 于 2026-12-14 22:32:46 / 22:32:52 UTC 分别发送 full 与 slim。

root.87（2026-12-14），tag `root.87`：

- nat 链 `BETTBOX_REDIR` 的 TCP REDIRECT 不再只探测第一个捕获区间：
  逐条回退会为每个区间单独调用 iptables；后一个区间的 REDIRECT 被以 0
  接受却静默丢弃时，首个区间的探测仍然通过，该应用的 TCP 直接走物理
  网络，完全绕过代理。现在用一次 `iptables -t nat -S BETTBOX_REDIR`
  读取链，要求每个区间都有 `-j REDIRECT --to-ports <端口>`，缺失时
  点名区间并拒绝启动；纯 REDIRECT 与 hybrid/TPROXY 的 IPv4 TCP 半边
  都覆盖。
- 新增 `redirtcprange` 场景主机回归；root.86 helper 在新断言上失败；
  iptables stub 支持按区间静默丢弃 REDIRECT。
- full `Bettbox-1.20.4-root.87-arm64-v8a.apk`，49082946 B，sha256
  `4e368a63e314525bc445b655e543724b7fd75125159929896aeb37b379b6a620`
- slim `Bettbox-1.20.4-root.87-arm64-v8a-slim.apk`，49133313 B，sha256
  `9860332ff4069a21a208133818d27c7d349849148d27dd23e6f8dbb5c6af0e35`
- versionCode `2026120988`，cert SHA-256 `857b5056…1278b9`
- bot5 于 2026-12-14 22:15:35 / 22:15:41 UTC 分别发送 full 与 slim。

root.86（2026-12-14），tag `root.86`：

- 纯 REDIRECT 的 QUIC（UDP/443）拒绝链与 IPv6 守卫不再只探测第一个
  捕获区间：批量安装是事务性的，而 `iptables-restore` 不可用时的逐条
  回退会为每个区间单独调用 iptables；后一个区间被以 0 接受却静默丢弃
  时，首个区间的探测仍然通过，该区间的 QUIC 或 IPv6 流量直接走物理
  网络离开设备。现在用一次 `iptables -t filter -S <chain>` 读取链，
  要求每个区间都有 UDP/443 REJECT（DNS DNAT 不可用时还有 UDP/53），
  IPv6 守卫则要求通用 TCP、UDP/443、UDP/53、TCP/53 REJECT；缺失时
  点名区间与掩码并拒绝启动。
- 新增 `redirquicrange` / `redir6rejectrange` 场景主机回归；root.85
  helper 在新断言上分别失败；iptables stub 支持 filter 表 `-S` 回放与
  按区间静默丢弃。
- full `Bettbox-1.20.4-root.86-arm64-v8a.apk`，49082470 B，sha256
  `736b3aad14c2dee2c490f9b90269f63b59941998cf09b3978850f674c245cad6`
- slim `Bettbox-1.20.4-root.86-arm64-v8a-slim.apk`，49133313 B，sha256
  `593fec09e7079b6f010aa9e780b0364ae07f2739aabe6a95d5f324f7656887d8`
- versionCode `2026120987`，cert SHA-256 `857b5056…1278b9`
- bot5 于 2026-12-14 21:58:29 / 21:58:36 UTC 分别发送 full 与 slim。

root.85（2026-12-14），tag `root.85`：

- TUN (ROOT)、TPROXY/REDIRECT 与 TUN2SOCKS 安装 DNS DNAT 后不再只探测
  第一个捕获区间：批量安装是事务性的，而 `iptables-restore` 不可用时的
  逐条回退会为每个区间单独调用 iptables；后一个区间被以 0 接受却静默
  丢弃时，首个区间的探测仍然通过，后面的捕获应用继续把 `:53` 发给物理
  网络，明文泄漏。现在用一次 `iptables -t nat -S <chain>` 读取整条链，
  要求每个区间的 UDP 与 TCP DNAT 都存在，缺失时点名区间并拒绝启动 /
  安装 UDP/53 QUIC 拒绝回退。
- 新增 `partial silent dnats`、`tunnatpartial`、`redirnatpartial` 场景主机
  回归（TUN helper 与 `tun2socks.sh` 两侧）；root.84 helper 与脚本在新
  断言上分别失败；24 区间的批量路径仍只增加一次内核调用。
- full `Bettbox-1.20.4-root.85-arm64-v8a.apk`，49082274 B，sha256
  `9222fb8751b34de1c9356d7d679f980d3ebe9f16de27d17301630599430856c6`
- slim `Bettbox-1.20.4-root.85-arm64-v8a-slim.apk`，49133313 B，sha256
  `e1c0b989c411cb823fe899f8a6a46c81dd157a82f8dd563aba0fba997e62c8fa`
- versionCode `2026120986`，cert SHA-256 `857b5056…1278b9`
- bot5 于 2026-12-14 21:32:12 / 21:32:21 UTC 分别发送 full 与 slim。

root.84（2026-12-14），tag `root.84`：

- TUN (ROOT)、TPROXY/REDIRECT 与 TUN2SOCKS 在安装捕获策略规则后，用
  `ip rule show` / `ip -6 rule show` 统计 `uidrange ... lookup 100`
  行数：`ip rule add` 返回 0 但规则未进内核时，捕获表永远不会被选中，
  捕获 UID 继续走 netd 的物理默认路由，两个后端都拒绝启动并由捕获策略
  回退。
- 新增 `rulesilent` / `rulesilent4` / `blockrules4` / `blockrules6` 场景
  主机回归（TUN helper 与 `tun2socks.sh` 两侧）；root.83 helper 与脚本
  在新断言上分别失败。
- full `Bettbox-1.20.4-root.84-arm64-v8a.apk`，49082126 B，sha256
  `913888077dfcd926baebbccff347d665686d4f2efcc73038bb6cf2166a08e9e1`
- slim `Bettbox-1.20.4-root.84-arm64-v8a-slim.apk`，49133313 B，sha256
  `bd35fccb92be1b8261bfd56eab3a1f1410142f3983f9011b056d8e484c42f26c`
- versionCode `2026120985`，cert SHA-256 `857b5056…1278b9`
- bot5 于 2026-12-14 21:17:37 / 21:17:43 UTC 分别发送 full 与 slim。

root.83（2026-12-14），tag `root.83`：

- TUN (ROOT) 与 TUN2SOCKS 在安装捕获默认路由之外，再用
  `ip [-6] route show default table 100` 复核 IPv4 默认路由：`route
  replace` 返回 0 但路由被静默丢弃时，捕获 UID 的 IPv4 流量会落回
  netd 的物理默认路由，两个后端都拒绝启动并由捕获策略回退。
- 新增 `block4fail` / `tunblock4` 场景主机回归（TUN helper 与
  `tun2socks.sh` 两侧）；root.82 helper 与脚本在新断言上分别失败。
- full `Bettbox-1.20.4-root.83-arm64-v8a.apk`，49081602 B，sha256
  `8138bbbcaf56db5bc4caf885b25406a0a16ea3884b5ae54deb7c10007da2c1eb`
- slim `Bettbox-1.20.4-root.83-arm64-v8a-slim.apk`，49133313 B，sha256
  `45076fa65599a840da190f3d845cd2c11d4541ae069d671c80cf4ffddd300cf4`
- versionCode `2026120984`，cert SHA-256 `857b5056…1278b9`
- bot5 于 2026-12-14 20:56:06 / 20:56:00 UTC 分别发送 full 与 slim。

root.82（2026-12-14），tag `root.82`：

- TUN (ROOT) 与 TUN2SOCKS 在安装 IPv6 捕获默认路由后用
  `ip -6 route show default table 100` 复核内核状态：隧道路径必须包含
  `dev <tun>`，黑洞路径必须是 `unreachable`；`route replace` 返回 0
  但路由被静默丢弃时不再写 ready/启动，由捕获策略回退下一后端；否则
  table 100 无默认路由，捕获 UID 会继续走 netd 的物理 IPv6 默认路由。
- 新增 `blockfail` 场景主机回归（TUN helper 与 `tun2socks.sh` 两侧）；
  root.81 helper 与脚本在新断言上分别失败。
- full `Bettbox-1.20.4-root.82-arm64-v8a.apk`，49081442 B，sha256
  `6a6dfa7e29c46a6404737d9131efe327a968b48f851856a153e6054db3007361`
- slim `Bettbox-1.20.4-root.82-arm64-v8a-slim.apk`，49133313 B，sha256
  `e64633c17616c66ecd6ec8e07546c462671a27daa01b43d6631aaf758d27250a`
- versionCode `2026120983`，cert SHA-256 `857b5056…1278b9`
- bot5 于 2026-12-14 20:37:50 / 20:37:56 UTC 分别发送 full 与 slim。

root.81（2026-12-14），tag `root.81`：

- TUN (ROOT) 与 TUN2SOCKS 在 IPv6 捕获路由之外再校验 per-UID
  `ip -6 rule ... uidrange`：批量与逐条回退都失败时不再写 ready/启动，
  由捕获策略回退下一后端；否则选中的应用 UID 会落回 netd 的物理 IPv6
  默认路由，绕过隧道。
- 新增 `rules` 场景主机回归（TUN helper 与 `tun2socks.sh` 两侧）；
  root.80 helper 与脚本在新断言上分别失败。
- full `Bettbox-1.20.4-root.81-arm64-v8a.apk`，49080910 B，sha256
  `fee413c2b421d8d13914a6f08bcd76ad01262994db1d81e589e9fb5e8d1e6102`
- slim `Bettbox-1.20.4-root.81-arm64-v8a-slim.apk`，49133313 B，sha256
  `e5a832cdb29f4a661cfa5f890e74f17b90dfdacea6ddce68a09688bd07df4639`
- versionCode `2026120982`，cert SHA-256 `857b5056…1278b9`
- bot5 于 2026-12-14 20:23:32 / 20:23:38 UTC 分别发送 full 与 slim。

root.80（2026-12-14），tag `root.80`：

- TUN (ROOT) 与 TUN2SOCKS 在 fake-DNS `:53` DNAT 之外再校验 nat OUTPUT 的
  链挂接：跳转被 iptables 以 0 接受却静默丢弃时，链里规则齐全但查询永远
  不进入劫持链；两个后端现在都拒绝写 ready/启动，由捕获策略回退下一后端。
- 新增 `tunnohook`、`silent hooks`/`up silent hooks` 主机回归与
  `test-root-dns6` stub 的挂接探测应答；root.79 helper 与脚本在新断言上
  分别失败。
- full `Bettbox-1.20.4-root.80-arm64-v8a.apk`，49080850 B，sha256
  `f57cef95c0ce83cdd2d2fe62445fb66dd1ec69fe95325855853bf5b9f41b7694`
- slim `Bettbox-1.20.4-root.80-arm64-v8a-slim.apk`，49133313 B，sha256
  `552251e53c2fa9c120e1d59cc88bb82a2db20985ffd4d94be4bbf98f11affbd9`
- versionCode `2026120981`，cert SHA-256 `857b5056…1278b9`
- bot5 于 2026-12-14 20:09:41 / 20:09:47 UTC 分别发送 full 与 slim。

root.79（2026-12-14），tag `root.79`：

- TUN (ROOT) 检查两族 fake-DNS `:53` DNAT 的内核 `-C` 结果，任一缺失时
  helper 在写 ready 文件前失败退出，由捕获策略回退下一后端，避免 fake-IP
  失效后查询经 LAN 绕过路径明文直连。
- TUN2SOCKS 对首个捕获区间做 UDP/TCP `-C` 复核，规则未真正进内核时
  `do_up` 拒绝启动；访问列表为空仍可启动，只记录 fake-IP 不可用。
- 新增 `tunok`/`tunsilentnat`、`silent dnats`/`up silent dnats`/
  `up complete dnats` 主机回归；root.78 helper（恒返回 true）与脚本在新
  断言上分别失败。
- full `Bettbox-1.20.4-root.79-arm64-v8a.apk`，49080670 B，sha256
  `b45279af4a3fe600aa91a884f9eb1d6389dad025e223a7a776eca5cacd44ff00`
- slim `Bettbox-1.20.4-root.79-arm64-v8a-slim.apk`，49133313 B，sha256
  `6e07698e29b7ab26758e6fe73a3d234c2a764109d72b8f902ff5b9f835eedb19`
- versionCode `2026120980`，cert SHA-256 `857b5056…1278b9`
- bot5 于 2026-12-14 19:39:17 / 19:39:21 UTC 分别发送 slim 与 full。

root.78（2026-12-14），tag `root.78`：

- 补齐纯 REDIRECT 的 IPv6 TCP/53 失效保护：`BETTBOX_REDIR6` 在 LAN
  RETURN 前按 UID REJECT TCP/53，并用 `-C` 校验规则确实进入内核，避免
  UDP/53 被拒后解析器的 TCP 重试经 `fe80::/10`/`fc00::/7` 明文直连；
  局域网其他 TCP 服务与 UDP/443 仍直连。
- 新增 `redir6dns6silent` 主机回归与 REDIR6 顺序/规则计数断言，
  root.77 helper 在新断言上失败。
- full `Bettbox-1.20.4-root.78-arm64-v8a.apk`，49080238 B，sha256
  `745e20b79ebeec7e491adb6ff9b1928c64e8de83db9bf0a95d943172bc83ff9a`
- slim `Bettbox-1.20.4-root.78-arm64-v8a-slim.apk`，49133313 B，sha256
  `7eb91be704824f9d22cc2f0918a4610563255dc47d76c7708fe6c8a3762ba92f`
- versionCode `2026120979`，cert SHA-256 `857b5056…1278b9`

root.77（2026-12-14），tag `root.77`：

- 修复 IPv6 filter guard 的 DNS 顺序：`BETTBOX_REDIR6` 先按 UID REJECT
  UDP/53，再放行 `fe80::/10` 与 `fc00::/7`；TPROXY/hybrid 在缺少 IPv6
  DNS DNAT 时先 REJECT 按 UID 的 TCP/53，并用 `-C` 校验规则确实进入内核，
  避免被 LAN RETURN 放行明文解析。局域网 TCP 服务与 UDP/443 仍直连。
- 新增 `redir6ok`、`tproxy6nodns`、`tproxy6dnssilent` 主机回归与
  `-C` 顺序断言，root.76 helper 在新断言上失败。
- full `Bettbox-1.20.4-root.77-arm64-v8a.apk`，49080270 B，sha256
  `f3c07c451c6a2801410cffbbaac6cdf51181a0fdd35a8831b47df5f39b9d530a`
- slim `Bettbox-1.20.4-root.77-arm64-v8a-slim.apk`，49133313 B，sha256
  `9f7d57d45c03a0d6f551e3b2e8880916c54d5aef4c5210fe67898ee7d71ba374`
- versionCode `2026120978`，cert SHA-256 `857b5056…1278b9`

root.76（2026-12-14），tag `root.76`：

- 补上 root.75 DNS 回退规则的内核校验：TPROXY 的回退 MARK 与 tether 的
  IPv4/IPv6 回退 TPROXY 均用 `-C` 确认规则真正存在于内核；iptables 返回
  0 但规则缺失时拒绝启动，避免 LAN RETURN 再次把发往路由器的 `:53`
  明文放行。
- 新增 `tproxysilentdns`、`tethersilentdns`、`tetherdns6silent` 主机
  回归；stub 模拟静默丢弃规则，root.75 helper 在新断言上失败。
- full `Bettbox-1.20.4-root.76-arm64-v8a.apk`，49079110 B，sha256
  `f64fa8bbcaeafaf3d3fa5faa51e5f3dbc45b8371ed876acf97caa14fa38f92db`
- slim `Bettbox-1.20.4-root.76-arm64-v8a-slim.apk`，49129217 B，sha256
  `9a04177cd00cb15cdb550288922ef6514a448f0c233701ebcd81bcbd3290932e`
- versionCode `2026120977`，cert SHA-256 `857b5056…1278b9`

root.75（2026-12-14），tag `root.75`：

- 修复 root.73 的 DNS 顺序回归：核心 DNS 监听不可用（或缺少 ip6tables
  nat 表）时，LAN RETURN 会遮住 DNS 失效保护，发往路由器的 `:53` 以
  明文直连。REDIRECT 现在先按 UID REJECT UDP/53 再放行 LAN；TPROXY 与
  tether 先 MARK/TPROXY DNS 再放行 LAN；局域网 UDP/443 仍直连。
- 新增 `tetherdnsdown` 主机回归；allow/nonat/nodns/redirnodns 增加
  DNS 规则先于 LAN RETURN 的顺序断言，root.74 helper 在新断言上失败。
- full `Bettbox-1.20.4-root.75-arm64-v8a.apk`，49078570 B，sha256
  `fa4ad08637e7c834f138b05557c8b3e4edf5b898bdb4e0f693dfb0fa5c203fc1`
- slim `Bettbox-1.20.4-root.75-arm64-v8a-slim.apk`，49129217 B，sha256
  `c9e899b4bf3120c60e5a7c82b608b439e8a34c4724e40269fc743057966bda38`
- versionCode `2026120976`，cert SHA-256 `857b5056…1278b9`

root.74（2026-12-14），tag `root.74`：

- 修复 root.73 的顺序回归：REDIRECT/hybrid 的 nat 链先装 LAN RETURN，
  导致发往路由器等局域网 DNS 的 `:53` 绕过核心 fake-IP/域名规则；现在
  DNS DNAT 先行，LAN RETURN 紧随其后，TCP REDIRECT 仍在最后。
- `add_lan_returns()` 支持批内排队；新增主机回归断言 DNS DNAT 早于
  LAN RETURN，root.73 helper 在该断言上失败。
- full `Bettbox-1.20.4-root.74-arm64-v8a.apk`，49077958 B，sha256
  `30e2dac04c4ba7c76be7b62097a0ce30fea7878db76c8b214086a4d232e33c91`
- slim `Bettbox-1.20.4-root.74-arm64-v8a-slim.apk`，49129217 B，sha256
  `465e2b36a429978a23b032128eb0e2cfd58efdb05b6985cf8a1a50f4fa22c8b7`
- versionCode `2026120975`，cert SHA-256 `857b5056…1278b9`

root.73（2026-12-14），tag `root.73`：

- 六个 ROOT 后端统一放行局域网/链路本地目标：RFC1918、CGNAT、回环、
  链路本地、组播与保留 IPv4，以及 `::1/128`、`fe80::/10`、`fc00::/7`、
  `ff00::/8`。被选中代理的 App 访问同一 Wi-Fi 下的 NAS、打印机、路由器、
  投屏或 Tailscale 节点仍走本地网络，不再被送进核心。
- TUN 用 throw 路由；REDIRECT、QUIC 拒绝链、TPROXY 与 tether 在各自的
  代理规则之前 `RETURN`；BPF2SOCKS 写入原生 `bypassPrivateCidrsV4/V6`。
- `test-root-access` 新增每条 LAN RETURN 的存在与顺序断言，并校验
  BPF2SOCKS JSON；`test-rule-batching` 的固定直调上限从 40 调到 48。
- full `Bettbox-1.20.4-root.73-arm64-v8a.apk`，49077846 B，sha256
  `19727968fefe12380778a88d28a8cff565e1abe31c710d9e59eb6f55e2479b09`
- slim `Bettbox-1.20.4-root.73-arm64-v8a-slim.apk`，49129217 B，sha256
  `a9254a3109d299b9ec4a682ba7f263f74ed34c94f26b87a2d1f20fca93144950`
- versionCode `2026120974`，cert SHA-256 `857b5056…1278b9`

root.72（2026-12-14），tag `root.72`：

- 恢复 root.42 的订阅热重载顶部进度条（0044）：切换订阅热重载时应用栏
  顶部重新显示横向 `LinearProgressIndicator`，覆盖配置应用、关闭旧连接、
  清 fake-IP/DNS 缓存；失败恢复原订阅并提示。
- root.59 清理时删除的 0044 是唯一恢复项，0046、0048–0062 仍不恢复。
- full `Bettbox-1.20.4-root.72-arm64-v8a.apk`，49077566 B，sha256
  `307b1147e7f40c07e439cddc037a658ce69347370070bbadbb1fc9fc1e478a04`
- slim `Bettbox-1.20.4-root.72-arm64-v8a-slim.apk`，49129217 B，sha256
  `f581b50bff416372b4bec6b05e9f2386dee2445b523dfb38f00d159a4874c0e9`
- versionCode `2026120973`，cert SHA-256 `857b5056…1278b9`

root.71（2026-12-14），tag `root.71`：

- IPv4-only 主机上 IPv6 guard 只装了一半就校验失败时，启动前拆掉
  `BETTBOX_REDIR6` hook 与整条链，不再把残链留给后续网络；若之后获得
  IPv6，不会出现只拒绝部分族、其余直连的泄漏。
- `test-root-access` 新增 `redir6partial`/`redir6partial6`，并断言
  `-D/-X` 早于最终 IPv4 REDIRECT 内核校验；root.70 helper 在顺序断言上
  失败。
- full `Bettbox-1.20.4-root.71-arm64-v8a.apk`，49076938 B，sha256
  `8250a1e752f0cd16a245be8143627e56a7d44174db26d3d3b2644845240b25c4`
- slim `Bettbox-1.20.4-root.71-arm64-v8a-slim.apk`，49129217 B，sha256
  `942a85d49b27560233f2fc8c278d96bef1ec238011d62c5014b6b97e992b31f4`
- versionCode `2026120972`，cert SHA-256 `857b5056…1278b9`

root.70（2026-12-14），tag `root.70`：

- 纯 REDIRECT 的 IPv6 guard 在存在全局 IPv6 地址时安装或校验失败，不再
  带着 IPv4-only 规则继续启动：拒绝启动并回退 TUN2SOCKS，避免捕获应用的
  IPv6 TCP/QUIC/DNS 直连；只有 `fe80::` 链路本地地址的 IPv4-only 网络仍
  按 best-effort 启动。
- guard 的内核校验补上 UDP/53 `REJECT`；`test-root-access` 新增
  `redir6guardfail`/`redir6guardfail4`，root.69 helper 在拒绝用例上失败。
- full `Bettbox-1.20.4-root.70-arm64-v8a.apk`，49076862 B，sha256
  `b6eb66778e627e1e833375bc3c35cd72c11489f354c9003689a4ab6782e26a91`
- slim `Bettbox-1.20.4-root.70-arm64-v8a-slim.apk`，49129217 B，sha256
  `a11a5dcac731790d73ef0ac1857471ffa747cc7e65e56beb98f5954929963484`
- versionCode `2026120971`，cert SHA-256 `857b5056…1278b9`
- bot5 于 2026-12-14 15:56:31 / 15:56:33 UTC 分别发送 full 与 slim。

root.69（2026-12-14），tag `root.69`：

- 纯 REDIRECT 的 UDP/443 QUIC 拒绝链建立或内核校验失败时，不再带病启动：
  存在捕获区间即拒绝启动并回退 TUN2SOCKS，避免浏览器 QUIC 绕过隧道。
- TPROXY/hybrid 的 IPv6 TCP guard 无法安装或校验时同样拒绝启动，避免
  捕获应用的 IPv6 TCP 直连；无捕获 UID 时仍只记录日志。
- `test-root-access` 新增 `redirquicfail`/`tproxy6guardfail` 场景，root.68
  helper 两条都失败。
- full `Bettbox-1.20.4-root.69-arm64-v8a.apk`，49076570 B，sha256
  `ce9db13f03c7e46199adab4fe1714bd0301759a1b207c706b3cbd8be5aa68924`
- slim `Bettbox-1.20.4-root.69-arm64-v8a-slim.apk`，49129217 B，sha256
  `d159b0ae4972fbdb9ee2c4dcd053bbb32675ab14e0f3a958bf500045dae20766`
- versionCode `2026120970`，cert SHA-256 `857b5056…1278b9`
- bot5 于 2026-12-14 15:27:51 / 15:28:01 UTC 分别发送 full 与 slim。

root.68（2026-12-14），tag `root.68`：

- DNS DNAT 不再只信 iptables 退出码：REDIRECT、TPROXY/hybrid 与热点链在
  写入后对第一个捕获区间做内核 `-C` 校验；命令返回成功但规则不存在时，
  纯 REDIRECT 安装 UDP/53 `REJECT`（仍失败则回退 TUN2SOCKS），
  TPROXY/hybrid 不再 `RETURN` :53 而是留在捕获链内由 hev 代理解析，
  热点后端拒绝启动，避免客户端 DNS 直连。
- `test-root-access` 新增 `redirsilentnat`/`tproxysilentnat`/
  `tethersilentnat` 静默丢 DNAT 场景；root.67 helper 在
  `redirsilentnat` 上失败。
- full `Bettbox-1.20.4-root.68-arm64-v8a.apk`，49076414 B，sha256
  `10907f386cd13051ba1d6a4859b662c15a1eddeb8f6953b0d6f40dec83d21b3b`
- slim `Bettbox-1.20.4-root.68-arm64-v8a-slim.apk`，49129217 B，sha256
  `d606fc135003ba5ee1ba90b28f7fc0730123cc483c7fa1d89840063540ded422`
- versionCode `2026120969`，cert SHA-256 `857b5056…1278b9`
- bot5 于 2026-12-14 15:07:16 / 15:07:20 UTC 分别发送 full 与 slim。

root.67（2026-12-14），tag `root.67`：

- 纯 REDIRECT 在核心 DNS 监听未就绪或 `:53` DNAT 安装失败时，不再让
  捕获应用的 IPv4 UDP DNS 直连：在 `BETTBOX_QUIC` filter 链按区间
  `REJECT`，解析器回落到经 REDIRECT 代理的 TCP DNS；拒绝规则无法通过
  内核校验时启动失败并回退 TUN2SOCKS。
- `test-root-access` 新增 `redirnodns` 场景（空 DNS 串 + `quic_guard`），
  断言 UDP/53 `REJECT` 存在且 nat `:53` DNAT 不存在；root.66 helper 对同一
  测试失败。
- `0066-root-tether-filter-highlight.patch`：过滤模式选择框的 `ListItem`
  使用与 16px 边框一致的 `RoundedRectangleBorder`，点击高亮不再显示方形。
- full `Bettbox-1.20.4-root.67-arm64-v8a.apk`，49075422 B，sha256
  `5888b7cd9372a75730242de1d169b32e2fa5d2b3248a9117e757d65030218820`
- slim `Bettbox-1.20.4-root.67-arm64-v8a-slim.apk`，49129217 B，sha256
  `ee90735788a48f08150fd1fdc230f720925dc237e6a5a8634914348e4493e040`
- versionCode `2026120968`，cert SHA-256 `857b5056…1278b9`
- bot5 于 2026-12-14 14:40:38 / 14:40:41 UTC 分别发送 full 与 slim。

root.66（2026-12-14），tag `root.66`：

- TPROXY/hybrid 在核心 DNS 监听未就绪或 REDIRECT 链 :53 DNAT 安装失败时，
  不再把 IPv4 UDP :53 `RETURN` 出捕获链：只有确认 DNAT 生效才放行，
  否则让 :53 保持 MARK、由 hev 当普通 UDP 代理，避免 DNS 查询直连泄漏；
  TCP :53 仍由 REDIRECT 链接管。纯 TPROXY 的 `BETTBOX_DNS` 与
  REDIRECT 链任一可用即视为已劫持。
- `test-root-access` 新增 `nodns` 场景（DNS 监听传空串），断言 v4/v6 的
  :53 `RETURN` 都消失、两个族的 MARK 仍在、REDIRECT/TUN 链无 DNS DNAT；
  root.65 helper 对同一测试失败。
- full `Bettbox-1.20.4-root.66-arm64-v8a.apk`，49075186 B，sha256
  `04013ea3d441a3fdd4611d973ff948d668e6625b23728b1283cde1e0e2754291`
- slim `Bettbox-1.20.4-root.66-arm64-v8a-slim.apk`，49129217 B，sha256
  `88dee7ec4ea4fb23e482184208126665bcb00d6c4fd1a7229752b662a72e3340`
- versionCode `2026120967`，cert SHA-256 `857b5056…1278b9`

root.65（2026-12-14），tag `root.65`：

- TPROXY/hybrid 在缺少 ip6tables nat 表时不再把 IPv6 UDP :53 `RETURN`
  出捕获链：先确认到核心 `[::1]` 中继的 DNAT 真的装好，失败则让 :53
  保持 MARK、由 hev 当普通 UDP 代理，避免 DNS 查询直连泄漏；TCP :53
  仍由 IPv6 TCP guard 拒绝。安装失败的 nat 链会被 flush，保证不会出现
  部分区间走中继、部分区间走 TPROXY。
- `test-root-access` 新增 `nonat` 场景（stub ip6tables 无 nat 表），断言
  v6 DNS `RETURN` 消失、按 UID 的 MARK 仍在、v4 DNS 不受影响；旧 helper
  对同一测试失败。
- full `Bettbox-1.20.4-root.65-arm64-v8a.apk`，49075174 B，sha256
  `95148be1ba4dae57f25b33447c335bf2a5759458125f98c91a207a232f526612`
- slim `Bettbox-1.20.4-root.65-arm64-v8a-slim.apk`，49129217 B，sha256
  `20dd6743046cb47f720da3780a6feae9751706adb88d4ec53d0d6b09d313dbe1`
- versionCode `2026120966`，cert SHA-256 `857b5056…1278b9`

root.64（2026-12-14），tag `root.64`：

- TUN(ROOT)/TUN2SOCKS 的 IPv6 捕获改为 fail-closed：`ip -6 route replace
  default` 失败时不再跳过访问规则，而是把捕获表指向
  `unreachable default`，选中的应用流量被丢弃，不再落回物理网络泄漏。
- 新增 `test-root-ipv6-failclose` 主机回归（stub `ip` 模拟路由失败/成功），
  helper 与脚本两端都覆盖；旧代码对同一测试失败。
- full `Bettbox-1.20.4-root.64-arm64-v8a.apk`，49075054 B，sha256
  `d9c279e97be6bc5dbf58b1b7f6339299825b1daf07d7f0a81ee8f854a335c5c8`
- slim `Bettbox-1.20.4-root.64-arm64-v8a-slim.apk`，49125121 B，sha256
  `ac0e09bd16c81ab9ceff0ab237d6941499e181c70bc93d9d89cbe86719ff2481`
- versionCode `2026120965`，cert SHA-256 `857b5056…1278b9`

root.63（2026-12-14），tag `root.63`：

- 修复 TUN(ROOT) 自 root.42 起 DNS 劫持失效：helper 的
  `dns_destination()` 现在接受核心传入的裸 fake DNS 地址
  （`198.51.100.2`、`fdfe:dcba:9876::2`），缺省端口 53，重新安装
  nat OUTPUT 的 :53 DNAT。
- `test-root-dns6` 增加 TUN 原样参数与 `dest` 解析表，覆盖裸地址、
  方括号、通配归一化与跨族拒绝；README 同步。
- full `Bettbox-1.20.4-root.63-arm64-v8a.apk`，49074938 B，sha256
  `1a6c14121bfda82a4e62f8ae64f214c6cefcc427dc40e32c2a4f5bcbda0e3bb4`
- slim `Bettbox-1.20.4-root.63-arm64-v8a-slim.apk`，49125121 B，sha256
  `406ca1c5b8f65a85c50cae51c051b019373cd9ddfb279d05abfa81800be21de3`
- versionCode `2026120964`，cert SHA-256 `857b5056…1278b9`

root.62（2026-12-14），tag `root.62`：

- 热点/USB/蓝牙 helper 每 5 秒重读每网卡的 `route_localnet`；同名网卡
  关闭再打开后自动重新打开，VPN 运行期间切换热点不再让客户端 DNS 黑洞。
- CI 增加 `test-tether-sysctl` 主机回归：用真 helper 的 `/proc/net/dev`
  解析与 sysctl 写入覆盖网卡重建、不可解析值、网卡消失竞态与清理。
- full `Bettbox-1.20.4-root.62-arm64-v8a.apk`，49074814 B，sha256
  `6051328c63911073901f776d7f3b59cf6b5ab6730858390754dbc84cf431185b`
- slim `Bettbox-1.20.4-root.62-arm64-v8a-slim.apk`，49125121 B，sha256
  `c35917fc856a7500dc4d9cdd637d09f9b470623d515f8dfaecc46918a01de0ae`
- versionCode `2026120963`，cert SHA-256 `857b5056…1278b9`

root.61（2026-12-14），tag `root.61`：

- 新增 0064：TPROXY 在访问控制热生效、后端切换或看门狗恢复后重建捕获时
  仍启动 root UID resolver，TPROXY IPv4 TCP 继续通过 `/proc/net` 归属；
  TPROXY UDP 的令牌 UID 保持优先。
- full `Bettbox-1.20.4-root.61-arm64-v8a.apk`，49073174 B，sha256
  `e4de88033fa2c68c866bff2470afcdfe7a35c0cf68ccd32d028588874dc16b82`
- slim `Bettbox-1.20.4-root.61-arm64-v8a-slim.apk`，49125121 B，sha256
  `952004d3cd47f52d2e46d8d50ff1a2002e5f81272d26692faebef904e5b62126`
- versionCode `2026120962`，cert SHA-256 `857b5056…1278b9`

root.60（2026-12-14），tag `root.60`：

- 新增 0063：热点/USB/蓝牙捕获 helper 退出时由 ROOT 看门狗单独重启，
  不再让热点客户端静默黑洞；60 秒冷却，首次检查不受冷却影响。
- CI 增加 `test-tether-clients` 与 `test-ndk-match` 两个主机回归。
- full `Bettbox-1.20.4-root.60-arm64-v8a.apk`，49073218 B，sha256
  `01f88330bb2d94499f74795112d4109b0f4a21d7ef431e5ac02ad275907776cc`
- slim `Bettbox-1.20.4-root.60-arm64-v8a-slim.apk`，49125121 B，sha256
  `dce5824c59367cf206eaf18d1f763a76a327eba99979093a26d0048f7802a8cd`
- versionCode `2026120961`，cert SHA-256 `857b5056…1278b9`

root.59（2026-12-14），tag `root.59`：

- 补丁栈缩减到 45 个：删除 17 个通用功能与上游修复补丁（`0044`、
  `0046`、`0048`–`0062`），本仓库从这一版起只维护 ROOT 捕获相关改动；
  删除清单与理由见本文「已移除的通用补丁」。
- full `Bettbox-1.20.4-root.59-arm64-v8a.apk`，49072574 B，sha256
  `bee3d99d4bbf4414c1c7132aa48e1159552197cb4b850b570d7deca712068aca`
- slim `Bettbox-1.20.4-root.59-arm64-v8a-slim.apk`，49125121 B，sha256
  `a51cfe60eeaea84de1935ab41441a5a4f6df6f02e225fcec97757ae428a64ec6`
- versionCode `2026120960`，cert SHA-256 `857b5056…1278b9`

root.58（2026-12-14），tag `root.58`：

- 新增 0062：域名测试范围写入工具箱存储，重新打开页面时恢复上次选择的
  组/节点；损坏数据回退到全部节点，加载期间不覆盖用户已手选的范围。
- full `Bettbox-1.20.4-root.58-arm64-v8a.apk`，49107030 B，sha256
  `a61c5326fc2f05bc82572287365b55b1cd86c72db9e07d8f07e0c2e0e0cad104`
- slim `Bettbox-1.20.4-root.58-arm64-v8a-slim.apk`，49157889 B，sha256
  `c510f521cbcb5b526a96c895b23d9df6e81b7503948043cd8425b460446c3194`
- versionCode `2026120959`，cert SHA-256 `857b5056…1278b9`

root.57（2026-12-13），tag `root.57`：

- 新增 0061：域名测试页新增范围 chip，可只测某个代理组或单个节点，
  复用批量范围选择器；切换范围会清空旧结果，失效范围自动回退全部节点。
- full `Bettbox-1.20.4-root.57-arm64-v8a.apk`，50779102 B，sha256
  `882b3480add3087b1a3d4e213ae9e85bcbc21f2d2a0e2943d1ef1abcc0c9626c`
- slim `Bettbox-1.20.4-root.57-arm64-v8a-slim.apk`，50833153 B，sha256
  `8b6973df504b0a16768b918dc9e7e6941cd46af944478411912ce87514327fd5`
- versionCode `2026120958`，cert SHA-256 `857b5056…1278b9`

root.56（2026-12-13），tag `root.56`：

- 新增 0060：域名测试结果支持只看失败节点，失败计数 chip 一键筛选；
  汇总与复制仍用完整结果。
- full `Bettbox-1.20.4-root.56-arm64-v8a.apk`，50779138 B，sha256
  `d936740e25373f119a8a511f155a097be20681b3d66e99c057ad4da62f5bcfa0`
- slim `Bettbox-1.20.4-root.56-arm64-v8a-slim.apk`，50833153 B，sha256
  `387604d2be272dbc9f0a142ab96bbfcdb110ef228be0e845530b64129e2fde71`
- versionCode `2026120957`，cert SHA-256 `857b5056…1278b9`

root.55（2026-12-13），tag `root.55`：

- 新增 0059：分应用代理主界面一键清除已选应用，带确认弹窗；清除逻辑
  抽成纯函数并与设置弹层共用，保留另一模式与无关手动包名。
- full `Bettbox-1.20.4-root.55-arm64-v8a.apk`，50776894 B，sha256
  `a8691a34a59b0cd1ad3ed267fc082066a33b7ca1154136242eff60ffa54012e5`
- slim `Bettbox-1.20.4-root.55-arm64-v8a-slim.apk`，50829057 B，sha256
  `523b3b6e76e0de87bdde748e22b181c24af04b36eb6b877ce3cbfd11650b0142`
- versionCode `2026120956`，cert SHA-256 `857b5056…1278b9`

root.54（2026-12-13），tag `root.54`：

- 新增 0058：域名测试只重测失败节点，成功结果保留，进度按去重完成数
  计算，测试结束仍按延迟排序。
- full `Bettbox-1.20.4-root.54-arm64-v8a.apk`，50773302 B，sha256
  `eca89ee2f363278c569239da2d65cf1ae8b021a40e7a028429d90679d11a7820`
- slim `Bettbox-1.20.4-root.54-arm64-v8a-slim.apk`，50824961 B，sha256
  `18ef4b2909f3f90212283a80eb455dc621a6379c8ad3c97140ede11394c2ad19`
- versionCode `2026120955`，cert SHA-256 `857b5056…1278b9`

root.53（2026-12-13），tag `root.53`：

- 新增 0057：域名测试记住最近使用的目标地址，输入框自动预填，历史
  chip 一键重测，支持清空；无历史时回退到全局测试地址。
- full `Bettbox-1.20.4-root.53-arm64-v8a.apk`，50771670 B，sha256
  `9bc8801b7e6cc07d033e4cc93f96b09b6a3226da4b6af433ba8e2308aa93f75f`
- slim `Bettbox-1.20.4-root.53-arm64-v8a-slim.apk`，50824961 B，sha256
  `c1d743d13243ce4660475bc60bab3178463c809eebcccdb58efc56d45ba91473`
- versionCode `2026120954`，cert SHA-256 `857b5056…1278b9`

root.52（2026-12-13），tag `root.52`：

- 新增 0056：域名测试实时显示已完成节点与进度；停止/离开时只取消本次
  批量，不再中断代理页正在跑的测速（上游 #717 后续）。
- full `Bettbox-1.20.4-root.52-arm64-v8a.apk`，50776558 B，sha256
  `9f2d781b1c5db65dfab13c1f8453b4780a5ca22021ebc457f79378e02555bc43`
- slim `Bettbox-1.20.4-root.52-arm64-v8a-slim.apk`，50829057 B，sha256
  `767a80a4731062877931068393fd5d28451c0b4e9213a16f8b8934a4fbe930b9`
- versionCode `2026120953`，cert SHA-256 `857b5056…1278b9`

root.51（2026-12-13），tag `root.51`：

- 新增 0055：域名测试的「停止」改为真正取消原生批量延迟测试，取消后
  不再启动新节点并丢弃 stale 结果；不再误取消代理页的单节点测速
  （上游 #717 后续）。
- full `Bettbox-1.20.4-root.51-arm64-v8a.apk`，50769402 B，sha256
  `a627d93f0ef95ca0e66ca1fd6d57137ee372ecf079a78b7ef569c91997cacb3b`
- slim `Bettbox-1.20.4-root.51-arm64-v8a-slim.apk`，50820865 B，sha256
  `8ad5a63aa3f1145bbea3da0f8bda81f9e2910b09c2b5d44935022821419df2fd`
- versionCode `2026120952`，cert SHA-256 `857b5056…1278b9`

root.50（2026-12-13），tag `root.50`：

- 新增 0054：工具箱「域名测试」（上游 #717）。输入域名或 http(s) URL，
  一次测试当前订阅全部节点对该地址的延迟与连通性，按延迟排序并支持
  复制；裸域名自动补全 `https://`，沿用期望状态码设置，非法输入拦截。
- full `Bettbox-1.20.4-root.50-arm64-v8a.apk`，50770150 B，sha256
  `da9cf5c0149dfb05208740c5376b3e0320be89b8bf8aa90c9cc0ca0fcc83326a`
- slim `Bettbox-1.20.4-root.50-arm64-v8a-slim.apk`，50820865 B，sha256
  `73676e7547f13cc23de4a2f0fd031f9b475b48213f5407326cfd65fabc1b19e2`
- versionCode `2026120951`，cert SHA-256 `857b5056…1278b9`

root.49（2026-12-13），tag `root.49`：

- 新增 0053：通知栏显示更多内容（上游 #743）。标题显示配置名，展开后
  分行显示代理/直连速率；新增停止、切换配置、重置连接三个动作。分项
  流量在原生侧同一采样点计算，直连 = 总量 − 代理。
- full `Bettbox-1.20.4-root.49-arm64-v8a.apk`，50762270 B，sha256
  `115ef85d37acdfb32294e6a1e835a85ac5f0e971257a5f574d6d0c220bb97d0f`
- slim `Bettbox-1.20.4-root.49-arm64-v8a-slim.apk`，50812673 B，sha256
  `3d5cf2577f40072838bcd56bdc4f05fdd8ce37edd9fcbbcc8f731138ff57edc6`
- versionCode `2026120950`，cert SHA-256 `857b5056…1278b9`

root.48（2026-12-13），tag `root.48`：

- 新增 0052：TV 端出站模式可切换（上游 #745）。模式卡片条目与紧凑分段
  按钮不再把 `InkWell` 包在无动作的 `Focus` 里，遥控器确认键可直接
  切换；代理页新增出站模式按钮，直连空状态提供模式面板入口。
- full `Bettbox-1.20.4-root.48-arm64-v8a.apk`，50760022 B，sha256
  `0108dd0ef0693651ef1bce45f1b042d9c5f44d1a37e4049ca769123809267dc0`
- slim `Bettbox-1.20.4-root.48-arm64-v8a-slim.apk`，50812673 B，sha256
  `7fd7bd711ec36ca5c5a196cce174d0674894057eae36734d3c0b8365ed5dbf94`
- versionCode `2026120949`，cert SHA-256 `857b5056…1278b9`

root.47（2026-12-13），tag `root.47`：

- 新增 0051：延迟测试支持配置期望状态码（上游 #724）。设置 → 内核配置
  → 常规 → 测试链接下可填 `204`、`200/204`、`200-299`、`*` 或留空；
  默认留空等同接受任意 HTTP 响应，非法输入由对话框拦截；修改后清空
  旧延迟结果。单节点与批量测速都会把该值传给原生 URLTest。
- full `Bettbox-1.20.4-root.47-arm64-v8a.apk`，50724270 B，sha256
  `92890fc047bf474b3db46a062431834b7320a104bf7f711d81f27232c88421df`
- slim `Bettbox-1.20.4-root.47-arm64-v8a-slim.apk`，50775809 B，sha256
  `ceaa4ab19519359337a2a4e7918c73a927f360515b38381d739b6a7e1aee9a0c`
- versionCode `2026120948`，cert SHA-256 `857b5056…1278b9`

root.46（2026-12-13），tag `root.46`：

- 新增 0050：配置页每条订阅卡片显示该配置解析出的节点数。bundle 使用
  合并报告里的计数；普通配置通过 core 的 snippet 解析统计内联节点，
  按配置缓存并在更新后刷新（上游 #746）。
- full `Bettbox-1.20.4-root.46-arm64-v8a.apk`，50719746 B，sha256
  `b51650decccc1d8c899e139343c0efddda7589e132b46a466309bcb527fd9c6d`
- slim `Bettbox-1.20.4-root.46-arm64-v8a-slim.apk`，50771713 B，sha256
  `331c9aeb95ee2b1f708498cfc85edd4e0dab19f0ca654c13e76f21d43cad472e`
- versionCode `2026120947`，cert SHA-256 `857b5056…1278b9`

root.45（2026-12-13），tag `root.45`：

- 新增 0048：智能启停挂起内核时，切换代理模式只写入参数，不再调用
  `resumeCore()` 唤醒健康检查、WireGuard 与 overlay（上游 #738）。
- 新增 0049：原生智能关停时清空 Dart 的 `startTime` 与
  `runTimeProvider`；关停期间应用内请求直连，恢复后重新计时
  （上游 #737）。
- full `Bettbox-1.20.4-root.45-arm64-v8a.apk`，50,711,742 B，sha256
  `edb766a649a44db0c9a1770efe82450d7fc7c4068aa4a2579e37aea468196ce1`
- slim `Bettbox-1.20.4-root.45-arm64-v8a-slim.apk`，50,763,521 B，sha256
  `e4ecfbc1f85e176ee72e09170f7e4924f0f6bafbdc34181970d481c69370bc53`
- versionCode `2026120946`，cert SHA-256 `857b5056…1278b9`

root.44（2026-12-13），tag `root.44`：

- 新增 0047：ROOT 捕获 helper 的运行期看门狗。helper 退出后先重启
  请求的后端一次，再按回退顺序尝试；同一后端连续存活 60 秒才允许
  再次重试，全部候选失败时停止代理并提示失败，而不是保持“已连接”
  的黑洞状态。
- full `Bettbox-1.20.4-root.44-arm64-v8a.apk`，50,711,674 B，sha256
  `d09a08ab417d4affc2eddeef74e0e5eea6b406ac04115785013942f56fc18a27`
- slim `Bettbox-1.20.4-root.44-arm64-v8a-slim.apk`，50,763,521 B，sha256
  `db195d2f58e47a304d8a5be5b80b9d73eca670ec45b10ed53e81708975bbddc4`
- versionCode `2026120945`，cert SHA-256 `857b5056…1278b9`

root.43（2026-12-13），tag `root.43`：

- 新增 0045：REDIRECT/TPROXY/hybrid 的 IPv6 TCP 保护依赖客户端回退
  IPv4；在纯 IPv6 网络上没有可回退的路径，启动与网络变化检查现在把
  这三种后端都视为需要 IPv4，自动切到 TUN2SOCKS（持久化设置不变）。
- 新增 0046：分应用代理设置页新增「清空已选」，带确认弹窗，同时清理
  当前模式列表和对应 manual 条目；7 个语言同步改 `arb/` 真源并重新生成。
- full `Bettbox-1.20.4-root.43-arm64-v8a.apk`，50,710,218 B，sha256
  `9a0ff65a0e003460fd1783ae7ae66918719cbf7b107c017c219659136c4e5fc4`
- slim `Bettbox-1.20.4-root.43-arm64-v8a-slim.apk`，50,763,521 B，sha256
  `0586a6676684f1870800fd630dc670b7711e4de8be25b2b04066634e897b9cb1`
- 修复 `verify-apk.sh` 的 helper 存在性检查：`unzip -l | grep -q` 在
  `pipefail` 下会被 SIGPIPE 误判为缺失，改为读完整输出后匹配。
- versionCode `2026120944`，cert SHA-256 `857b5056…1278b9`

root.42（2026-12-13），tag `root.42`：

- TPROXY 的本机 IPv4 TCP 改走 core REDIRECT（7894），helper 只保留
  UDP/v6 TPROXY；IPv6 TCP 对选中 UID 快速 REJECT，让客户端回退 IPv4。
- DNS 目标按地址族归一化；修复 root.41 `[::]:15353` 被交给 IPv4
  iptables 导致 DNS 规则全部失败、仍误报 `dns=on` 的问题。
- 新增 0043：过滤模式选择器补回描边；0044：热重载时显示顶部进度条。
- full `Bettbox-1.20.4-root.42-arm64-v8a.apk`，50,744,586 B，sha256
  `6a23e57a71422f339111369df5ff939dd1e05da4d7bf3fa30e4a93956721a826`
- slim `Bettbox-1.20.4-root.42-arm64-v8a-slim.apk`，50,796,289 B，sha256
  `08f07568792a7883b6ce592fa232317cc7d3da6d27c3455c4bb6b08fab16ed04`
- versionCode `2026120943`，cert SHA-256 `857b5056…1278b9`

root.41（2026-12-13），tag `root.41`：

- 新增 0040：热点 MAC 过滤的「过滤模式」改为应用内置选项面板。
- 新增 0041：DNS 监听改为锁内同步 bind；15353 被占用时回退到
  `127.0.0.1` 临时端口，`getDnsListen` 返回实际绑定地址。
- `helper/root-tun.c` 新增 `BETTBOX_TPROXY_PRE` 链，在 mangle
  `PREROUTING` 对 `0x4b42` 标记的 TCP/UDP 执行 `TPROXY --on-port`；
  清理与启动校验覆盖 v4/v6。修复 root.40 TPROXY 能启动但完全无网。
- full `Bettbox-1.20.4-root.41-arm64-v8a.apk`，50,743,566 B，sha256
  `d67cd7843cedd16f1f5b2391cffdeed79312f2fa1736e83297fc8339ed1f379e`
- slim `Bettbox-1.20.4-root.41-arm64-v8a-slim.apk`，50,796,289 B，sha256
  `0ab03549dde8975d16bd2b931268561b43078765ceed8f00e3f416688f6ab3d1`
- versionCode `2026120942`，cert SHA-256 `857b5056…1278b9`

root.40（2026-12-13），tag `root.40`：

- 新增 `hev-tproxy-android-exec.patch`：TPROXY helper 改为独立 PIE
  可执行文件；发布门槛检查所有 exec helper 的 ELF 形状。
- full `Bettbox-1.20.4-root.40-arm64-v8a.apk`，50,766,762 B，sha256
  `6088caacd1d67e4ca8e65c186f0eb444706a1f80863832f0351d801a240871c1`
- slim `Bettbox-1.20.4-root.40-arm64-v8a-slim.apk`，50,820,865 B，sha256
  `07aa5666c3238a81d56a2960f6d28851a0e76236ca052db8bccd4f5658d8bf45`
- versionCode `2026120941`，cert SHA-256 `857b5056…1278b9`

root.39（2026-12-13），tag `root.39`：

- 新增 0039：TUN2SOCKS 的策略路由与 DNS DNAT 改为 `ip -batch` /
  `iptables-restore` 批量写入；helper 同步批量化，后端切换不再随访问
  控制列表长度线性变慢，保留逐行回退。
- full `Bettbox-1.20.4-root.39-arm64-v8a.apk`，50,785,094 B，sha256
  `0753dc50a9db4e4e77f4ade216aefe366136c8996333aa44d8d7b1656267148b`
- slim `Bettbox-1.20.4-root.39-arm64-v8a-slim.apk`，50,837,249 B，sha256
  `23d6eb0006b59436de874e5dd4c2854dd685400c21ad576ecf0b0cada1865d54`
- versionCode `2026120940`，cert SHA-256 `857b5056…1278b9`

root.38（2026-12-13），tag `root.38`：

- 新增 0037：MAC 过滤支持扫描热点/USB/蓝牙客户端并点选；0038 修复
  TPROXY/hybrid/tether 的陈旧监听器回收。
- full `Bettbox-1.20.4-root.38-arm64-v8a.apk`，50,780,646 B，sha256
  `86cd36b9db286832f032c5173f62e525d4ad340bd2e9d79d26f8b4b861db0870`
- slim `Bettbox-1.20.4-root.38-arm64-v8a-slim.apk`，50,833,153 B，sha256
  `87b73796e81ac795f4105ebc0b98458ccf0b300290bd8e77c74db479c7729c91`
- versionCode `2026120939`，cert SHA-256 `857b5056…1278b9`

root.37（2026-12-13），tag `root.37`：

- 新增 0036：热点捕获的可选客户端 MAC 过滤（关闭 / 仅列表内 /
  排除列表内，最多 16 个）；未进入代理的客户端仍可正常上网。
- full `Bettbox-1.20.4-root.37-arm64-v8a.apk`，50,775,182 B，sha256
  `f4097d4395c6a9719283e99a7b0fed8b6f10f3274db0b54755cec0164b93f088`
- slim `Bettbox-1.20.4-root.37-arm64-v8a-slim.apk`，50,829,057 B，sha256
  `6a5bc24e9fe7b5f5bd889e46341ab5eb5db845d3aefbd7be81328d6e805bc560`
- versionCode `2026120938`，cert SHA-256 `857b5056…1278b9`

root.36（2026-12-13），tag `root.36`：

- 新增 0035：ROOT 模式的「热点共享捕获」（默认关闭）。热点/USB/蓝牙
  客户端使用独立 TPROXY 监听，支持 TCP、UDP 与 IPv4 DNS 劫持；主捕获
  后端和按应用分流不受影响。
- full `Bettbox-1.20.4-root.36-arm64-v8a.apk`，50,747,198 B，sha256
  `22089bc63bb6b46ce8b63e5790569604477f372368cee62dde1166803bf3d279`
- slim `Bettbox-1.20.4-root.36-arm64-v8a-slim.apk`，50,800,385 B，sha256
  `764cb1335dac3675a4f8e11ec074ec2b7d0da01719afae28b053836ffb5a29ad`
- versionCode `2026120937`，cert SHA-256 `857b5056…1278b9`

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
