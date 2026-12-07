---
name: doc-sync
description: 代码重构、功能收口或提交前，同步并精简仓库 Markdown 文档与目录结构（收拢根目录杂散文档、删除过时或重复文档、对齐最新接口并修复断链）。Use for /doc-sync, "同步文档", "整理项目文档", "精简文档", or syncing docs after code changes. Do NOT use for writing new RFCs/tutorials (use technical-writing) or authoring Agent skills (use dsh-skill-creator).
---

# 文档同步与精简

在代码或接口变化后，保持仓库文档精简、目录清晰且与实现一致。

## 目录约定

- 根目录仅保留 `README.md`（及必需的元文件如 `LICENSE`、`AGENTS.md`、`CHANGELOG.md`）；其余架构、契约、指南与参考归入 `docs/`。
- 组件随身文档（`skills/*/SKILL.md`、独立子包 `README.md`）留在所属目录。
- 不保留仅剩 1 个文件的冗余子目录，也不在仓库留存过程计划、阶段流水账或历史检查单。

## 步骤

1. **盘点约束**：列出全仓 `.md` 文件，先查清引用它们的门禁（`package.json` 的 `files`、`.gitignore`、文档链接/打包测试）。
2. **删旧与收拢**：删除已废弃功能、重复说明和过程性文档；将根目录多余文档归入 `docs/`。
3. **对齐现状**：按当前源码更新工具名、API、命令、配置与示例，清除所有旧名称与过时表述。
4. **修复引用**：同步更新全部跨文档相对链接、标题锚点、发布清单与测试断言。
5. **实测验证**：全仓搜索已删旧名称与旧路径确认清零；运行仓库既有的文档链接、打包与相关测试确认通过。

## 边界

- 仅陈述源码或实测已证实的行为，不编造未验证结果。
- 涉及不可逆删除或跨仓发布时先确认；普通文档整理完成后再按需提交。
