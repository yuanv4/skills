# 历史证据与迁移背景

**观察日期：2026-09-23。** 本文件是旧技能记录的整理，不是本次线上复测。原记录没有保存完整版本号、commit SHA 或原始日志附件；源码行号与 issue 仅作调查线索，升级后必须复核。日常操作从 [SKILL.md](../SKILL.md) 开始。

## 两个独立故障与修复

1. **检测失败**：Periphery 的 buildx 查询直连 Docker Hub，被异常 DNS/网络阻断；给 Periphery 配置桌面代理后恢复。
   - 历史备份：`/home/<user>/<legacy-tool>-deploy/backups/mongo.compose.yaml.bak-<ts>`。
2. **检测后不应用**：六个栈都有 `pull_policy: never`，Compose pull 被跳过；移除五个有 registry 上游的栈的此项，保留 <reverse-proxy>。
   - 历史备份：`/home/<user>/<legacy-tool>-deploy/backups/stacks-<ts>/*.compose.yaml`。

`<ts>` 是命名模式，不是已确认存在的具体备份路径。恢复前检查文件存在、内容和时间，不能直接复制占位符。

### 检测路径测量

| 探针 | 当时直连 | 当时经代理 |
|---|---|---|
| `registry-1.docker.io/v2/` | HTTP 000，超时 | 401 / 0.63 秒 |
| `auth.docker.io/token` | HTTP 000，超时 | 200 / 0.36 秒 |
| host 上 buildx inspect | 30.1 秒失败 | 3.65 秒成功 |
| Periphery 容器内同一命令 | 30.1 秒失败 | 3.46 秒成功 |
| <cloud-provider> mirror manifest | 0.89 秒 | 0.89 秒 |
| 本地 RepoDigests inspect | 0.065 秒 | 0.065 秒 |

Periphery 内连续五次为 3.4 / 3.4 / 3.4 / 3.9 / 4.5 秒，当时有约两倍余量。单独命令的约 30 秒网络等待不等于 <legacy-tool> 调用能等那么久：后者在当时实现中 10 秒终止。

DNS 观察并不稳定：早期三个 Hub 域名落到 `2a03:2880::/32`，后续 `registry-1.docker.io` 出现 `<observed-ip>`；旧记录将其归为 DNS 污染。不要把这些历史地址固定进 hosts 文件。

<cloud-provider> mirror `<registry-mirror> → <link-local-ip>` 和 `docker.cnb.cool → <link-local-ip>` 当时 TCP 443 约 0.01 秒可达；直接 Hub 不通。`docker.cnb.cool` 正常走 401 Bearer challenge → token → manifest 200。

### 应用路径测量

已有镜像的三组 `docker compose pull` 对照：无 policy / `missing` 均 `Pulling → Pulled`；`never` 为 `Skipped`。`up -d --pull always` 另有覆盖规则，不是同一路径。

`<service>` 操作记录原文摘要：

```text
cmd=docker compose -p <service> -f compose.yaml --env-file .env pull
before: Image xream/<service>:2.39.9 Skipped
after:  Image xream/<service>:2.39.9 Pulling
        Image xream/<service>:2.39.9 Pulled
```

| Stack | 部署耗时 | Compose Pull | 当时容器结果 |
|---|---|---|---|
| <service> | 36 秒 | Pulled | 未变化 |
| <service> | 67 秒 | Pulled | 未变化 |
| <tunnel> | 6 秒 | Pulled | 未变化 |
| <service> | 6 秒 | Pulled | 未变化 |
| cliproxyapi | 67 秒 | Pulled | 未变化 |

当时镜像已是同版，容器 ID / StartedAt / RestartCount 不变符合预期。长等待被归因为 daemon Hub 路径先停顿、后回退 mirror；另一次 `hello-world` 拉取耗时约 62 秒。该记录不保证以后部署一定不重建、不超时。

旧文档曾把 `<service>` 当成本地构建，此结论已纠正：它来自 Hub `yuanv4/<service>`。旧记录提到运行 image ID、RepoDigest、远端 digest 相等；由于对象/平台元数据不完整，不应把三类 digest 直接相等用作通用验证方法。

### 源码 / issue 调查线索（未固定 revision）

- `bin/periphery/src/docker/image.rs`：`get_image_digest_from_registry`，原记录约 192–201 行，buildx 查询及 10 秒超时。
- `bin/periphery/src/api/compose.rs`：原记录约 673 行，先 pull，失败不继续部署。
- `lib/command/src/options.rs`：当时 `CommandOptions::default()` 的 `timeout: None`。
- <legacy-tool> issues #1353 / #810 / #1278：超时相关；#1128：Compose 内存限制相关。它们不是当前版本仍有问题的证据。

## 其他部署经验：不是永久保证

- 当时 ghcr.io manifests 可访问，但 blob CDN 卡住；改用 Docker Hub `moghtech/<legacy-tool>-core:2` / `moghtech/<legacy-tool>-periphery:2`，记录中镜像 ID 相同。浮动 tag 会变，不能推断未来始终相同；切换 registry 前检查 digest/平台与可拉取性。
- Mongo/Core/Periphery 总内存约 452 MiB。旧记录从 WiredTiger 0.25 GB cache floor 推导“总内存无法更低”，并称 FerretDB 为唯一办法；这是过强结论，已不作为操作建议。数据库替换涉及兼容性、数据恢复和架构评估，不能当作调参。
- <legacy-controller> Manager 当时在 NAS，registry 网络较好；<legacy-tool> 在工作负载侧 Periphery 查询，故网络路径改变。检测质量取决于**实际发起查询的节点**，不是笼统的“控制平面位置”。

## <legacy-controller> 退役背景

2026-09-23 记录确认 <legacy-controller> Manager、cloud-host edge agent、关联镜像/卷、桌面 CLI/配置和迁移副本均被删除。不要以“回退 <legacy-controller>”作为现有 <legacy-tool> 变更的回滚方案，也不要为此触碰 NAS。

值得保留的具体后果：

- `/home/<user>/<legacy-controller>-projects-backup`（旧 Compose 和明文 `.env`）已删除。
- `/home/<user>/<legacy-tool>-deploy/scripts/<legacy-tool>-migrate-stacks.sh` 仍引用该目录，**不能按原样重跑**。
- 当前恢复设计需要同时覆盖 Mongo 中的 <legacy-tool> 配置、`/home/<user>/<legacy-tool>/stacks/` 宿主机文件，以及各工作负载数据；不能依赖已删除的迁移副本。
- 历史 NAS 空目录、桌面全盘搜索无结果、提交是否 push 等只是当时状态，不作为当前事实维护。
- 退役不自动证明历史凭据从未泄漏；也不因删了文件就断言必须轮换。凭据是否仍被其他系统使用及是否暴露需单独确认。
