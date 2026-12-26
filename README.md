# BettboxRoot

Bettbox 的 **ROOT 模式补丁仓库**。它不是 fork：仓库里没有上游源码，只有
补丁、hev helper 二进制、构建脚本与 CI。每次构建按上游 release tag
（包含预发行版本）现拉源码、打补丁、出包。

当前实现六个后端：

- **TUN (ROOT)**（`rootModeType=tun`，推荐）：root helper 创建
  `/dev/net/tun`，通过 Unix socket + `SCM_RIGHTS` 把 fd 交给 App 进程内的
  Clash 核心。核心自己的 TUN 栈、fake-IP、DNS 劫持和规则全部复用；helper
  在 nat OUTPUT 把 IPv4/IPv6 的 :53 DNAT 到隧道内的 fake DNS 地址
  （`198.51.100.2` / `fdfe:dcba:9876::2`，不带端口时按 :53 处理），核心
  TUN 栈据此返回 fake-IP；两族 DNAT 安装后都用内核 `-C` 复核规则和 OUTPUT
  挂接，任一缺失或被静默丢弃时 helper 不写 ready 文件并退出，由捕获策略
  回退到下一后端，避免 fake-IP 失效后查询直连（root.79/root.80）；IPv6
  捕获路由安装失败时捕获表改用
  `unreachable default`，流量被丢弃而不是绕过隧道走物理网络；捕获 UID
  的 IPv6 `ip rule` 安装失败时 helper 同样拒绝启动，避免选中的应用落回
  netd 的物理 IPv6 默认路由（root.81）；捕获表里的 IPv6 默认路由也会向
  内核复核（隧道设备或 `unreachable`），被静默丢弃时同样拒绝写 ready
  （root.82）；IPv4 捕获默认路由也做同样的内核复核（root.83）；捕获
  UID 的策略规则在安装后还会用 `ip rule show` 复核，规则被静默丢弃时
  同样拒绝写 ready（root.84）；连接
  列表的进程/应用图标也通过 root shell 读取 `/proc/net` 的 UID 映射还原。
  查找先按完整四元组匹配，再按源地址/端口兜底；TIME_WAIT 等 inode 0 的
  死行会被跳过，绑定 `0.0.0.0`/`::` 的 UDP（QUIC 常见）按本地端口归属。
  root.102 起查询有界且失败开放：并发未命中合并为一次 shell 查询，
  每个连接最多等待 100 ms，查询失败后退避 1 s，停止时立即唤醒等待者，
  不再排队阻塞流量或关闭流程。
- **TUN2SOCKS**（`rootModeType=tun2socks`，兼容线路）：hev-socks5-tunnel
  在 root 侧创建 TUN，把流量交给 Bettbox 进程内核心的 mixed 端口。hev 会把
  DNS 当普通 SOCKS UDP 转发，因此脚本额外在 nat OUTPUT 把 IPv4/IPv6 的 :53
  DNAT 到核心 DNS 监听（默认 `127.0.0.1:15353`；IPv6 走核心在
  `[::1]:15353` 上的中继，仅绑定回环地址），fake-IP 才生效；只有核心 DNS
  真正绑定后才安装该规则，避免把 DNS 指到未监听的端口；安装后对首个捕获
  区间做 UDP/TCP `-C` 复核，并确认 DNS 链已挂进 OUTPUT，规则或挂接未真正
  进内核时拒绝启动，访问列表为空则只记录 fake-IP 不可用、不影响启动
  （root.79/root.80）；捕获 UID 的 IPv6 策略规则装不进内核时同样拒绝启动，
  不再让 IPv6 流量回落到物理网络（root.81）；捕获表的 IPv6 默认路由也会
  用 `ip -6 route show` 复核，路由或 `unreachable` 兜底被静默丢弃时
  `do_up` 直接失败（root.82）；IPv4 默认路由也用 `ip route show` 复核，
  被静默丢弃时同样拒绝启动（root.83）；捕获策略规则安装后还会用
  `ip rule show` / `ip -6 rule show` 复核 `uidrange` 规则数量，被静默
  丢弃时 `do_up` 直接失败（root.84）。hev 同样用
  `NETLINK_SOCK_DIAG` 解析原 socket 的 UID，以 `uid:<数字 UID>:<令牌>`
  认证，UID 与 PROCESS-NAME 规则可用。
- **REDIRECT (ROOT)**（`rootModeType=redir`）：核心在本进程绑定 redir
  监听（默认 `127.0.0.1:7894`），root helper 用 nat OUTPUT 把本机 TCP
  REDIRECT 进去，DNS 用 DNAT 交给核心 DNS 监听，UDP 443（QUIC）拒绝以
  迫使客户端回落 TCP。核心 DNS 监听不可用、`:53` DNAT 未能安装或安装后
  内核 `-C` 校验不到时，捕获应用的 UDP DNS 会被 REJECT，让解析器改用经
  REDIRECT 代理的 TCP DNS；该拒绝规则无法确认安装时 REDIRECT 启动失败
  并回退 TUN2SOCKS，避免查询直连泄漏。UDP/443 的 QUIC 拒绝链无法建立或
  内核校验不到时同样拒绝启动并回退 TUN2SOCKS，避免 QUIC 绕过隧道。
  存在全局 IPv6 地址时，IPv6 guard 安装或校验失败也会拒绝启动并回退
  TUN2SOCKS，避免捕获应用的 IPv6 直连；只有链路本地地址时仍按
  best-effort 启动，但会把只装了一半的 guard 链拆掉，避免网络后来获得
  IPv6 时半套规则误伤一部分流量、又漏放另一部分。
  不需要 TUN 设备或 fd 传递，兼容性
  最好；但只能代理 TCP（DNS 除外），UDP 流量不走代理。当前网络只有 IPv6
  而没有 IPv4（例如没有 CLAT 的 IPv6-only Wi-Fi/蜂窝）时，启动、热切换
  或网络变化后会自动改用 TUN2SOCKS，避免 REDIRECT 把 IPv6 全部拒绝后
  无网可用。
- **TPROXY (ROOT)**（`rootModeType=tproxy`）：hev-socks5-tproxy 在 root 侧
  绑定透明 TCP+UDP 监听，helper 用 mangle mark `0x4b42` + 表 1088 把本机
  TCP/UDP（含 QUIC 和 IPv6）送到监听器。TCP/UDP 都完整；hev 通过
  `NETLINK_SOCK_DIAG` 解析原 socket 的 UID（含通配地址绑定的 UDP 和双栈
  IPv4-mapped socket），并用 `uid:<数字 UID>:<令牌>` 认证把原 App 交给核心，
  UID 与 PROCESS-NAME 规则可用。DNS 在 nat OUTPUT 做 IPv4/IPv6 :53 DNAT；
  IPv6 走核心的 `[::1]` 回环中继，fake-IP 同样生效。UDP :53 只有在该族的
  nat DNAT 通过内核 `-C` 校验时才 `RETURN` 出捕获链；IPv4 的 REDIRECT/
  `BETTBOX_DNS` 链或 IPv6 链缺失、或命令返回成功但内核里没有规则时，
  查询留在 TPROXY 内由 hev 当普通 UDP 代理解析——fake-IP 不可用，但不会
  直连泄漏；TCP :53 仍由 IPv6 TCP guard 拒绝并回落到 IPv4。该 guard 无法
  安装或校验不到时 TPROXY/hybrid 拒绝启动，避免 IPv6 TCP 绕过隧道。
- **REDIRECT+TPROXY (ROOT)**（`rootModeType=hybrid`）：IPv4 TCP 继续走
  核心的 redir 监听以保留原始五元组和按应用归属，UDP（含 QUIC）与 IPv6
  走 TPROXY；IPv4 TCP 由核心直接归属，UDP/IPv6 由 hev 解析原 socket 的
  UID 后归属。是 REDIRECT 补上 UDP 短板后的混合后端。IPv4 DNS 由
  REDIRECT 链劫持，IPv6 DNS 与 TPROXY 一样 DNAT 到核心的 `[::1]` 中继；
  任一 DNAT 缺失（核心 DNS 监听未就绪、内核缺少 ip6tables nat 表、命令
  返回成功但内核里没有规则等）时，对应族的 UDP :53 留在 TPROXY 内代理
  解析，而不是直连。
- **BPF2SOCKS (ROOT)**（`rootModeType=bpf2socks`）：bpf2socks 挂 cgroup
  socket BPF，把 TCP/UDP 重写到本地 SOCKS5 bridge，不依赖 iptables；
  对内核和 BPF/SELinux 要求最高。TCP 与 UDP 都用 SOCKS5
  `uid:<数字 UID>:<令牌>` 用户名（UDP 还带上中继端口）把原 App 交给核心，
  UID 与 PROCESS-NAME 规则仍可用。

TUN、TUN2SOCKS、REDIRECT、TPROXY/hybrid 与 BPF2SOCKS 都可按应用归属：
TUN 复用核心自己的 TUN 栈，REDIRECT/hybrid 的 IPv4 TCP 保留原始五元组，
TUN2SOCKS、TPROXY/hybrid 的 TCP/UDP 与 BPF2SOCKS 由 hev/bpf2socks 用
`uid:` SOCKS5 用户名（附带 helper 每次启动生成的令牌）交给核心。

root.103 起，关闭访问控制（`all` / 全局模式）时 UID 0 的 DNS 查询不再
被 `RETURN` 放行：TUN(ROOT)、TUN2SOCKS 与 REDIRECT/hybrid 的 DNS 劫持链
把 UID 0 的 UDP/TCP :53 和捕获 UID 一样 DNAT 到 fake-IP/DNS，并在安装后
复核；allow/deny 模式仍保留 UID 0 的 `RETURN` 豁免。这修复了规则/全局
模式下 Google Play 更新等由 root UID 发出的解析绕过 fake-IP 而卡住的问题。

### 局域网直连（root.73）

六个后端都会在捕获前放行同一组本地目标：RFC1918（`10/8`、`172.16/12`、
`192.168/16`）、CGNAT（`100.64/10`）、回环（`127/8`）、链路本地
（`169.254/16`）、组播（`224/4`）与保留地址（`240/4`），IPv6 为
`::1/128`、`fe80::/10`、`fc00::/7`、`ff00::/8`。TUN 用 `throw` 路由，
REDIRECT、QUIC 拒绝链、TPROXY 与 tether 用 `RETURN`，BPF2SOCKS 写入
原生 `bypassPrivateCidrsV4/V6`。被选中代理的 App 访问同一 Wi-Fi 下的
NAS、打印机、路由器、投屏或 Tailscale 节点仍走本地网络，不会再被送进
核心；UDP/443 的 QUIC 拒绝也不会误伤局域网内的 QUIC 服务。DNS 劫持优先
于 LAN RETURN：发往路由器等局域网 DNS 的 `:53` 仍先 DNAT 到核心，
fake-IP 与域名规则不受影响（root.74 修正顺序）。核心 DNS 监听不可用时
`:53` 也不会被 LAN RETURN 放行：REDIRECT 仍按 UID REJECT 让解析器回落
TCP，TPROXY 与 tether 则先于 LAN RETURN 把查询交给透明监听（root.75）。
这些 DNS 回退规则（TPROXY 的 MARK 与 tether 的 TPROXY）还会通过内核 `-C`
校验：iptables 返回成功但规则没有真正装进内核时后端拒绝启动，不会被 LAN
RETURN 静默放行（root.76）。IPv6 的两个 filter guard 同样把 DNS 失效保护
放在 LAN RETURN 之前：`BETTBOX_REDIR6` 先按 UID REJECT UDP/53；TPROXY 在
缺少 IPv6 DNS DNAT 时先 REJECT 按 UID 的 TCP/53（并用 `-C` 校验），再放行
`fe80::/10` 与 `fc00::/7`（root.77）。纯 REDIRECT 的 `BETTBOX_REDIR6` 还会
在 LAN RETURN 前按 UID REJECT TCP/53，并用 `-C` 校验该规则，确保 UDP 被拒
后解析器的 TCP 重试也不会明文直连，同时保留局域网其他 TCP 服务与 UDP/443
直连（root.78）。TUN (ROOT) 与 TUN2SOCKS 的 fake-DNS `:53` DNAT 也做内核
`-C` 复核：TUN 两族 DNAT 任一缺失即拒绝写 ready 并由捕获策略回退，
TUN2SOCKS 在访问列表非空时拒绝启动，避免 iptables 返回成功但规则未落地后
查询经 LAN 直连（root.79）。root.80 进一步校验 DNS 链的 OUTPUT 挂接：
DNAT 规则全都存在但链本身没挂上时，查询同样不会进入劫持链，TUN 与
TUN2SOCKS 都会拒绝启动而不是报告 fake-IP 已启用。root.81 把同样的
fail-close 用在 IPv6 捕获策略上：捕获 UID 的 `ip -6 rule ... uidrange`
安装失败时，TUN helper 不写 ready，TUN2SOCKS 的 `do_up` 直接失败，避免
这些 UID 落回 netd 的物理 IPv6 默认路由而绕过隧道。root.82 还复核
捕获表的 IPv6 默认路由：`route replace` 返回成功但路由不在内核时，
策略规则查表找不到路由会继续走 netd 的物理默认路由，两个后端现在都会
在这种状态下拒绝启动。root.83 把同一复核扩展到 IPv4 捕获默认路由：
table 100 里没有 IPv4 默认路由时，捕获 UID 同样会落回 netd 的物理默认
路由，TUN 与 TUN2SOCKS 都会拒绝启动。root.84 进一步复核捕获策略规则
本身：`ip rule add` 返回成功但 `ip rule show` 里没有对应的 `uidrange`
规则时，捕获表不会被选中，两个后端同样拒绝启动。

### 热点 / USB 共享捕获（root.36）

设置 → 网络 → 「热点共享捕获」在 ROOT 模式下可选，默认关闭。开启并重启
VPN 后，热点、USB 与蓝牙共享客户端发往 `ap+`、`swlan+`、`softap+`、
`rndis+`、`usb+`、`ncm+`、`bt-pan` 的 TCP/UDP 会在 PREROUTING 被独立
TPROXY 到 7896 端口，再交给同一个核心的 mixed 端口；本机捕获后端不变。

- 独立 helper、mark/table/prefs（`0x5442`、1089、8840/8841）与主捕获
  隔离；热点捕获启动失败只记警告，主代理继续工作。
- IPv4 DNS 在 nat PREROUTING DNAT 到核心回环监听；只有该 DNAT 通过内核
  `-C` 校验后热点后端才会启动，避免命令返回成功但规则不存在时客户端
  DNS 直连。只对上述接口临时打开 `route_localnet`，并用 INPUT 链只允许
  该 DNS、丢弃其他 127/8 访问。
  `route_localnet` 是每网卡的内核项，会随网卡删除而消失；每次扫描都读取
  当前值，热点/USB/蓝牙关闭再打开（同名网卡重建）后会自动重新打开，不需要
  重启 VPN。
- IPv6 不做回环 DNAT：公网 DNS 仍走 TPROXY；链路本地/ULA、私网、组播、
  DHCP 等本地目标直接放行。
- 每 5 秒扫描一次接口，热点在 VPN 启动后才创建也能生效；停止 VPN 时
  一并清理规则与 `route_localnet`。
- 可选客户端 MAC 过滤（root.37）：关闭 / 仅列表内 / 排除列表内，最多
  16 个 MAC。未进入代理的客户端仍可正常上网，但不会被 TPROXY 或 DNS
  劫持；过滤只按源 MAC，不阻断客户端联网。
- 过滤设置里可扫描当前热点/USB/蓝牙客户端（root.38），列出 IP、MAC、
  接口与邻居状态，点按即可把 MAC 加入列表，无需手抄。扫描只读取内核
  邻居表，客户端长时间无流量时可能不出现。
- 不代理 ICMP。

### 按应用分流（root.28）与热生效（root.29）

设置页的「访问控制」在 ROOT 模式下不再被忽略。App 启动时把包名解析成
UID，生成捕获区间后写入 `filesDir/root/access-*`，六个后端共用同一份
选择：

- 关闭开关 → `all`：捕获除 App 自身 UID 外的全部本机 UID；
- 白名单（仅选中）→ `allow`：只捕获列表内的 UID；
- 黑名单（排除选中）→ `deny`：捕获列表外的 UID。

对应实现：

- TUN (ROOT)：每个捕获区间一条 `ip rule ... uidrange`（pref 8900 起），
  IPv4/IPv6 相同 pref；TUN 的 DNS nat 链也只对区间内 UID 做 DNAT；
- TUN2SOCKS：脚本按同一份区间安装 `ip rule` 和 DNS owner 规则；
- REDIRECT/hybrid：nat 链的 TCP REDIRECT、DNS DNAT，filter 链的 QUIC
  REJECT 与 IPv6 guard 都带 `-m owner --uid-owner` 区间；
- TPROXY/hybrid：mangle 链每个区间分别 MARK，未选中的 App 不会被
  TPROXY 路由；
- BPF2SOCKS：写入 bpf2socks 原生 `policy.mode`（0 黑名单 / 1 白名单 /
  2 全局）、`policy.uids` 与 `policy.bypassUids`（始终含 App 自身 UID）。

App 自身 UID 始终绕过捕获，避免核心自己的 dial 回环。root UID 的普通流量
也绕过捕获，但 root.103 起在访问控制关闭（`all`，全量捕获）时 UID 0 的
DNS 查询会像其他被捕获 UID 一样进入 fake-IP/DNS；allow/deny 模式仍保留
UID 0 的放行。白名单为空表示「不捕获任何 App」，而不是回退到全部。

从 root.29 起，修改访问列表后不需要手动重连：若 `enable`、模式、白名单
或黑名单真的发生变化，App 会在后台重装一次捕获层（核心、fake-IP/DNS
缓存与 mixed 监听保持运行），约 300 ms 后生效；正在传输的连接会断开并
自动重连。root.103 起改由 VPN 设置 provider 在有效选择变化时防抖 300 ms
触发，不再依赖离开访问控制页，并只比较实际生效的选择（关闭开关时忽略
模式和两份列表，启用时只比较当前模式的活动列表）；只改排序、过滤条件、
手动输入或非活动列表不会触发重装，在页面内连续勾选也只重装一次。代理
未运行时只保存选择，下次启动生效。

启动时如果首选后端不可用（例如 SELinux 拒绝 TUN fd 交接），App 会记住
实际回退到的后端；连接归属和后续热重载都按实际后端处理，不再沿用失败
的首选值。

### 纯 REDIRECT 的 IPv6-only 回退（root.30–root.32）

纯 REDIRECT 通过拒绝 IPv6 迫使客户端回落 IPv4；如果当前网络只有 IPv6
（例如没有 CLAT 的 IPv6-only Wi-Fi/蜂窝），就没有可回落的 IPv4。root.30
在启动和热切换前检查默认物理网络的地址族：IPv6 可用而 IPv4 不可用时把
`redir` 自动换成 `tun2socks`（TCP/UDP 与 DNS 都覆盖 IPv4/IPv6），并在
日志中说明原因。root.31 起，运行中默认网络或其地址变化也会触发复查：
等新网络的地址稳定约 1.5 秒后，如果仍是纯 IPv6 就自动换到 TUN2SOCKS；
如果 IPv4 已经就绪，则保持 REDIRECT 不动。双栈、仅 IPv4 或地址族尚未
取得时保持用户选择；设置里的值不被改写，下次启动或切换会按当时的网络
重新判断。root.32 起，复查触发的热切换一旦开始就完整执行（成功或回滚），
不会被紧接着到来的网络回调打断，避免旧捕获层已拆除而新层尚未安装的中间
状态。

产物与官方 Bettbox 共存：

- 包名 `com.appshub.bettbox.root`
- `versionName = <上游版本>-root.<ROOT_REV>`（默认 root.1）
- `versionCode = 上游 + ROOT_REV`
- 完整构建上游 Android 全部 8 个变体：普通版（`android`）与
  `standard` 版 × `arm64-v8a` / `armeabi-v7a` / `x86_64` / `universal`，
  命名与上游一致，保留 root 版本段：
  `Bettbox-<version>-root.<N>-android-<abi>.apk` 与
  `Bettbox-<version>-root.<N>-android-standard-<abi>.apk`
- root.103 起移除 slim 包，只发布上述 8 个上游矩阵 APK，不再生成
  `-slim.apk`
- `standard` 版与上游一致，使用 `with_gvisor` 核心（armeabi-v7a 另加
  `with_low_memory`）；普通版为上游默认裁剪核心

## 与上游的用户可见差异

默认 `rootMode=false`：不开启 ROOT 的用户仍走系统 VpnService，订阅、
配置、路由规则和主界面布局都没有改动。补丁栈里明确改变现有用户可见
行为的有：

- **设置 → 网络**：新增「ROOT 模式」开关、「ROOT 后端」选择、「热点共享
  捕获」开关与「热点客户端过滤」（仅 Android，且只有开启 ROOT 后显示）。
  热点开关默认关闭，修改后提示重启 VPN；过滤对话框可扫描已连接客户端
  并点选 MAC。运行中切换后端会热切换捕获层，
  成功才保存选择；失败保留原后端。请求 `redir` 而当前网络纯 IPv6 时，
  实际使用 TUN2SOCKS，但设置仍保留用户选择；IPv4 恢复后不会自动切回，
  重启代理或手动切换时按当时网络重新判断。
- **访问控制**：ROOT 模式下按应用分流真正生效。root.103 起 provider 在
  有效选择变化时防抖 300ms 热重载捕获层（不再等离开页面），只比较实际
  生效的选择，不再弹「重启 VPN」；代理未运行时只保存，下次启动生效。
  只改排序、过滤、手动输入或非活动列表不触发。VpnService 模式仍按原版
  提示重启（应用列表在 `VpnService.Builder` 中固定）。
- **应用名**：release 为 `Bettbox Root`，debug 为 `Bettbox Root Debug`，
  Quick Settings tile 使用同一名称。
- **重启提示**：仅后端类型变化触发的热切换不再提示「重启 VPN」；
  ROOT 模式开关本身仍提示重启。
- **后端切换速度**：root.39 起规则安装与清理改为批量写入，每个 UID 段
  不再各起一个 `ip`/`iptables` 进程；设备日志中 15–23 秒的切换不再随
  访问控制列表长度线性增长。

其余补丁只影响 ROOT 捕获、按应用归属、DNS/QUIC 处理和诊断日志，不改变
未开启 ROOT 时的行为。root.59 起补丁栈只保留上述 ROOT 捕获相关改动，
不再携带通用功能或上游 bug 修复；root.72 按反馈恢复了订阅热重载顶部
进度条（0044）这一项，其余删除不变。这类改动的上游 issue 与删除清单见
`VERSIONS.md` 的「已移除的通用补丁」。

## 热重载边界

Android 上原版大量设置必须重启，根因是 `VpnService`：

- `VpnService.Builder` 的地址、路由、DNS、MTU、按应用允许/排除、
  HTTP 代理和 `allowBypass` 都在 `establish()` 时一次性提交，之后没有
  修改 API。改任意一项都要重新 `establish()`，把新的 TUN fd 交给核心。
- 核心的 TUN 栈、fake-IP/DNS 缓存和规则引擎都绑定在这个 fd 上；换 fd
  必须停读、重建栈并清理缓存，原版选择整体重启来保证状态一致。
- 所以 VPN 运行中，这些设置会直接弹「重启 VPN」并跳过
  `updateClashConfig`；不影响接口或核心路径的设置（智能休眠、快速响应、
  通知类）才直接生效。桌面端没有 `VpnService`，同样的设置会走
  `updateClashConfig` 热更新。

ROOT 补丁只把**捕获层**做成可热替换：核心进程、fake-IP/DNS 缓存和
mixed 监听保持不动，只换 root helper / TUN / iptables 规则。因此
`rootModeType` 和访问控制能热生效；端口、TUN 栈、DNS 模式等核心级设置
仍然沿用原版的重启语义，没有假装能热更。

## 版本与历史

仓库位于 `/home/runner/work/targets/BettboxRoot`，旧路径
`/home/runner/.config/opencode/bettbox-root` 是指向它的符号链接。从 root.28
起每次交付都会提交并打 annotated tag `root.N`；版本规则、补丁栈索引与最近
产物见 `VERSIONS.md`，逐轮变更与验签记录见 `BUILD-NOTES.md`，导入前的真实
代码提交历史打包在 `history/`。

## 目录

```
patches/                 补丁栈（当前基线上游 v1.20.6 / 95850991）
helper/root-tun.c        root helper 源码（TUN fd 交接 + REDIRECT/TPROXY/hybrid 规则，构建时用 NDK 编译）
vendor/<abi>/            hev 与 bpf2socks CLI，按 ABI 分目录（arm64-v8a、armeabi-v7a、x86_64；来源见 NOTICE.md）
vendor/patches/          bpf2socks（GPL-3.0）与 hev TPROXY/TUNNEL（MIT）的 UID/令牌认证补丁
vendor/tests/            UID/令牌解析的主机回归测试（无需设备或 root）
scripts/build.sh         拉取上游 tag → 打补丁 → 构建 helper 与 APK（要求 release 签名）
scripts/check-apk-align.sh  校验 APK 内 64 位原生库（arm64-v8a/x86_64）的 16 KB LOAD 对齐
scripts/check-ndk-match.sh  校验 ANDROID_NDK 与 Gradle ndkVersion 一致
scripts/verify-apk.sh    交付前校验：包名、ABI、v2 签名、release 证书、zipalign、16 KB、helper
scripts/build-hev-tproxy.sh   从固定提交重建 hev TPROXY 二进制（可复现校验）
scripts/build-hev-tunnel.sh  从固定提交重建 hev-socks5-tunnel 二进制（可复现校验）
scripts/test-hev-tproxy.sh    准备打过补丁的 hev TPROXY 树并运行 UID/令牌主机测试
scripts/test-hev-tunnel.sh    准备打过补丁的 hev TUN2SOCKS 树并运行 UID/令牌主机测试
scripts/test-tun2socks-dns.sh TUN2SOCKS IPv4/IPv6 DNS NAT 规则主机回归（无需 root）
scripts/test-tun2socks-batch.sh TUN2SOCKS `ip -batch` / restore 批量规则与回退主机回归（构建后运行）
scripts/test-root-dns6.sh    TPROXY/hybrid IPv6 DNS DNAT 规则主机回归（无需 root）
scripts/test-root-access.sh  ROOT 按应用分流的 UID 区间与规则生成主机回归（构建后运行，需 kotlinc）
scripts/test-root-capture-policy.sh  ROOT 后端回退与访问控制热重载决策主机回归（构建后运行，需 kotlinc）
scripts/test-root-uid.sh     RootUidResolver /proc/net 解析与匹配主机回归（构建后运行，需 kotlinc）
scripts/test-tether-clients.sh  热点客户端 `ip neigh` 解析主机回归（构建后运行，需 kotlinc）
scripts/test-stale-listener.sh  陈旧 TPROXY 监听器回收（pid 文件 + /proc 扫描）主机回归
scripts/test-rule-batching.sh  `iptables-restore` / `ip -batch` 批量规则写入主机回归
scripts/test-ndk-match.sh    ANDROID_NDK 与 Gradle ndkVersion 一致性校验的主机回归（无需设备）
.github/workflows/       每 30 分钟检查上游 release，矩阵构建全部 8 个 Android 变体并发布
upstream-base            补丁栈对应的上游提交
```

## 本地构建

依赖：JDK 21、Android SDK + NDK `28.2.13676358`、Flutter `3.47.9`、
Go（`setup.dart` 构建核心用）。

```bash
export JAVA_HOME=/path/to/jdk21
export ANDROID_NDK=/path/to/android-sdk/ndk/28.2.13676358

# root.103 起必须提供 release keystore（4096-bit RSA，alias bettbox-release），
# build.sh 与 Gradle release 构建都不再回退 debug 签名。
export ANDROID_KEYSTORE_BASE64="$(base64 -w0 /path/to/bettbox-release.jks)"
export ANDROID_KEYSTORE_PASSWORD='...'
export ANDROID_KEY_ALIAS=bettbox-release
export ANDROID_KEY_PASSWORD='...'

# build.sh 要求 ANDROID_NDK 与 app/build.gradle.kts 的 ndkVersion 一致：
# root helper 由 ANDROID_NDK 编译，其余原生库由 Gradle 的 NDK 编译；
# NDK 27 默认按 4 KB 页链接，16 KB 页设备会拒绝执行 helper（root.32 回归）。
# 确需混用时设 ALLOW_NDK_MISMATCH=1，构建末尾的 16 KB 对齐门禁仍会执行。

# 构建指定上游版本（正式版或预发行版）
TAG=v1.20.4 scripts/build.sh
TAG=v1.20.5-pre2 scripts/build.sh

# 只跟随上游版本时保持补丁版本不变
TAG=v1.20.4 ROOT_REV=59 scripts/build.sh

# 选择 ABI（arm64-v8a 默认 / armeabi-v7a / x86_64 / universal）
# 与核心变体（STANDARD=true 为上游 standard 版）
ABI=armeabi-v7a TAG=v1.20.5-pre2 ROOT_REV=103 scripts/build.sh
ABI=universal STANDARD=true TAG=v1.20.5 ROOT_REV=103 scripts/build.sh

# 或跟随最新 release（包含预发行版本）
scripts/build.sh
```

root.103 的新 release 证书 SHA-256 为
`d7602d9794a27dc7a7b0a7eec20f3a1099930d0dae5b3864f7385d621ba8201d`
（有效期至 2054-05-12）；私钥与密码不进入仓库。它与 `root.102` 及更早
版本使用的旧 debug 证书（`857b5056…1278b9`）不同，安装 `root.103` 前必须
先卸载旧版，本地配置与数据会一起丢失。

产物在 `dist/Bettbox-<version>-root.<ROOT_REV>-android[-standard]-<ABI>.apk`，
其中 `<version>` 来自上游 tag（例如预发行版 `1.20.5-pre2-root.101`），
`<ABI>` 为 `arm64-v8a`、`armeabi-v7a`、`x86_64` 或 `universal`，命名与上游
`Bettbox-<version>-android-<abi>.apk` 对齐。`build.sh` 会为所选 ABI 编译
`libbettbox-root-tunfd.so`、复制对应 `vendor/<abi>/` 的三个 helper，并用
`BETTBOX_ABI_FILTERS`（0083 补丁）控制 Gradle 的 `abiFilters`，同时传
`--android-project-arg=disable-abi-filtering=true`，避免 Flutter 的
Gradle 插件在 `afterEvaluate` 里把 `abiFilters` 重置为全部 ABI。CI 按
上游矩阵构建全部 8 个变体（普通版/standard × 4 ABI），root.103 起不再
生成 slim 包。发布前用同一份清单校验：

```bash
scripts/verify-apk.sh --abis arm64-v8a dist/Bettbox-1.20.5-root.103-android-arm64-v8a.apk
scripts/verify-apk.sh --abis arm64-v8a,armeabi-v7a,x86_64 \
  dist/Bettbox-1.20.5-root.103-android-universal.apk
```

`verify-apk.sh` 检查包名、`<上游>-root.<n>` 版本名、指定 ABI 集合
（`--abis`，默认 `arm64-v8a`）、v2 签名与 root.103 release 证书
（SHA-256 `d7602d97…8201d`）、`zipalign -P 16 4`、所有 64 位 ABI
（arm64-v8a / x86_64）原生库的 16 KB ELF 对齐，以及每个打包 ABI 的
Flutter 引擎、核心库与全部四个 root helper（校验入口、`PT_INTERP` 与
ELF 机器类型匹配 ABI）。`build.sh` 在复制产物前自动运行同一份清单，
校验失败会中止构建，产物不会落盘。`build.sh` 会在 APK 旁写入同名的
`.sha256` sidecar（内容为相对文件名），重跑时覆盖旧值；CI 发布时还会
汇总全部 APK 生成与上游同名的 `sha256sums.txt`。

## 主机测试

hev 的 UID 解析、令牌加载与 SOCKS5 用户名格式化可以在主机上直接验证，
无需设备或 root：

```bash
scripts/test-hev-tproxy.sh
scripts/test-hev-tunnel.sh
```

脚本会先用对应的 `build-hev-*.sh --prepare` 在 `work/` 准备固定提交并
打好补丁。TPROXY 运行 `vendor/tests/hev-uid-test.c`；TUNNEL 运行同一份
UID/令牌测试以及 `vendor/tests/hev-tunnel-auth-test.c`。覆盖 32 位小写
十六进制令牌的精确匹配、空白裁剪、长度/字符集/缺失文件拒绝，
TCP/UDP、IPv4/IPv6（含通配地址绑定与 IPv4-mapped）的
`NETLINK_SOCK_DIAG` 归属查询，以及 `uid:<n>:<token>` 用户名/密码的
生成与拒绝路径。`WORK` 可覆盖源码树与构建产物目录。CI 的 `build.yml`
会在每次打包前运行两个脚本，补丁导致回归时直接失败。

签名：root.103 起必须设置 `ANDROID_KEYSTORE_BASE64`（base64 的 jks）、
`ANDROID_KEYSTORE_PASSWORD`、`ANDROID_KEY_ALIAS`、`ANDROID_KEY_PASSWORD`
生成 release 签名；缺少任一项时 `scripts/build.sh` 直接失败，Gradle 的
release 任务也不会回退 debug 签名。

## 跟随上游更新

交付构建由公开的 `bettbox-root` CI 镜像仓（GitHub Actions）执行；账号轮换
时镜像仓会迁移，当前地址见 `BUILD-NOTES.md` 的 Build location。
公开仓库的托管 runner 不计私有仓库分钟数，因此 CI 每 30 分钟检查一次上游
release；发现新版本就自动构建并发布更新：

- 取最新发布的上游 release（按 `published_at` 排序，包含预发行版本
  pre-release），只改前面的上游版本号；后面的 `root.N` 是补丁版本，
  跟随上游更新时保持不变（补丁栈变更才手动递增 `root_rev`）；
- 上游为预发行版本时，GitHub release 同样以 `--prerelease` 发布，APK
  versionName 与文件名保留 tag 里的预发行后缀（例如
  `1.20.5-pre2-root.101`）；
- 已构建过的上游 tag（`root-<tag>` 或 `root-<tag>-rN`）跳过；
- 也可以手动 `workflow_dispatch` 指定 `tag` 与 `root_rev` 重发。

上游改动碰到补丁上下文时 `git am --3way` 可能失败。此时在
`work/<tag>/Bettbox-<tag>` 里解决冲突、提交，然后：

```bash
# 在维护用的 Bettbox 克隆里重放补丁栈
git format-patch --binary --no-signature -o ../BettboxRoot/patches \
  95850991..HEAD -- . \
  ':(exclude)android/app/src/main/jniLibs/**' \
  ':(exclude)lib/models/generated/**' \
  ':(exclude)scripts/**'
```

注意补丁编号有历史空缺（缺少 0046、0048–0062），且 0035–0037 确实修改了
`lib/l10n/intl/messages_*.dart` 与 `lib/l10n/l10n.dart`；重放后要保留旧文件名
与 l10n 改动，逐个提交生成补丁，不要直接按连续编号覆盖。

并在 `VERSIONS.md` 里把上游基线提交更新为新的基线。

## CI secrets

| Secret | 用途 |
| --- | --- |
| `ANDROID_KEYSTORE_BASE64` | base64 编码的 release jks（必填） |
| `ANDROID_KEYSTORE_PASSWORD` | keystore 密码（必填） |
| `ANDROID_KEY_ALIAS` | key alias（当前 `bettbox-release`，必填） |
| `ANDROID_KEY_PASSWORD` | key 密码（必填） |

未配置时 `scripts/build.sh` 与 Gradle 的 release 任务都会失败，不再生成
debug 签名产物。当前 release 证书 SHA-256 为 `d7602d97…8201d`，与
root.102 及更早版本不同；从旧版升级必须先卸载。

## 已知限制

本仓库的已知限制如下：

- ROOT 模式只捕获本机流量（`iif lo` + 表 100），不走 VpnService；
- TUN (ROOT) 依赖 su 域向 App 通过 `SCM_RIGHTS` 传 fd；若设备
  SELinux/内核拒绝，启动阶段会自动改用 TUN2SOCKS，也可手动切换；
- REDIRECT 只代理 TCP（DNS 除外）：UDP 443 被 REJECT 后客户端回落 TCP，
  BT、游戏等纯 UDP 应用不可用；核心 DNS 监听不可用时 UDP/53 同样被
  REJECT（含发往路由器的局域网 DNS），只有经 REDIRECT 代理的 TCP DNS
  可用，依赖解析器回落 TCP；同时依赖内核 nat OUTPUT/REDIRECT 与 owner
  匹配，缺少 nat 表或 owner 模块时会回退 TUN2SOCKS；
- REDIRECT+TPROXY 的 IPv4 TCP 仍受 REDIRECT 限制，UDP/IPv6 依赖 TPROXY
  mark 与表 1088；与 netd 或其他代理模块的 mark 冲突时可能启动失败，失败
  会回退到 TUN2SOCKS；
- TPROXY / REDIRECT+TPROXY 的 TCP/UDP、TUN2SOCKS 以及 BPF2SOCKS 的
  TCP/UDP 已通过 `uid:` SOCKS5 用户名恢复归属；用户名里的令牌由 helper
  每次启动生成并写入 App 私有目录，防止本机其他 App 伪造 UID。UID 解析
  失败或令牌不可读时仍可正常代理，但该连接不归属；
- TUN(ROOT)/REDIRECT/hybrid 的 TCP 归属依赖 `/proc/net` 中仍存在的
  socket；连接在核心查询前已关闭，或 UID 没有对应包名（isolated/system）
  时仍可能为空。UDP 绑定通配地址时按本地端口兜底，`SO_REUSEPORT` 共用
  同一端口时可能取到其中一个所有者；
- 按应用分流在连接建立时写入。root.29 起会自动重装捕获层使其生效；
  root.103 起由 provider 在有效选择变化后防抖热重载，但重装瞬间的现有
  连接会断开重连，排序/过滤/手动文本等展示性改动不触发重装；代理未运行
  时仍在下一次启动生效。BPF2SOCKS 的 UID 列表上限为 8192（含绕过 UID），
  其余后端为 1024 个连续区间；
- 分流以 UID 为单位：声明了同一 `sharedUserId` 的多个包会一起被选中或
  排除；工作资料/多用户里的 App UID 与主用户不同，需在对应资料内配置；
- root.32 的 root helper 误按 4KB 页对齐链接，Android 15 的 16KB 页
  设备上 TUN(ROOT) 可能启动失败并回退 TUN2SOCKS；root.33 起固定
  16KB 对齐，并在构建时校验包内所有 64 位（arm64-v8a / x86_64）原生库。
- 热点共享捕获只覆盖上述接口转发的 TCP/UDP，不代理 ICMP；IPv4 DNS 被
  DNAT 到核心，IPv6 的链路本地/ULA DNS 与 DHCP、mDNS、组播等本地目标
  仍直连。MAC 过滤只决定客户端是否进入代理，不阻断其上网；客户端可
  随机化或伪造 MAC，不能把该过滤当作强安全边界。客户端扫描依赖
  `ip neigh show` 与内核邻居表：刚连上但尚未通信的客户端、长时间无流量
  的条目可能不显示；设备缺少 `ip` 或 ROOT 拒绝 su 时会提示扫描失败，
  仍可手动输入 MAC。
- ICMP 不走代理；TUN2SOCKS、TUN (ROOT)、TPROXY 与 hybrid 已同时劫持
  IPv4/IPv6 DNS；纯 REDIRECT 不能代理 IPv6（TCP/UDP 443/DNS 被 REJECT，
  强制回落 IPv4）。root.30/root.31 起，当前网络仅有 IPv6 而没有 IPv4 时，
  启动、热切换或网络变化后会自动改用 TUN2SOCKS，避免 REDIRECT 拒绝
  IPv6 后无网可用。

## 许可

- 上游 Bettbox：见其仓库许可证。
- `vendor/<abi>/libhev-socks5-tunnel-cli.so`（arm64-v8a、armeabi-v7a、
  x86_64）：由 https://github.com/heiher/hev-socks5-tunnel 的 2.21.0 标签
  （MIT）加本地 UID 认证补丁后重新编译，源码固定提交与可复现哈希见
  `vendor/NOTICE.md`。
- `vendor/<abi>/libhev-socks5-tproxy-cli.so`（arm64-v8a、armeabi-v7a、
  x86_64）：由 https://github.com/heiher/hev-socks5-tproxy 的固定提交
  （MIT）加本地 UID 认证补丁后重新编译。
- `vendor/<abi>/libbpf2socks.so`（arm64-v8a、armeabi-v7a、x86_64）：来自
  Asterisk4Magisk/bpf2socks（GPL-3.0），再分发 APK 时需保留来源说明并
  提供对应源码或书面要约。
