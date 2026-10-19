# Skills

个人技能仓库，供 pi / Codex / Claude Code 等 agent 加载使用。

## 目录约定

```text
.
├── yuanv4/                       # 自研技能
│   ├── blueprint/
│   ├── commit-message/
│   ├── grill-with-question/
│   ├── ops-nas-compose/
│   ├── ops-<legacy-tool>/
│   ├── ue427-editor-cpp/
│   └── ue427-editor-python/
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
| [`ue427-editor-cpp`](yuanv4/ue427-editor-cpp/SKILL.md) | Windows UE4.27 的项目级 C++ Editor 模块与 Commandlet：补足 Python 对 Blueprint 图/引脚/函数签名及 UMG 结构读写的反射缺口，附临时宿主技术夹具与编译、保存、新进程复核流程 |
| [`ue427-editor-python`](yuanv4/ue427-editor-python/SKILL.md) | Windows UE4.27 Editor 原生 Python 的资产查询、重命名、属性修改与显式保存，含能力预检、commandlet 执行和新进程持久化复核；反射缺口转 C++ 技能 |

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
| [`domain-modeling`](mattpocock/engineering/domain-modeling/SKILL.md) | `skills/engineering/domain-modeling` | 构建并打磨项目领域模型，维护 `CONTEXT.md` 与 ADR |
| [`grilling`](mattpocock/productivity/grilling/SKILL.md) | `skills/productivity/grilling` | 就计划、决策或想法做穷尽式追问，是 `grill-with-question` 的底层原语 |
| [`handoff`](mattpocock/productivity/handoff/SKILL.md) | `skills/productivity/handoff` | 把当前会话压缩成交接文档，供下一个 agent 接手 |

### 来源：pbakaus/impeccable

上游：<https://github.com/pbakaus/impeccable>

| 技能 | 上游路径 | 说明 |
| --- | --- | --- |
| [`impeccable`](pbakaus/impeccable/SKILL.md) | `skill` | 前端设计、审查与优化，覆盖 UX、视觉层级、无障碍、响应式、性能和设计系统 |
