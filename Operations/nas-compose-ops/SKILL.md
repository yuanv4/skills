---
name: nas-compose-ops
description: Safely inspect, deploy, restart, troubleshoot, and roll back Docker Compose projects on the Synology NAS Synology NAS (SSH alias <nas-ssh-alias>, deployment root /volume/<pool>/docker). Use for Container Manager / Compose access, project configuration, health checks, and bounded recovery. Not for cloud-host <legacy-tool> or general DSM administration.
---

# Synology NAS Compose Ops

## 范围与事实边界

- 目标 NAS：SSH 别名 **`<nas-ssh-alias>`**；约定部署根目录 **`/volume/<pool>/docker`**。
- 本技能只覆盖 NAS 上的 **Compose 工作负载**。<cloud-provider> cloud-host 的 <legacy-tool> 使用 `<legacy-tool>-ops`；DSM 升级、存储池/RAID 修复、账号及 sudoers 调整不属于本技能。
- 主机别名和目录是操作约定，不是实时盘点结果。**不预设任何项目、容器、镜像或备份存在**；历史 <legacy-controller>/其他工具的退役记录不能当作当前库存，也不能作为重新部署依据。
- 旧技能名 `nas-safe-compose-deploy` 已重命名；执行时使用当前技能目录，不依赖旧路径。

## 不可越过的安全边界

1. **只用 Compose 管理工作负载**，不使用临时 `docker run`、直接 `docker restart` 或 DSM UI 与 Compose 混改同一项目。只读 `docker ps/inspect/logs` 可以用于盘点。
2. Docker 通过 **sudoers 白名单**访问：仅使用已允许的绝对路径和 `sudo -n`。直接 socket 访问或其他 sudo 命令被拒绝可能是预期，不改 sudoers、不改 socket 权限、不加 docker 组。
3. 不请求 sudo 密码，不打印/复制私钥。受保护的部署身份只使用项目提供的引用；SSH 使用 `BatchMode=yes`，指定专用身份时加 `IdentitiesOnly=yes`。不关闭 host-key 检查。
4. 不借 root 容器、挂载宿主机目录、特权服务、Docker exec 等方式绕过文件或 sudo 权限。需要白名单外权限时停止，交由有权限的操作者按独立流程处理。
5. **先盘点，再审批，再变更，再验证**。审批必须明确 NAS、项目、服务、命令、影响和回滚条件。`pull` / `build` 也会改变状态，不算只读预检。
6. 不额外加入 `--build`、`--force-recreate`、`--remove-orphans`、`down`、prune 或无关服务。删除卷/镜像/目录等破坏性操作单独列明对象并取得批准；`down -v` 不是常规修复。
7. 验收前保留旧镜像、配置、必要数据备份和失败证据。不展示完整插值配置、`.env`、容器环境变量或密钥；日志和健康检查输出也需脱敏。

## 任务入口

先阅读对应参考；其中命令是**执行时的模板**，不是加载技能就自动运行的任务。

| 任务 | 参考 |
|---|---|
| SSH / 白名单 / Compose 引擎选择 / 项目身份 | [访问与项目上下文](references/access.md) |
| 预检 / 变更审批 / 部署 / 验收 / 回滚 / 常见故障 | [操作手册](references/runbook.md) |

最短流程：

1. 确认本地 SSH 配置中的 `<nas-ssh-alias>` 指向预期 NAS，使用该配置连接；先检查主机身份和允许的 Compose 版本。
2. 确认项目目录、Compose 文件及覆盖文件顺序、项目名、环境变量来源和数据挂载。**不存在就停止确认任务**，不要自动创建目录或把空 NAS 当作故障。
3. 用同一套上下文执行 `config --quiet`、`ps`、限定范围日志，核实磁盘空间、镜像和数据恢复路径。
4. 说明并获准精确变更；只执行获准的命令，随后单独验收。失败或结果不确定时先停，不重复部署、清理或自动回滚。

## 必须区分的结果

- `config --quiet` 通过：配置可解析；**不证明镜像可拉取、路径可写或应用健康**。
- `restart`：重启已有容器；**不应用 Compose / 环境变量变更，也不切换到刚拉取的新镜像**。
- `up -d` 返回 0：Compose 命令完成；**不证明业务已就绪**。容器可能稍后退出，健康检查可能缺失或仍在 starting。
- `pull` 成功：镜像已获取；**不代表容器已使用它**。固定 tag 不会因推送任意新 tag 自动更新。
- 回滚配置：**不等于回滚镜像或数据**。可变 tag 与数据库迁移需要独立恢复方案。

## 交付

报告主机/项目/服务、实际命令、变更前后镜像与容器状态、健康/业务探针、备份位置及残余风险。明确区分历史信息、本次观察与已执行变更。

本技能为文档，不提供自动部署脚本。维护文档时校验 frontmatter、相对链接和 shell 示例语法；这些离线检查不能替代 NAS 实测。
