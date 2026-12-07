# Skills

个人技能仓库，供 pi / Codex / Claude Code 等 agent 加载使用。

## 目录约定

```text
.
├── doc-sync/                   # 仓库 Markdown 文档同步与精简
├── dsh-grill-me/               # 问题卡片驱动的设计访谈
├── dsh-handoff/                # DSH 会话交接
├── dsh-skill-creator/          # DSH 技能编写与整理
├── ego-lite/                   # Ego Lite 浏览器自动化
├── feishu-cli/                 # 基于 lark-cli 的飞书/Lark 操作
├── harmonyos-screen-events/    # HarmonyOS 熄屏/亮屏事件接入 Cocos2d-x Lua
├── ops-compose/                # Synology NAS 与 cloud host 的 Docker Compose 运维
├── sim-use/                    # Android 模拟器与真机 UI 操作及验证
└── temp-file-hygiene/          # 临时文件与工作区洁净规范
```

每个技能目录以 `SKILL.md` 为入口，脚本和资源路径基于该文件所在目录解析，不假定技能位于仓库根目录。恢复旧会话时按技能名使用本次发现的路径；旧路径出现 ENOENT 后重新发现一次，再读取新路径。

## 技能清单

| 技能 | 说明 |
| --- | --- |
| [`doc-sync`](doc-sync/SKILL.md) | 代码重构或提交前同步并精简仓库 Markdown 文档与目录结构，删除过时文档、对齐最新接口并修复断链 |
| [`dsh-grill-me`](dsh-grill-me/SKILL.md) | 通过 `/dsh-grill-me` 发起问题卡片访谈，适配 Matt Pocock 的 `grilling` 方法并记录领域术语和重要决策 |
| [`dsh-handoff`](dsh-handoff/SKILL.md) | 通过 `/dsh-handoff` 生成交接文档与可直接粘贴的续作提示词，由用户手动创建新会话 |
| [`dsh-skill-creator`](dsh-skill-creator/SKILL.md) | 按 DSH 的发现、元数据和上下文限制编写、整理或迁移技能 |
| [`ego-lite`](ego-lite/SKILL.md) | 通过 Ego Lite 在本地真实登录态下操作复杂 Web 应用、提取动态页面并协调人工介入 |
| [`feishu-cli`](feishu-cli/SKILL.md) | 通过 `lark-cli` 操作飞书/Lark 的消息、文档、知识库、多维表格、日程、任务、邮件与云盘等资源 |
| [`harmonyos-screen-events`](harmonyos-screen-events/SKILL.md) | 为 Cocos2d-x Lua 游戏补齐 HarmonyOS 熄屏/亮屏事件链：系统公共事件 → ArkTS 订阅 → NAPI 导出 → Cocos 线程派发 → `MyApp.lua` 回调；含线程边界、去重与真机验证要求 |
| [`ops-compose`](ops-compose/SKILL.md) | 用户自有 Synology NAS 与 cloud host Dockhand 上的 Docker Compose 运维：排查、部署、更新、备份与恢复，按主机路由到共享流程和主机参考 |
| [`sim-use`](sim-use/SKILL.md) | 通过 `sim-use` 与 `adb` 操作、测试和验证本地 Android 模拟器或真机的应用界面 |
| [`temp-file-hygiene`](temp-file-hygiene/SKILL.md) | 临时文件规范：优先内存管道、禁止污染工作区、使用系统唯一临时目录并在结束或出错时仅清理自建产物 |

外部依赖需由使用环境提供。本仓库未包含 `handoff`、`grilling` 和 `domain-modeling`。`dsh-handoff` 通过技能发现机制按名称定位已安装的 `handoff` 并读取其文档编写规则，未安装时按自身规则生成。`ego-lite`、`feishu-cli` 与 `sim-use` 各自通过 `scripts/ensure_setup.*` 检查环境或引导安装对应 CLI。
