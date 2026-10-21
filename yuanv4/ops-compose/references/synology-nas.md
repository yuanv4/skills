# Synology NAS：NAS 访问与 Compose 操作

本文件仅适用于 Synology NAS Synology NAS。既有项目规则：管理工作负载使用 Compose，不与 DSM UI 混改同一项目，不直接 `docker restart`/`docker run`。不适用于 cloud-host。

## 访问与身份

执行获准远端任务前，在本地查看 `~/.ssh/config` 中 `<nas-ssh-alias>` 的有效配置及必要 Include，核验 HostName、User、Port、身份引用和可信 host key；不输出整份配置、不读取私钥。只使用 `BatchMode=yes`，不得关闭 host-key 检查、清除 known_hosts 或切换未知身份。

```sh
# 本地执行；目标与有效 SSH 配置须已核实。预期为登录远端的非交互会话；不改变远端状态。
ssh -F "$HOME/.ssh/config" -o BatchMode=yes <nas-ssh-alias>
```

- 有专用部署身份且已获准时，在实际连接中显式指定已核实的身份引用与 `IdentitiesOnly=yes`，只引用、不读密钥。
- 远端先 `hostname`、`id` 核实身份。身份不符、host key 未可信/变化或授权不清：停止连接，回报失败点；不换身份绕过。
- 不尝试交互 sudo 密码、`sudo -S`、提权 shell、修改 sudoers/socket 权限、加入 docker 组或通过特权容器绕过主机权限。

## 白名单 Compose 引擎

以下须在已核实为 Synology NAS 的远端 shell 执行；输入是固定允许路径，不需秘密。探测只运行非交互版本查询，预期选中一条引擎；探测失败看具体错误，不能继续改用未知二进制或安装替代品。

```sh
if sudo -n /usr/local/bin/docker compose version; then
  compose() { sudo -n /usr/local/bin/docker compose "$@"; }
elif sudo -n /var/packages/ContainerManager/target/usr/bin/docker-compose version; then
  compose() { sudo -n /var/packages/ContainerManager/target/usr/bin/docker-compose "$@"; }
else
  printf '%s\n' 'No usable allowlisted Compose command; stop and inspect errors.' >&2
  exit 2
fi
```

仅允许探测/使用上述两条路径，并遵守 NAS 的 `sudo -n` 白名单。区分密码需求、命令/plugin 不存在、执行权限错误；`version` 成功不证明 daemon 或后续子命令可用。选定后在基线、变更、恢复中固定同一引擎；按实测版本的 `--help` 核实选项，不假定 `--wait`、`--dry-run`、JSON 输出均支持。独立 SSH shell 不继承函数。

## 固定项目上下文

变更前核对实际项目根目录（历史常见路径 `/volume/<pool>/docker/<project>` 只是线索）、完整 `-f` 文件和顺序、project name、profiles、环境来源、服务、挂载及数据卷。实际路径/名称必须现场确认。目录名不证明项目身份；标签可提供线索但需与既有部署命令核验。

NAS 默认仅盘点已授权且已核实的 Compose 项目。先填实际 Compose project name（须由既有部署上下文/可信线索核实；<legacy-controller> 对象名不自动等于 Compose project name），再确保变量非空；过滤条件使用实际 Compose project 标签。预期仅返回名称、Compose 项目标签、镜像引用、状态。拒绝就停止该路径，不能换工具绕过。

```sh
PROJECT_NAME='<verified-compose-project-name>'
[ -n "$PROJECT_NAME" ] || { printf '%s\n' 'Compose project name is required' >&2; exit 2; }
sudo -n /usr/local/bin/docker ps -a \
  --filter "label=com.docker.compose.project=$PROJECT_NAME" \
  --format '{{.Names}}\t{{.Label "com.docker.compose.project"}}\t{{.Image}}\t{{.Status}}'
```

若已有确切容器 ID/名称且该单容器查询已获授权，可直接使用下方单容器 inspect 模板，不必先盘点项目。无过滤整机盘点是独立分支，仅在用户明确授权读取整机容器元数据时使用，不是默认回退；项目未知且无此授权时，先从已授权来源获取线索或补充授权。该分支仍仅返回必要字段：

```sh
sudo -n /usr/local/bin/docker ps -a \
  --format '{{.Names}}\t{{.Label "com.docker.compose.project"}}\t{{.Image}}\t{{.Status}}'
```

仅针对获准项目/确切容器进一步查询所需字段。模板中不取环境值、完整 labels 或完整 inspect：

```sh
# 远端；先将名称替换为已核实容器。预期为有限身份/生命周期字段；查询失败按权限/版本分流，不追加无界字段。
sudo -n /usr/local/bin/docker inspect --format \
  '{{.Name}} {{.Config.Image}} {{.Image}} {{.State.Status}} {{.State.StartedAt}} {{.RestartCount}}' \
  '<verified-container>'
```

### 单文件 Compose 上下文

在同一 NAS shell 用真实已核实输入定义并调用。只适用于实际只有一个文件且无额外 profile 等上下文的项目。预期所有 Compose 子命令使用一致项目/文件/环境；错误先停，不自动新建 `.env`。

```sh
PROJECT_ROOT='/volume/<pool>/docker/<verified-project>'
PROJECT_NAME='<verified-existing-project-name>'
COMPOSE_FILE="$PROJECT_ROOT/<verified-compose-file>"
ENV_FILE='' # 仅原部署使用显式 --env-file 时填入已核实路径
cd "$PROJECT_ROOT" || exit 2
[ -r "$COMPOSE_FILE" ] || { printf '%s\n' 'Compose file not readable' >&2; exit 2; }
project_compose() {
  if [ -n "$ENV_FILE" ]; then
    compose -p "$PROJECT_NAME" -f "$COMPOSE_FILE" --env-file "$ENV_FILE" "$@"
  else
    compose -p "$PROJECT_NAME" -f "$COMPOSE_FILE" "$@"
  fi
}
```

### 多文件/多上下文

在同一 NAS shell 显式列出按原部署顺序核实的每个文件、环境文件和 profile；不拼接用户数据、不用 `eval`。模板需逐项替换，不可直接运行：

```sh
PROJECT_ROOT='/volume/<pool>/docker/<verified-project>'
PROJECT_NAME='<verified-existing-project-name>'
BASE_FILE="$PROJECT_ROOT/<verified-base-file>"
OVERRIDE_FILE="$PROJECT_ROOT/<verified-override-file>"
ENV_FILE="$PROJECT_ROOT/<verified-env-file>" # 仅确有显式 env file 时使用
cd "$PROJECT_ROOT" || exit 2
[ -r "$BASE_FILE" ] && [ -r "$OVERRIDE_FILE" ] || exit 2
project_compose() {
  compose -p "$PROJECT_NAME" -f "$BASE_FILE" -f "$OVERRIDE_FILE" \
    --env-file "$ENV_FILE" --profile '<verified-profile>' "$@"
}
```

如果既有上下文没有显式 `--env-file`，删除该参数；有多个 profile/override 时逐个固定列明。审查完整展开后的命令，核对 `config --quiet` 与既有运行状态；不得据模板自行补全未知配置。

## 查询与变更模板

执行位置均为已核实 NAS shell，使用已定义 `project_compose` 和确切已批准服务。输入占位符先替换；命令失败就停止、解释原因，不顺带执行其他动作。

```sh
# 只读上下文校验：检查解析状态但不打印展开配置；成功不证明业务健康。
project_compose config --quiet
# 只读服务状态：按当前 Compose 版本使用经核实的参数。
project_compose ps
```

日志默认不是无害只读：可能含秘密/业务数据。先确认已有安全脱敏视图、目标服务、短时间窗/小行数；无法安全输出就请操作者提供脱敏片段，不直接读取原始日志。

```sh
# 只有已确认日志安全、且获准读取时；限制到单服务和小行数，绝不扩大到全部服务。
project_compose logs --tail 50 '<verified-service>'
```

| 意图 | 命令模板 | 影响与失败处理 |
|---|---|---|
| 重启现有服务 | `project_compose restart '<service>'` | 中断服务；不应用新配置或镜像。审批停机影响，失败后重新盘点。 |
| 拉取镜像 | `project_compose pull '<service>'` | 改变本地镜像缓存/tag 指向；不等于运行容器更新。审批来源、实际拉取策略；失败先停。 |
| 本地构建 | `project_compose build '<service>'` | 消耗资源并可能覆盖标签；先确认构建定义、影响和保留旧镜像方案。 |
| 应用配置/镜像 | `project_compose up -d '<service>'` | 可能拉取/构建/重建、处理依赖或触发初始化/迁移；确认真实配置效果，审批失败后重新盘点。 |

这张表是动作选择，不是顺序执行清单。是否拉取/构建取决于项目策略和实际版本；不能把 `up` 等同仅启动。先核实依赖图、挂载源是否存在，防止 bind mount 缺失时创建空目录。仅批准必要服务；`up` 可能启动依赖，不要默认加 `--no-deps` 或其他 flag。清理不是部署步骤。

## NAS 特有故障

- sudo / socket 权限失败：停止对应路径；不改权限、不换容器绕权。
- 项目/数据目录、环境文件缺失：核对上下文与权限，不建空文件/目录，不打印秘密。
- 空间不足：列出有界证据和拟处理对象，清理另行逐项批准；不 `prune`。
- SSH 中断/命令超时：重新核对身份、容器和已发生动作后再决定下一步，禁止盲目重放。
- DSM 升级、RAID/存储池修复、账号/sudoers 管理不属于此技能。
