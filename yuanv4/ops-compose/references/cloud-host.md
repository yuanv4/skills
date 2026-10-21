# cloud-host：<legacy-controller> 发现与写入所有权

用户确认 cloud-host 使用 **<legacy-controller>**。除此之外，<legacy-controller> URL、版本、安装目录、凭据、API/CLI、入口、平台拓扑、工作负载清单、权限与备份机制均未知。下文只提供有界发现顺序，不臆造平台细节；未知值保持“待核实”。

## 连接前提

只在本次任务明确允许远端访问，且使用用户/组织认可的 SSH 入口时连接。历史连接线索 `ssh -F ~/.ssh/config <cloud-host>` 与 tailnet 地址 `<tailnet-ip>` 不证明当前身份、授权或 <legacy-controller> 入口。先核对本地 SSH 配置及可信 host key，不读取私钥，不关闭 host-key 检查。

如需 `ssh -G` 检查有效配置，先确认配置文件及其 Include 未包含会执行命令的 `Match exec` 等项；解析配置并非必然无副作用。身份/host key 未能可信核实时停止连接。非交互登录使用 `BatchMode=yes`；连接获准后先以 `hostname`、`id` 核实目标身份。不要默认 root，也不套用 Synology NAS sudo 白名单。

## 只读发现阶梯

每一步仅在该路径授权、工具可用且输出范围安全时进行。某路径被拒绝就停止该路径；可改用另一条本身已授权的来源，不寻找绕过权限的方式。身份不明则停止连接；配置来源未知不阻断所有只读发现，但阻断依赖该来源的写入。

### 1. 主机能力与现有权限

获准连接且身份核实后，有限查询 `hostname`、`id`，用 `command -v docker` 等判断已有工具。不要默认安装工具、sudo/root、Docker socket 可访问或 Compose 可用。权限错误保留类别并停止该访问路径。

### 2. 有界容器盘点

仅在标准 Docker 命令已存在且当前身份获准访问时，默认只盘点已授权且已核实的 Compose 项目。先填实际 Compose project name（须由既有部署上下文/可信线索核实；<legacy-controller> 对象名不自动等于 Compose project name），再确保变量非空；过滤条件使用实际 Compose project 标签。只输出名称、镜像引用、状态；镜像名是候选线索，不证明其由 <legacy-controller> 管理。

```sh
# 远端执行；前提：身份已核实、项目范围只读盘点已获准、当前身份可访问 Docker。
PROJECT_NAME='<verified-compose-project-name>'
[ -n "$PROJECT_NAME" ] || { printf '%s\n' 'Compose project name is required' >&2; exit 2; }
docker ps -a --filter "label=com.docker.compose.project=$PROJECT_NAME" \
  --format '{{.Names}}\t{{.Image}}\t{{.Status}}'
```

若已有确切容器 ID/名称且该单容器查询已获授权，可直接按需查询该对象，不必先盘点项目。无过滤整机盘点是独立分支，仅在用户明确授权读取整机容器元数据时使用，不是默认回退；项目未知且无此授权时，先从已授权来源获取线索或补充授权。独立分支仍仅输出必要字段：

```sh
docker ps -a --format '{{.Names}}\t{{.Image}}\t{{.Status}}'
```

针对获准目标按需查询具体容器的状态、镜像 ID、挂载或特定 Compose 标签；不得取 Env、完整 labels、完整 inspect 或无界 logs。读取日志前按 [共同保密规则](workflow.md#3-凭据秘密与远端数据) 控制服务、时间、数量及泄露风险。

### 3. 管理面与配置权威来源

从已认可的访问入口、负责人提供记录、既知且获准的配置目录或有限部署元数据推进。<legacy-controller> URL 和 API 未知：不根据端口映射拼 URL、不扫描端口、不试探端点、不猜 API/CLI。不得全盘递归搜索，也不得从环境变量翻找凭据。

Compose working-directory / config-files 标签（如果存在）仅是线索：验证路径、文件/版本和当前运行对象的对应关系，确认它是否为权威来源。发现路径不存在、标签缺失或权限不足时报告结果；不盲目扩大搜索范围。

记录各项的来源与事实类别（用户确认、历史线索、本次观察、推断）；至少分别核实：目标项目/服务、配置权威来源、环境/秘密来源（只记录来源不记录值）、数据挂载、备份/恢复方式、操作者权限与审计证据。未知项明确保留，不用推断填空。

### 4. 写入前管理链验证

拟写入之前形成实际链路：

```text
权威定义 → <legacy-controller>/其他平台如何加载或同步 → 部署动作
→ 实际运行对象 → 审计记录与恢复路径
```

确认谁能写入、哪些字段由平台生成/管理，以及 UI/API/CLI 是否处于同一权威管理链。禁止的是未经协调的多头写入，不是所有跨工具协作。若来源冲突或链路无法确认，停止变更并请负责人指定权威来源；不得绕过 <legacy-controller> 直接改主机文件。

已核实且获批的 UI 工作流可以用于制定计划，不需要为执行而虚构 API。只有 API/CLI 确为必要时，才依据实际版本的可信官方说明确认入口、权限和影响；本文件不列猜测端点或版本。

## <legacy-controller> 计划输入

继续只读发现时未知项可保留。任何写入前须按共同流程说明目标、差异、实际 pull/build/依赖/重建/初始化迁移效果、停机和数据影响、所需权限、保护、验收与有界恢复。备份位置/完整性/恢复机制须现场确认；不使用猜测路径或未经验证的历史备份。

无法确认管理面或配置权威链时，只停止依赖它的写入路径；可报告已获准观察到的有限状态及缺口。此规则既不授权执行，也不永久禁止用户未来明确批准的远端运维。
