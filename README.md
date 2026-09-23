# Skills

个人技能仓库，供 pi / Codex / Claude Code 等 agent 加载使用。

约定：**每个技能占一个独立目录**，目录内必须有 `SKILL.md`（含 `name`、
`description` frontmatter），可附带 `scripts/`、`agents/`、`references/` 等。
运维技能归入 `Operations/`，其他技能保持在根目录；分类目录本身不是技能。

```
.
├── android-emulator-qa/   # 技能目录（来自 openai/plugins）
│   ├── SKILL.md
│   ├── agents/openai.yaml
│   └── scripts/
├── Operations/           # 运维技能（自研）
│   ├── nas-compose-ops/
│   │   ├── SKILL.md
│   │   └── references/
│   └── <legacy-tool>-ops/
│       ├── SKILL.md
│       ├── references/
│       ├── scripts/
│       └── tests/
├── impeccable/            # 技能目录（来自 pbakaus/impeccable）
│   ├── SKILL.md
│   ├── agents/
│   ├── reference/
│   └── scripts/
└── ...
```

## 技能清单

### 自研

| 技能 | 说明 |
| --- | --- |
| `blueprint` | 读取与比较 Unreal Engine 4.27 项目的蓝图、枚举、结构体及资产引用（附 `plugin-source/N2CAssetExportLite` 采集插件） |
| `commit-message` | 按 Conventional Commits 结构生成中文 Git 提交信息 |
| [`nas-compose-ops`](Operations/nas-compose-ops/SKILL.md) | Synology NAS 群晖 NAS 上的 Compose 运维：受控访问、项目/环境上下文、部署与重启、健康检查、排障及数据安全回滚（原 `nas-safe-compose-deploy`） |
| [`<legacy-tool>-ops`](Operations/<legacy-tool>-ops/SKILL.md) | 运维<cloud-provider> cloud-host 单机 <legacy-tool>（Core + Periphery + Mongo）：健康检查、Stack/Compose 变更、部署、更新策略、日志，以及自动更新检测失效（DNS 污染 + 10s 硬超时 + 桌面代理出口）的根因与验证 |
| `grill-with-question` | 用 `ask_user_question` 驱动的追问式设计审查；依赖 `grilling` + `domain-modeling` 两个技能 |

### 来源：pbakaus/impeccable

上游：<https://github.com/pbakaus/impeccable>

| 技能 | 上游路径 | 说明 |
| --- | --- | --- |
| `impeccable` | `skill` | 面向前端界面的设计、审查、优化与交付质量提升，覆盖 UX、无障碍、响应式、性能、动效等 |

### 来源：mattpocock/skills

上游：<https://github.com/mattpocock/skills>

| 技能 | 上游路径 | 说明 |
| --- | --- | --- |
| `domain-modeling` | `skills/engineering/domain-modeling` | 构建并打磨项目领域模型，维护 `CONTEXT.md` 与 ADR |
| `grill-with-docs` | `skills/engineering/grill-with-docs` | 追问式审查，同时产出 ADR 与术语表 |
| `grilling` | `skills/productivity/grilling` | 就计划、决策或想法做穷尽式追问，是 `grill-with-question` 的底层原语 |
| `handoff` | `skills/productivity/handoff` | 把当前会话压缩成交接文档，供下一个 agent 接手 |

### 来源：openai/plugins

上游：<https://github.com/openai/plugins>（`test-android-apps` 插件）

| 技能 | 上游路径 | 说明 |
| --- | --- | --- |
| `android-emulator-qa` | `plugins/test-android-apps/skills/android-emulator-qa` | 用 adb 驱动模拟器做 Android 功能流验证：启动、输入、UI 树检查、截图、logcat |
| `android-performance` | `plugins/test-android-apps/skills/android-performance` | 在 adb 目标上采集并解读 Android 性能证据：Simpleperf、Perfetto/Compose trace、gfxinfo、meminfo、堆转储 |

`android-emulator-qa/LICENSE.txt` 为上游随附的 Apache License 2.0。

## 维护说明

- 上游技能在此为**可编辑副本**，不是 submodule；本地改动会与上游漂移，升级时需与上游对应路径逐文件比对。
- 使用前先确认上游仓库的许可与最新版本，本仓库不保证同步上游改动。
- 自研技能直接修改对应技能目录；新增运维技能建 `Operations/<name>/SKILL.md`，其他技能建 `<name>/SKILL.md`。
