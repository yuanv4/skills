# Skills

个人技能仓库，供 pi / Codex / Claude Code 等 agent 加载使用。

## 目录约定

**按来源所有者分组，每个技能保留独立目录。** 技能目录内必须有 `SKILL.md`
（含 `name`、`description` frontmatter），可附带 `scripts/`、`agents/`、
`references/` 等。来源目录只是分类目录，不放 `SKILL.md`。

```text
.
├── yuanv4/                       # 自研技能
│   ├── blueprint/
│   ├── commit-message/
│   ├── grill-with-question/
│   ├── ops-nas-compose/
│   └── ops-<legacy-tool>/
├── openai/                       # 来源：openai/plugins、openai/skills
│   ├── plugins/test-android-apps/skills/
│   │   ├── android-emulator-qa/
│   │   └── android-performance/
│   └── skills/.system/skill-creator/
├── mattpocock/                   # 来源：mattpocock/skills
│   ├── domain-modeling/
│   ├── grilling/
│   └── handoff/
└── pbakaus/                      # 来源：pbakaus/impeccable
    └── impeccable/
```

技能名不含来源前缀，目录迁移不改变调用名（如 `impeccable`、`ops-<legacy-tool>`）。
脚本和资源路径应基于实际 `SKILL.md` 所在目录解析，不假定技能位于仓库根目录。

## 技能清单

### 自研：yuanv4

| 技能 | 说明 |
| --- | --- |
| [`blueprint`](yuanv4/blueprint/SKILL.md) | 读取与比较 Unreal Engine 4.27 项目的蓝图、枚举、结构体及资产引用（附 `plugin-source/N2CAssetExportLite` 采集插件） |
| [`commit-message`](yuanv4/commit-message/SKILL.md) | 按 Conventional Commits 结构生成中文 Git 提交信息 |
| [`grill-with-question`](yuanv4/grill-with-question/SKILL.md) | 用 `ask_user_question` 驱动的追问式设计审查；依赖 `grilling` + `domain-modeling` 两个技能 |
| [`ops-nas-compose`](yuanv4/ops-nas-compose/SKILL.md) | Synology NAS 群晖 NAS 的受控 Compose 部署、重启、排障、健康检查与回滚（原 `nas-safe-compose-deploy`） |
| [`ops-<legacy-tool>`](yuanv4/ops-<legacy-tool>/SKILL.md) | <cloud-provider> cloud-host 的 <legacy-tool> 运维：健康检查、Stack/Compose 变更、部署、更新检测与拉取排障，以及 Core/Periphery/Mongo 维护 |

### 来源：openai/plugins

上游：<https://github.com/openai/plugins>（`test-android-apps` 插件）

| 技能 | 上游路径 | 说明 |
| --- | --- | --- |
| [`android-emulator-qa`](openai/plugins/test-android-apps/skills/android-emulator-qa/SKILL.md) | `plugins/test-android-apps/skills/android-emulator-qa` | 用 adb 驱动模拟器做 Android 功能流验证：启动、输入、UI 树检查、截图、logcat |
| [`android-performance`](openai/plugins/test-android-apps/skills/android-performance/SKILL.md) | `plugins/test-android-apps/skills/android-performance` | 采集与解读 Android 的 CPU、帧时间和内存性能证据 |

[android-emulator-qa/LICENSE.txt](openai/plugins/test-android-apps/skills/android-emulator-qa/LICENSE.txt) 为上游随附的 Apache License 2.0。

### 来源：openai/skills

上游：<https://github.com/openai/skills>

| 技能 | 上游路径 | 说明 |
| --- | --- | --- |
| [`skill-creator`](openai/skills/.system/skill-creator/SKILL.md) | `.system/skill-creator` | 创建或更新技能的工作流与资源模板 |

[skill-creator/LICENSE.txt](openai/skills/.system/skill-creator/LICENSE.txt) 为上游随附的 Apache License 2.0。

### 来源：mattpocock/skills

上游：<https://github.com/mattpocock/skills>

| 技能 | 上游路径 | 说明 |
| --- | --- | --- |
| [`domain-modeling`](mattpocock/domain-modeling/SKILL.md) | `skills/engineering/domain-modeling` | 构建并打磨项目领域模型，维护 `CONTEXT.md` 与 ADR |
| [`grilling`](mattpocock/grilling/SKILL.md) | `skills/productivity/grilling` | 就计划、决策或想法做穷尽式追问，是 `grill-with-question` 的底层原语 |
| [`handoff`](mattpocock/handoff/SKILL.md) | `skills/productivity/handoff` | 把当前会话压缩成交接文档，供下一个 agent 接手 |

### 来源：pbakaus/impeccable

上游：<https://github.com/pbakaus/impeccable>

| 技能 | 上游路径 | 说明 |
| --- | --- | --- |
| [`impeccable`](pbakaus/impeccable/SKILL.md) | `skill` | 前端设计、审查与优化，覆盖 UX、视觉层级、无障碍、响应式、性能和设计系统 |

## 加载与维护

- 当前 Pi 支持递归发现 `~/.agents/skills/` 下的技能，来源分组无需额外配置；迁移后运行 `/reload` 或重新开始会话，以更新技能路径。
- 不为旧路径保留重复技能或兼容软链，避免递归加载时出现重名。显式引用旧路径的外部配置需同步更新；Codex / Claude Code 等其他客户端应按各自实际加载规则验证，不把 Pi 的验证结果视为通用保证。
- 上游技能在此为**可编辑副本**，不是 submodule；来源分组不代表自动跟踪上游版本。升级时按本表的上游路径逐文件比对，保留本地适配和许可文件。
- Impeccable 参考文档中的上游 `.agents/skills/impeccable/…` 写法按其 `SKILL.md` Setup 约定映射到运行时提供的技能目录，不应直接当作本仓库中的旧路径执行。
- 新增自研技能使用 `yuanv4/<name>/SKILL.md`；运维技能使用 `yuanv4/ops-<name>/SKILL.md`；外部技能使用 `<owner>/<name>/SKILL.md`，并记录上游仓库及原路径。
- 移动技能时整体迁移脚本、参考、agents 和资源，检查相邻技能链接、硬编码路径、文件权限及加载后的技能名集合。Android 两个技能保持同一上游插件目录，以保留相互引用。
