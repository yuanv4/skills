---
name: ops-<legacy-tool>
description: Safely inspect, troubleshoot, and operate the single-host <legacy-tool> on <cloud-provider> cloud-host (<cloud-host> / tailnet <tailnet-ip>). Use for health checks, stack/Compose changes, deploy verification, Core/Periphery/Mongo maintenance, or update checks that appear to do nothing. Not for NAS Compose operations.
---

# Ops <legacy-tool> — cloud-host

## 边界与安全约束

- 仅管理 **cloud-host 上的 <legacy-tool> 和工作负载**。NAS 操作使用 `ops-nas-compose`。
- **先读后改**：先核实主机、资源和当前配置；说明目标、影响、精确命令、备份与回滚方法，取得明确批准后才执行变更。不要把变更藏在巡检命令里。
- `deploy`、通用 `call write/execute`、拉取镜像、重启、编辑配置均不是只读。`check` 不部署，但会写检测缓存并发起 registry 请求，也需说明后执行。
- `DestroyStack`、`Prune*`、删除镜像/卷/目录等破坏性操作，必须先列出受影响对象并单独确认。验证通过前保留旧镜像、配置和备份；禁止 `down -v` 作为常规修复。
- 不打印密码、JWT、`compose.env`、完整 Stack `environment`；日志和原始 API 返回也可能含密钥，分享前脱敏。禁止 `bash -x` 运行 API helper。
- Core 仅绑定 tailnet：`<tailnet-ip>:9120:9120`，不要改成公网或 `0.0.0.0`。

**资料时效**：部署信息和实测证据来自 **2026-09-23** 的历史记录，不代表当前在线状态。本地整理/测试不构成线上复核；操作前重新确认版本、配置和资源清单。

## 最短路径

先阅读 [API 与脚本](references/api.md) 的凭据与返回约束，再按任务选择参考。将 `SKILL_DIR` 替换为本 `SKILL.md` 所在目录的绝对路径；不要依赖某台机器的技能安装路径：

```sh
SKILL_DIR='/absolute/path/to/ops-<legacy-tool>'
cd "$SKILL_DIR" || exit 2
./scripts/<legacy-tool>-api.sh --help
# 确认目标、凭据接收方及访问范围后，按需查询
./scripts/<legacy-tool>-api.sh health
./scripts/<legacy-tool>-api.sh stacks
```

这些命令是任务模板，不因加载技能就自动执行。除 `--help` 外，查询可能登录并写入本地 JWT 缓存；不传参数也会执行 `health`。`health` 只是状态摘要，**退出 0 不代表应用健康或更新正常**。

按任务读取参考：

| 任务 | 必读 |
|---|---|
| SSH、拓扑、文件来源、备份、变更/回滚、<legacy-tool> 自身维护 | [操作手册](references/operations.md) |
| API 路由、helper 参数、凭据、返回结构、部署记录 | [API 与脚本](references/api.md) |
| 检测无更新、拉取被跳过、代理/超时、<reverse-proxy> 例外 | [更新排障](references/updates.md) |
| 需要历史测量值、迁移结论、源代码调查线索 | [历史证据](references/history.md) |

## 不可丢失的部署约束

| 项目 | 约束 |
|---|---|
| SSH | `ssh -F ~/.ssh/config <cloud-host>`；本机系统 SSH 配置曾有权限问题 |
| 控制平面 | Compose 项目 `<legacy-tool>`；容器 `<controller>-core` / `<legacy-tool>-periphery-1` / `<controller>-mongo` |
| <legacy-tool> 部署目录 | `/home/<user>/<legacy-tool>-deploy`，Compose 文件 `mongo.compose.yaml`、环境文件 `compose.env` |
| 工作负载目录 | `/home/<user>/<legacy-tool>/stacks/<name>/compose.yaml`；宿主机文件是 Compose 配置来源 |
| 环境变量来源 | <legacy-tool> Stack 的 `config.environment`；部署生成 `.env`，不要手改生成文件 |
| Periphery 根目录 | `/home/<user>/<legacy-tool>`，容器内外必须使用同一路径挂载 |
| 检测网络 | Periphery 代理 `http://<tailnet-ip>:7891`；依赖桌面在线，须复核可达性 |
| 应用更新网络 | Docker **daemon** 拉取镜像，与 Periphery 检测代理是两条路径 |

Periphery 的大小写代理变量需保持一致；`NO_PROXY` / `no_proxy` 至少保留：

```text
localhost,127.0.0.1,core,mongo,<controller>-core,<controller>-mongo,<tailnet-ip>,<registry-mirror>,<link-local-ip>
```

**`core` 不能遗漏**：`PERIPHERY_CORE_ADDRESS=ws://core:9120`，否则控制连接可能进入代理并中断。

## 更新验证：必须区分三件事

1. **检测成功**：经批准执行 `check <stack>`，核对同一时间窗口的 Core 日志及 `info.latest_services[].image_digest`。`update_available=false` 不能证明成功；旧 digest 也不能证明本次成功。
2. **确实拉取**：经批准部署后，跟踪该次 `GetUpdate` 至终态，检查整体结果及各阶段日志；`Compose Pull` 应为 `Pulling → Pulled`，不是 `Skipped`。
3. **运行正确**：核对容器镜像 ID、状态、健康检查、应用日志/业务探针；digest 未变化时容器不重建可能完全正常。

历史记录中的五个 registry-backed 栈为 `<service>`（名称拼写如此）、`cliproxyapi`、`<tunnel>`、`<service>`、`<service>`；不要把该清单当作当前库存。历史修复移除了它们的 `pull_policy: never`，不要无故加回。

**历史已知例外：`<reverse-proxy>`** 使用本地镜像 `<reverse-proxy>-cloudflare:2.11.4`，无上游仓库。核实仍采用该方案时，保留 `pull_policy: never`，`auto_pull` / `auto_update` / `poll_for_updates` 均关闭。不要用手动检测失败来“修复”它，也不要擅自启用自动拉取。

## 交付要求

汇报主机/目标、实际执行的命令、操作 ID、验证证据、备份位置和未解决风险。明确区分历史记录、本次只读观察、本次已执行变更；没有线上验证就不要宣称线上已修复。

离线验证（不访问服务器）：

```sh
bash -n scripts/<legacy-tool>-api.sh
python3 -m unittest discover -s tests -v
# 如已安装：shellcheck scripts/<legacy-tool>-api.sh
```
