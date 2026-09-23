# 更新排障：检测、拉取、运行分开判断

此处的网络与实现细节来源于 2026-09-23 的调查；版本变化后重新核实。[历史证据](history.md)保留测量与调查线索。所有变更遵循 [审批规则](../SKILL.md)。

## 目录

- [快速定位](#快速定位)
- [路径一：Periphery 检测 registry digest](#路径一periphery-检测-registry-digest)
- [路径二：Docker daemon 拉取并应用](#路径二docker-daemon-拉取并应用)
- [两个必须保留的例外说明](#两个必须保留的例外说明)

## 快速定位

| 现象 | 优先检查 | 不要据此推断 |
|---|---|---|
| `check` 返回 false | 同一次检查的 Core 日志、完整 Stack 的 digest、代理耗时 | “没有更新”或“检测成功” |
| 部署后 digest 为 null | 重新执行获准的 check，等待完成后再读 | “网络一定坏了” |
| 检测有更新但容器没变化 | `auto_pull`、Compose pull policy、`GetUpdate` 拉取阶段、配置标签 | “<legacy-tool> 部署没执行” |
| `Compose Pull` 显示 Skipped | 宿主机 Compose 中的 `pull_policy: never` | “已经获取新镜像” |
| 拉取失败、未进入 up | registry / daemon 网络与凭据 | “应立即删掉旧容器重试” |
| <reverse-proxy> 手动检测报仓库不存在 | 确认仍为本地 `<reverse-proxy>-cloudflare` 镜像 | “需要开启自动拉取” |
| Periphery 断连 | `NO_PROXY` 是否含 `core`、Core 地址与日志 | “应该公开 Core 端口” |

## 路径一：Periphery 检测 registry digest

历史实现通过以下命令查询远端：

```sh
docker buildx imagetools inspect --format '{{json .Manifest}}' <image>
```

- 该路径直接访问 registry，不使用 Docker daemon 的 `registry-mirrors`。
- 此主机曾出现 Docker Hub DNS 异常和连接超时；历史代码在 digest 查询处设 **10 秒**超时（并非全局超时）。不要靠未经当前版本证实的 `custom_timeout` 配置修复。
- Periphery 的 `HTTP_PROXY` / `HTTPS_PROXY` 和小写变量指向 `http://<tailnet-ip>:7891`，即桌面 `yuanv4-wujie14xa`。桌面离线或代理变慢会影响检测，不直接停止已经运行的工作负载。
- 代理配置在 `/home/<user>/<legacy-tool>-deploy/mongo.compose.yaml` 的 `periphery` 服务。仅针对检测问题，不给 Core/Mongo 加代理。
- 必须保留 [入口文档](../SKILL.md)中的 `NO_PROXY` 清单，尤其 `core` 以及<cloud-provider>内网 mirror 地址；大小写变量一致。
- 改代理后只重建 Periphery，确认 WebSocket 重连和 Server 连通，再验证检测。操作模板见[维护手册](operations.md#<legacy-tool>-自身维护)。

更换代理节点不仅是替换 URL：先验证新节点的可用性、认证、tailnet 可达性和延迟，再审批变更，并保留旧配置用于回滚。

### 检测的双重证据

1. 记录此次检查开始的 UTC 时间（RFC3339 带 `Z`）。经批准执行单个目标的 `check`。
2. 检查**该时间之后** Core 的日志，按 Stack/Service 关联，确认没有 timeout、认证、DNS 或 registry 错误。不要只搜 timeout。
3. 查询检查后的完整 Stack，投影非敏感字段，不落盘完整配置：

   ```sh
   ./scripts/<legacy-tool>-api.sh call read ListFullStacks '{}' |
     jq -r '.[] | .name as $stack | (.info.latest_services // [])[] |
       [$stack, .service_name, .image_digest] | @tsv'
   ```

4. registry-backed 服务应出现 `<image>@sha256:…`。**缓存中的已有 digest 不是本次成功的充分证据**：同时核对操作时序、日志及当前版本可用的检查时间字段。

历史实例的 `CheckStackForUpdate` 对服务检测失败仍返回 `update_available=false`，没有能区分失败的 error 字段。HTTP 200 也无法解决这个业务语义陷阱。

日志读取示例（在 SSH 远端执行）：

```sh
sudo docker logs --since <UTC-RFC3339-with-Z> <controller>-core
```

不要沿用历史日期或宽泛的 `--since 30m` 跨过修复时间。主机历史时区为 UTC+8、容器日志为 UTC；时间戳显式带 `Z`。`grep -c` 无匹配会返回退出码 1，应区分“零匹配”和 SSH/日志命令失败。

`DeployStack` 在历史实例中会重建缓存并把 `image_digest` 重置为 null；部署后应先完成一次检测再判读。`ListStacks.info.services[].latest_image` 不是可靠证据。

## 路径二：Docker daemon 拉取并应用

历史实现根据 `config.auto_pull` 先执行：

```sh
docker compose -p X -f Y --env-file Z pull
# pull 成功后才继续
docker compose -p X -f Y --env-file Z up -d
```

- 独立的 `compose pull` 遵循 `pull_policy: never`；这会静默 Skipped，检测成功也无法应用新镜像。
- `up -d --pull always` 会覆盖 policy，但 <legacy-tool> 历史路径没有用此标志；不能用它证明 <legacy-tool> 路径可用。
- 历史 pull/up 调用没有配置命令超时，因此 60 多秒的 pull 未被 10 秒杀掉。**只表示当时实现**；客户端、代理、未来服务端版本仍可能存在其他超时。
- pull 失败会中止部署，因此移除 `never` 前先确认镜像确实有可用上游和认证。registry 的 401 challenge 通常是正常认证流程，不等于不通。
- daemon 的 Hub 拉取通过<cloud-provider> mirror，Periphery 容器代理不会自动配置 daemon。不要为加速而顺手修改 `docker.service` 或 `/etc/hosts`：这是主机级网络变更，可能影响全部栈，需独立诊断和审批。

历史修复为五个 registry-backed 栈移除了 `never`，保留 <reverse-proxy>。当前策略可只读盘点：

```sh
ssh -F ~/.ssh/config <cloud-host> \
  'for d in /home/<user>/<legacy-tool>/stacks/*/; do printf "%s: " "$(basename "$d")"; sudo grep -hE "^[[:space:]]*pull_policy:" "$d/compose.yaml"; done'
```

这是人工查看用命令，`grep` 无匹配可能使退出码为 1；没有输出不等于文件一定可读，也不等于多文件合并后的策略已验证。继续检查错误信息、实际 `file_paths` 和 Compose 配置。

### 验收应用结果

保存部署 ID，按 [API 手册](api.md#部署结果) 跟踪到终态。核对 `Compose Pull` 的真实输出和 `Compose Up` 结果，然后比对运行镜像、健康和业务探针。

- `Pulled` 说明拉取路径实际执行；相同 digest 无需重建容器。
- 镜像 ID、registry manifest digest 与多架构 manifest-list digest **不是普遍可直接互比的值**。先确认对象类型与平台；历史个例的相等不能当作一般不变量。
- **推送新标签不自动修改 Stack 的 image 引用**：`:latest` 等可变标签需要发布到栈引用的同一 tag 才能被检测；固定版本 tag 则需批准更新 Compose 引用并部署。不要“push 任意新 tag 然后等自动更新”。

## 两个必须保留的例外说明

### <reverse-proxy>：本地构建，无 registry 上游

历史镜像 `<reverse-proxy>-cloudflare:2.11.4`，构建来源 `/home/<user>/<reverse-proxy>/Dockerfile`。保持 `pull_policy: never` 和三个关闭项：`auto_pull`、`auto_update`、`poll_for_updates`。

历史手动 check 会检查所有服务，即使配置了 `auto_update_skip_services`，因而出现仓库不存在警告是预期的。未来可以单独设计 <legacy-tool> Build resource，但不能据此认为当前已建好或已授权构建/部署。

### <service>：来自 Docker Hub，不是本地构建

名称确为 `<service>`。历史引用 `yuanv4/<service>:latest`，在别处构建推送，主机只拉取；`/home/<user>/<service>` 是数据目录而非 build context。不要因为存在同名目录就关闭拉取或改成本地构建。
