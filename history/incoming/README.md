# 外部导入的 work 树快照（root.23）

`work-cc244624-root.23.bundle` 是 2026-12-13 04:50 通过 Telegram 收到的 git
bundle。原文件名
`targets-BettboxRoot-work-Bettbox-v1.20.4-2063d3b02e24-all.bundle`，
10,991,239 字节，sha256
`6d939782ced28cb09aabbb8273393ce3cedbff2bda51e972b7af7139771dec66`。

## 内容

- refs 只有两个：annotated tag `refs/tags/v1.20.4`
  （`7aacc7f5…` → `5ddc7f0`）和 detached `HEAD` `cc2446242996`。
  附言里的“全部分支”不成立，实际没有分支 ref。
- `cc244624` 是 v1.20.4 之上的第 23 个 root 提交
  （`root: authenticate BPF2SOCKS UID claims with a per-run token`，对应
  `patches/0023-root-bpf2socks-uid-token.patch`）。
- 该提交的树 `0ccfae52…` 与构建工作树里的 `f042972` 完全一致，所以内容是
  **root.23** 的快照，不含 root.24-root.28（TUN2SOCKS 归属、IPv6 DNS、
  TPROXY/Hybrid IPv6、UID 查询补洞、按应用访问控制）的改动。
- 除 23 个 root 提交外，bundle 还带了上游 v1.20.4 之前的 50 个提交
  （`d564dafc` "Delay auto connect until network ready" 一直到 `5ddc7f0`）。

## 缺陷与恢复

bundle 从 shallow 克隆导出，但没有记录 shallow 边界：`git bundle verify`
会通过，可是 `git clone` 或在浅克隆里 `git fetch` 会报
`Could not read 22991dee…`，因为 `d564dafc` 的父提交 `22991dee`
（"Bump version"）不在包里。

它仍可在有足够上游历史的克隆里使用（`22991dee` 是上游真实提交）：

```sh
git clone --branch v1.20.4 --depth 60 \
  https://github.com/appshubcc/Bettbox.git Bettbox-src
cd Bettbox-src
git fetch --no-tags \
  ../history/incoming/work-cc244624-root.23.bundle HEAD:incoming
git log --oneline incoming
```

2026-12-13 已按上述步骤验证：`--depth 60` 的克隆包含 `22991dee`，fetch
成功，`incoming` 可遍历（测试仓库共 83 个提交）。

## 用途

仅作来源留档；构建仍从 `patches/` 重放，root.28 是最新交付。该快照没有需要
合并的新代码，也没有改动工作树。
