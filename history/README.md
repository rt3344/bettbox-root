# root-line 提交历史（导入前）

`root-line-v1.20.4-28.bundle` 是 2026-12-13 交付 root.28 时从构建工作树导出的
真实代码提交历史：上游 v1.20.4（`5ddc7f0`）之上的 28 个提交，HEAD 为
`aba8f28b55198e51944d026c2289b1a817f8d972`（root.28）。

- 大小 88K，sha256 `7fffe31ee80557a05a90228682113cd8ad2a4a4d85fa3f2545f42391e984c3ff`
- 内容：每轮 root 补丁对 Kotlin / C / shell 的实际改动与提交说明；不含
  `patches/` 目录本身（补丁栈在仓库根目录）。
- bundle 以 v1.20.4 为前置提交，恢复时先克隆该 tag：

```
git clone --branch v1.20.4 --depth 1 \
  https://github.com/appshubcc/Bettbox.git Bettbox-src
cd Bettbox-src
git bundle verify ../history/root-line-v1.20.4-28.bundle
git fetch ../history/root-line-v1.20.4-28.bundle HEAD:root-line
git checkout root-line
```

恢复后 `git log --oneline v1.20.4..root-line` 应显示 28 个提交。之后每轮交付在
本仓库打 `root.N` tag；构建仍从 `patches/` 重放，bundle 只用于追溯代码演进。

另有一份 2026-12-13 通过 Telegram 导入的 work 树快照
`incoming/work-cc244624-root.23.bundle`（root.23，另带 50 个上游提交，但
shallow 边界缺失），来源与恢复方式见 `incoming/README.md`。它不包含 root.24+
的改动，只作留档。
