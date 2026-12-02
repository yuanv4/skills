# Skills

个人技能仓库，供 pi / Codex / Claude Code 等 agent 加载使用。

## 目录约定

```text
.
├── dsh-handoff/                # DSH 会话交接
├── dsh-skill-creator/          # DSH 技能编写与整理
├── grill-with-question/        # 问题卡片驱动的设计访谈
├── deveco-cli/                 # HarmonyOS 开发命令行（DevEco CLI）
├── harmonyos-screen-events/    # HarmonyOS 熄屏/亮屏事件接入 Cocos2d-x Lua
└── ops-compose/                # Synology NAS NAS 与 cloud-host 的 Docker Compose 运维
```

每个技能目录以 `SKILL.md` 为入口，脚本和资源路径基于该文件所在目录解析，不假定技能位于仓库根目录。恢复旧会话时按技能名使用本次发现的路径；旧路径出现 ENOENT 后重新发现一次，再读取新路径。

## 技能清单

| 技能 | 说明 |
| --- | --- |
| [`dsh-handoff`](dsh-handoff/SKILL.md) | 写交接文档并在当前宿主创建新会话，默认沿用来源会话工作区 |
| [`dsh-skill-creator`](dsh-skill-creator/SKILL.md) | 按 DSH 的发现、元数据和上下文限制编写、整理或迁移技能 |
| [`grill-with-question`](grill-with-question/SKILL.md) | 用 DSH 问题卡片追问设计与方案，记录领域术语和重要决策 |
| [`deveco-cli`](deveco-cli/SKILL.md) | HarmonyOS 的脚手架、构建、安装运行、调试、设备与模拟器、日志、签名、文档检索和 UI 检查；封装 DevEco Studio 的 `hvigor`、`ohpm`、`hdc` 与模拟器工具链 |
| [`harmonyos-screen-events`](harmonyos-screen-events/SKILL.md) | 为 Cocos2d-x Lua 游戏补齐 HarmonyOS 熄屏/亮屏事件链：系统公共事件 → ArkTS 订阅 → NAPI 导出 → Cocos 线程派发 → `MyApp.lua` 回调；含线程边界、去重与真机验证要求 |
| [`ops-compose`](ops-compose/SKILL.md) | 用户自有 Synology NAS Synology NAS 与 cloud-host Dockhand 上的 Docker Compose 运维：排查、部署、更新、备份与恢复，按主机路由到共享流程和主机参考 |

DSH 技能的依赖需由使用环境提供。本仓库未包含 `handoff`、`grilling`、`domain-modeling` 和 `dsh-doc`。其中 `dsh-handoff` 通过相邻目录 `../handoff/SKILL.md` 读取交接文档规则，安装时需保留该相对位置。
