# Skills

个人技能仓库，供 pi / Codex / Claude Code 等 agent 加载使用。

## 目录约定

```text
.
├── yuanv4/                       # 自研技能
│   ├── commit-message/
│   ├── grill-with-question/
│   ├── ops-nas-compose/
│   ├── ops-<legacy-tool>/
│   └── ue427-editor/
├── openai/                       # 来源：openai/plugins、openai/skills
│   ├── plugins/test-android-apps/skills/
│   │   ├── android-emulator-qa/
│   │   └── android-performance/
│   └── skills/skill-creator/
├── mattpocock/                   # 来源：mattpocock/skills
│   ├── domain-modeling/
│   ├── grilling/
│   └── handoff/
└── pbakaus/                      # 来源：pbakaus/impeccable
    └── impeccable/
```

脚本和资源路径应基于实际 `SKILL.md` 所在目录解析，不假定技能位于仓库根目录。恢复旧会话时按技能名使用本次发现的路径；旧路径出现 ENOENT 后重新发现一次，再读取新路径。UE4.27 当前唯一入口为 `ue427-editor`（已暴露 API 优先 Python，反射缺口转 C++）；旧 `ue427-editor-python` / `ue427-editor-cpp` 已合并移除，不保留永久旧入口 shim；不恢复已退役 blueprint 技能，也不改写历史会话。

## 技能清单

### 自研：yuanv4

| 技能 | 说明 |
| --- | --- |
| [`commit-message`](yuanv4/commit-message/SKILL.md) | 按 Conventional Commits 结构生成中文 Git 提交信息 |
| [`grill-with-question`](yuanv4/grill-with-question/SKILL.md) | 用 `ask_user_question` 驱动的追问式设计审查；依赖 `grilling` + `domain-modeling` 两个技能 |
| [`ops-nas-compose`](yuanv4/ops-nas-compose/SKILL.md) | Synology NAS 群晖 NAS 的受控 Compose 部署、重启、排障、健康检查与回滚（原 `nas-safe-compose-deploy`） |
| [`ops-<legacy-tool>`](yuanv4/ops-<legacy-tool>/SKILL.md) | <cloud-provider> cloud-host 的 <legacy-tool> 运维：健康检查、Stack/Compose 变更、部署、更新检测与拉取排障，以及 Core/Periphery/Mongo 维护 |
| [`ue427-editor`](yuanv4/ue427-editor/SKILL.md) | Windows UE4.27 Editor 资产与 Blueprint/UMG 自动化统一入口：已暴露 API 优先原生 Python（资产查询、重命名、属性修改、显式保存、纹理导入），反射缺口（Blueprint 图/引脚/函数签名、UMG 结构）转项目级 C++ Editor 模块与 UCommandlet；共用运行、构建与比较脚本，含能力预检和新进程复核流程 |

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
| [`skill-creator`](openai/skills/skill-creator/SKILL.md) | `skill-creator` | 创建或更新技能的工作流与资源模板 |

[skill-creator/LICENSE.txt](openai/skills/skill-creator/LICENSE.txt) 为上游随附的 Apache License 2.0。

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
