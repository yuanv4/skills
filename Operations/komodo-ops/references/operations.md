# 操作手册

以下为 2026-09-23 部署记录及操作约束；执行前读取实时状态。审批规则见 [SKILL.md](../SKILL.md)。

## 访问与拓扑

- 公网 SSH：`ssh -F ~/.ssh/config <cloud-host>`。不要因系统 SSH 配置权限错误而关闭 host-key 校验。
- UI/API：`http://<tailnet-ip>:9120`，仅 tailnet 可达。Core 不监听 `127.0.0.1:9120`，在服务器上也使用 tailnet 地址。
- `<reverse-proxy>`（历史端口 `*:8443`）、`<tunnel>`（`*:20241`）使用 host network；不要为了调试公开 Core。
- 管理账号 `admin`；初始密码文件 `/home/<user>/<legacy-tool>-deploy/INITIAL_ADMIN_PASSWORD.txt`（0600）。可能因后续轮换失效，不应打印验证。
- <legacy-tool> 配置：`/home/<user>/<legacy-tool>-deploy/compose.env`（0600），Compose 文件同目录 `mongo.compose.yaml`。
- `<legacy-tool>` 项目在 <legacy-tool> **之外**部署；镜像标记 `<legacy-tool>.skip`，维护时保留该标记并核实实际保护范围。

## 配置来源与接管规则

工作负载 Stack 的历史配置：

```text
files_on_host: true
run_directory: /home/<user>/<legacy-tool>/stacks/<name>
file_paths: ["compose.yaml"]
```

- 修改宿主机 `compose.yaml`，不要修改 UI 的 `file_contents` 来替代它。
- Stack `config.environment` 是变量来源。<legacy-tool> 部署时写入 `<run_dir>/.env`（root-owned，自动补末尾换行），再传给 `--env-file`；手动改 `.env` 会被覆盖。
- 第一次部署前 `.env` 可能不存在。不要把文件缺失误判为 YAML 错误，也不要为了验证而盲目部署。需要完整插值验证时，用经过批准的环境来源生成权限 0600 的临时文件并及时清理。
- Stack 名称必须匹配现有 Compose project name，或显式设置 `project_name`；否则可能创建第二套容器。
- `/home/<user>/<legacy-tool>` 必须在 Periphery 内外同路径挂载。
- 相同解析配置和相同镜像可能让 `up -d` 保持容器不变，但**不是无条件保证**：标签漂移、Compose 版本、环境变量、挂载或配置差异均可能触发重建。

## 标准变更流程

1. **只读盘点**：确认目标主机、Stack 配置、Compose project、容器 ID / `StartedAt` / `RestartCount` / 镜像 ID、健康状态和依赖。不要输出含密钥的完整 `docker inspect` 或 `docker compose config`。
2. **制定并审批**：列明要改的文件/字段、精确命令、停机风险、备份、成功标准和回滚路径。拉取镜像也是状态变更，不算只读预检。
3. **保存可恢复状态**：批准后备份 Compose 文件、Stack 配置（尤其 `environment`）及必要的数据库/卷数据。备份目录 0700、敏感文件 0600；记录位置，不打印内容。保留旧镜像或可拉取的旧 digest。数据库调度备份不等于工作负载卷和宿主机文件备份。
4. **最小变更并验证配置**：只改获准目标。对已有 `.env` 的工作负载，可在其目录执行：

   ```sh
   sudo docker compose -p <project> -f compose.yaml --env-file .env config --quiet
   ```

   `--no-interpolate` 只能用于部分静态检查，不能证明最终插值配置可运行。验证输出避免泄漏变量值。
5. **单独执行部署**：工作负载优先经 <legacy-tool> `DeployStack`，跟踪 [API 操作记录](api.md#部署结果)。不要将配置修改、部署、清理串成一个不透明命令。
6. **验收**：检查操作结果、每阶段日志、容器镜像与运行状态、业务探针、挂载/端口；与基线对比。
7. **失败则停止扩散**：保留现场和旧资源，报告失败阶段；按批准的回滚方案恢复。未获准的回滚操作也需要确认。

### 回滚注意事项

- 恢复备份 Compose 文件和 Stack `environment`，然后重新验证与部署；只恢复生成的 `.env` 不够。
- **可变标签不是回滚锚点**：自动拉取可能再次拿到新镜像。需要旧 digest/保留镜像，以及与之匹配的 `auto_pull` / pull policy 方案，单独确认后执行。
- 数据迁移可能不兼容旧版本。数据库/卷恢复是独立的高风险操作，先停写、确认备份可用性与版本兼容性，不可用容器回退代替数据恢复。
- 不执行未经验证的 prune；旧镜像和备份至少保留到验收通过。

## <legacy-tool> 自身维护

先记录当前 Core/Periphery/Mongo 镜像 ID 和版本、Compose 配置及数据库备份；数据库恢复能力需要另行验证。不要随意修改：

```text
<LEGACY_TOOL>_JWT_SECRET
<LEGACY_TOOL>_DATABASE_PASSWORD
<LEGACY_TOOL>_PERIPHERY_PUBLIC_KEY
<LEGACY_TOOL>_HOST
```

这些值关联会话、数据库认证与 Periphery 握手。不要为“整理”而重生成。

以下是**审批后在服务器执行**的命令模板，不是巡检步骤：

```sh
cd /home/<user>/<legacy-tool>-deploy
# 仅修改 Periphery 代理时，限定服务，避免触及其他组件
sudo docker compose -p <legacy-tool> -f mongo.compose.yaml --env-file compose.env up -d --no-deps periphery
```

整个控制平面的重建或升级需单独审批，不应默认执行无服务名的 `up -d`。拉取新 Core/Periphery 版本也需单独制定兼容性和回滚方案。

变更后单独验证：

```sh
sudo docker logs --since <UTC-RFC3339-with-Z> <legacy-tool>-periphery-1
sudo docker logs --since <UTC-RFC3339-with-Z> <controller>-core
```

Periphery 历史正常连接标志：

```text
Logged in to <legacy-tool> Core core:9120 websocket as Server cloud-host
```

同时经 API 确认 Server 连通、Stack 状态正常。只看这一行历史日志不构成当前健康证明。

## 调度与资源：运行前复核

历史日程：01:00 `Backup Core Database`、03:00 `Global Auto Update`、06:00 `Rotate Server Keys`。**执行时区未在原记录中充分确认**；从当前 Procedure/调度配置核实，不要直接按主机 UTC+8 推断。

历史环境：`<LEGACY_TOOL>_RESOURCE_POLL_INTERVAL=15-min`、`<LEGACY_TOOL>_MONITORING_INTERVAL=15-sec`。任务“启用”不等于执行成功，检查最近运行记录和实际备份文件。

历史 Compose CLI 为 v5.5.1，内存约 452 MiB（Mongo 297 + Core 78 + Periphery 77）。这些不是当前版本、资源预算或硬下限。内存限制是否生效应查容器 `HostConfig.Memory` / `docker stats`，不要只依赖 Compose 文本或旧 issue。
