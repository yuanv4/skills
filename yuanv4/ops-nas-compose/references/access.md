# 访问与项目上下文

先读 [安全边界](../SKILL.md)。本文件不宣称已经连接或复核 NAS；不根据 cloud-host 的环境推断 NAS 的 Compose 版本、权限或文件布局。

## SSH：显式配置，不降低认证强度

执行时检查本地 `~/.ssh/config` 中 `<nas-ssh-alias>` 的有效配置及其必要的 Include，确认 HostName、User、Port 和身份引用。不要把整份 SSH 配置或私钥输出到报告中。配置缺失/不可读时先解决访问前提，不猜 IP 或改用其他主机。

```sh
# 在本地执行；显式 -F 避开本机系统 SSH 配置可能存在的权限问题。
ssh -F "$HOME/.ssh/config" -o BatchMode=yes <nas-ssh-alias>
```

- 有项目专用部署身份时，在批准的连接命令中增加 `-o IdentitiesOnly=yes -i '<protected-identity-reference>'`；只引用，不读取/复制密钥内容。
- 首次连接若未建立可信 host key，或 key 发生变化，先由操作者核验；不要加 `StrictHostKeyChecking=no`、清空 known_hosts 或切换未知身份绕过。
- SSH 连接成功后，先以 `hostname` 和 `id` 核实主机及账号。身份不符就停止；alias 本身不是主机证明。
- 不尝试交互 sudo 密码、`sudo -S`、提权 shell 或用容器代执行受限宿主机命令。

## 选择被允许的 Compose 引擎

下面代码在 **NAS 的同一 shell 会话**内定义函数。优先 Docker Compose plugin，再尝试 Container Manager 提供的 standalone；两者都失败时停止，而不是静默选一个不可用命令。

```sh
if sudo -n /usr/local/bin/docker compose version; then
  compose() { sudo -n /usr/local/bin/docker compose "$@"; }
elif sudo -n /var/packages/ContainerManager/target/usr/bin/docker-compose version; then
  compose() { sudo -n /var/packages/ContainerManager/target/usr/bin/docker-compose "$@"; }
else
  printf '%s\n' 'No usable allowlisted Compose command; stop and inspect the errors.' >&2
  exit 2
fi
```

- 保留每个探测的错误类别：`sudo: a password is required`、命令不存在、plugin 不存在、执行权限错误不是同一原因。不要把所有失败解释为“版本旧”。
- `version` 成功不证明 daemon 可用，也不保证 sudoers 允许全部子命令；后续 `ps/config/up` 的权限错误仍要停止处理。
- 独立 shell / 新 SSH 命令不会继承上述函数，不能在本地定义后假设远端存在。
- 固定此次操作选中的引擎；不要在预检、部署和回滚之间随意切换 plugin/standalone。按实际 `version` / `--help` 确认 flags，不假定 `--wait`、`--dry-run`、`ps --format json` 等都可用。
- Container Manager 路径可能随升级变化；旧路径不存在时调查安装与白名单，不改用未知二进制或临时安装另一套 Docker。

## 固定项目身份和配置来源

部署前记录：

| 项目 | 核实内容 |
| --- | --- |
| 项目根目录 | `/volume/<pool>/docker/<project>` 的实际存在路径；不能只凭目录名认定项目 |
| Compose 文件 | 主文件、所有覆盖文件及 `-f` 顺序；不要自动从文件名猜选一个 |
| Compose project name | 从既有部署命令或容器 `com.docker.compose.project` 标签核实；目录改名可能改变默认项目名 |
| 环境来源 | 显式 `--env-file`、默认 `.env`、shell 插值变量、服务 `env_file` 和 secrets/configs 的来源分别确认 |
| 数据 | bind mount 源/目标、named/external volume 的实际名称、权限和备份策略 |
| 镜像与平台 | Compose 引用、当前容器 image ID、保留的旧镜像；按实测架构选择镜像，不只看标签 |

只读发现示例（在 NAS 上）：

```sh
sudo -n /usr/local/bin/docker ps -a \
  --format '{{.Names}}\t{{.Label "com.docker.compose.project"}}\t{{.Image}}\t{{.Status}}'
```

若此命令不在白名单内，不通过其他工具绕过，使用已允许的 `compose ps` 或请求操作者提供所需盘点。输出为空只表示该次查询没有容器，不授权恢复旧项目或新建服务。

### 单文件项目的命令模板

以下占位符必须先替换成**已核实值**。只适用于已确认仅使用一个 Compose 文件的项目；多个 `-f`、额外 profile 或其他上下文必须按原部署方式完整补齐后再验证，不能直接套用。

```sh
PROJECT_ROOT='/volume/<pool>/docker/<project>'
PROJECT_NAME='<existing-compose-project-name>'
COMPOSE_FILE="$PROJECT_ROOT/<actual-compose-file>"
# 仅在原部署确实使用显式 --env-file 时设置；不要创造空 .env 来凑预检。
ENV_FILE=''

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

此函数供[操作手册](runbook.md)中的示例使用。实际命令审批时，必须展开说明引擎、`-p`、全部 `-f`、环境文件和服务名；只说“运行 wrapper”不够。

### 环境与路径陷阱

- `sudo` 通常不保留本地/远端 shell 的全部环境；不能假定 `export VAR=…` 会进入 Compose。不要用未经许可的 `sudo -E` 绕过，按项目既定环境文件/部署机制执行。
- `--env-file` 用于 Compose 插值，服务 `env_file:` 用于注入容器环境，二者不能互相替代。已有 `.env` 不必然被当前 CLI/工作目录按预期加载，预检要复用实际部署上下文。
- 相对 bind mount / `env_file` 路径依赖 Compose 项目/文件上下文；多文件时尤其不能靠切换 cwd 修复。核对最终挂载字段，不公开含环境变量的完整配置。
- 可读性或 NAS ACL 错误不应以 `chmod -R 777`、递归 chown、特权容器等方式“快速解决”。无法安全读取或备份时，先停止变更。
