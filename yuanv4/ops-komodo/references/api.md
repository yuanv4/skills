# API 与辅助脚本

路由/字段来自 2026-09-23 运行实例；升级后按实际实例确认。没有 `/api` 前缀。

## Helper

在技能目录运行 `./scripts/<legacy-tool>-api.sh`，无参数等同 `health`。

```sh
./scripts/<legacy-tool>-api.sh servers
./scripts/<legacy-tool>-api.sh stacks
./scripts/<legacy-tool>-api.sh containers
./scripts/<legacy-tool>-api.sh health
./scripts/<legacy-tool>-api.sh logs <stack> [tail]
./scripts/<legacy-tool>-api.sh clogs <container> [tail]
# 以下先说明目标与影响，取得批准
./scripts/<legacy-tool>-api.sh check <stack>
./scripts/<legacy-tool>-api.sh deploy <stack>
./scripts/<legacy-tool>-api.sh call <read|write|execute> <Operation> '[JSON-object]'
./scripts/<legacy-tool>-api.sh call <read|write|execute> <Operation> @/absolute/path/body.json
```

- `tail` 为正整数，默认 100。
- `check` 强制 `skip_auto_update:true`，只检测、不部署；它仍会更新检测缓存。脚本无法代替操作者的审批流程。
- 含敏感字段的请求使用权限 0600 的 `@file`。内联 JSON 会进入 shell 历史和脚本 argv，不适合密钥。
- `stacks` 仅输出摘要，不打印 `environment`；通用 `call` 和日志命令返回原始内容，**可能含密钥**。不要直接贴进对话或工单。
- `health` 不推断业务健康、不报告未经查询的调度；状态摘要成功只代表请求及解析成功。
- HTTP 非 2xx、网络失败、无效 JSON 返回非零；不会吞错为成功。只有 HTTP 401 会刷新 JWT 并重试一次；不会根据日志文本中的 “unauthorized” 误重放请求。
- **写请求超时不代表操作没执行**：查操作历史后再决定是否重试。脚本不重试 5xx/传输错误，避免重复变更。

### 配置与凭据

依赖 Bash、curl、jq、sha256sum 及常见 GNU 工具；远程取密码时需要 ssh。HTTP 请求禁用代理（tailnet 直连），不读取 `.curlrc`，不跟随重定向。

| 变量 | 默认 / 用途 |
|---|---|
| `<LEGACY_TOOL>_URL` | `http://<tailnet-ip>:9120`；只对可信 endpoint 使用 |
| `<LEGACY_TOOL>_USERNAME` | `admin` |
| `<LEGACY_TOOL>_SERVER` | `cloud-host` |
| `<LEGACY_TOOL>_TIMEOUT` | 单次请求 120 秒；不是服务端操作超时 |
| `<LEGACY_TOOL>_PASSWORD` | 优先使用；环境变量仍可能被同用户进程读取，优先考虑文件 |
| `<LEGACY_TOOL>_PASSWORD_FILE` | 本地密码文件；显式指定但不可读时直接失败，不回退 SSH |
| `<LEGACY_TOOL>_SSH_HOST` | `<cloud-host>` |
| `<LEGACY_TOOL>_REMOTE_PASSWORD_FILE` | `/home/<user>/<legacy-tool>-deploy/INITIAL_ADMIN_PASSWORD.txt` |
| `<LEGACY_TOOL>_SSH_OPTS` | 可选空白分隔 SSH 参数；不支持在值内用引号模拟 shell 参数分组 |
| `XDG_CACHE_HOME` | 默认 `$HOME/.cache`，缓存子目录 `<legacy-tool>-ops` |

凭据顺序：环境密码 → 显式本地密码文件 → SSH 读取远程密码文件。密码经 stdin 写登录 JSON；JWT 经受限权限 curl config 传递，不进入 jq/curl argv。

缓存按 **URL + 用户名** 分区，目录 0700、JWT 文件 0600，原子写入。最多复用约 6 小时，服务端提前失效由 HTTP 401 触发一次刷新；不解析 JWT 来假定其有效。换目标 URL 就是改变凭据接收方，必须先确认可信。不要高并发冷启动 helper，当前未对多个进程的登录加锁；历史实例限制 15 秒内 5 次登录。

临时文件在父进程创建的 0700 目录中，文件默认 0600，正常退出、INT、TERM 清理；SIGKILL/断电无法保证清理。不要用 `bash -x`，也不要复制缓存到仓库。旧版未分区缓存 `jwt` 不再读取；需要注销时删除相应本地缓存，服务端会话是否撤销另行处理。

## 路由速查

登录：`POST /auth/login/LoginLocalUser`，请求 `{username,password}`，响应 `{type:"Jwt",data:{jwt}}`；后续头 `Authorization: Bearer <jwt>`。

| 用途 | group | Operation / 请求要点 |
|---|---|---|
| Server | read | `ListServers {}` |
| Stack 状态 | read | `ListStacks {}` |
| 完整 Stack 配置 | read | `ListFullStacks {}`，含敏感 environment |
| 容器 / 日志 | read | `ListContainers {server}` / `GetContainerLog {server,container,tail}` |
| Stack 日志 | read | `GetStackLog {stack,services:[names],tail}`；services 必须提供 |
| 单次操作记录 | read | `GetUpdate {id:"<hex>"}`；id 是字符串，不是 `$oid` 对象 |
| 操作历史 | read | `ListUpdates {}` |
| 创建/更新/重命名 | write | `CreateStack` / `UpdateStack` / `RenameStack` |
| 检测镜像更新 | **write** | `CheckStackForUpdate {stack,skip_auto_update:true}` |
| 部署 | execute | `DeployStack` / `DeployStackIfChanged` |
| 启停 | execute | `RestartStack` / `StopStack` / `StartStack` |
| 高风险清理 | execute | `PruneImages` / `PruneSystem` 等，先盘点、单独审批 |

历史实例的 `GET /docs` 返回 HTML，完整 OpenAPI 位于 `<script id="api-reference" type="application/json">`；并非 `/api/docs` 或 `/openapi.json`。升级后若 schema 不符，先读该实例文档，不猜参数反复提交写请求。

### 返回结构陷阱

- `ListServers` / `ListStacks`：`.id` 字符串；`ListFullStacks`：`._id = {"$oid":"…"}`。
- `ListStacks`：`info.state`、`info.services`；`ListFullStacks`：`config.*`、`info.latest_services`。helper 按名称关联，不假设单个响应包含所有字段。
- `info.services` 是对象数组，字段包括 `service`、`image`、`latest_image`、`update_available`，不是服务名字符串数组。
- 检测证据是 `info.latest_services[].image_digest`，不是 `info.services[].latest_image`（历史实例该字段一直 null）。

## 部署结果

`DeployStack` 响应包含 `_id.$oid`。提交成功不等于部署成功；保存 ID，有限频率轮询，例如每 2–5 秒一次、总等待上限由操作者确定：

```sh
./scripts/<legacy-tool>-api.sh call read GetUpdate '{"id":"<hex operation id>"}'
```

历史记录以 `status=Complete` 表示结束，但**结束不等于成功**。检查实际实例的成功/错误字段（若有）及每阶段日志；不认识的状态先查 schema，不能无限轮询。客户端等待超限也不代表服务端操作失败或终止，不要重复部署。

典型阶段：`Write Environment File` → `Compose Config` → `Compose Pull` → `Compose Up`。`auto_pull=false` 时可能没有拉取阶段；`Skipped` 不能当成 `Pulled`。

找不到 ID 时，`ListUpdates {}` 历史结构为 `{updates:[{id,operation,status,target}]}`，其中 `id` 是 24 字符字符串。按目标、操作和时间确认是哪一次，再查询详情，不要随便选择“最近一条”。
