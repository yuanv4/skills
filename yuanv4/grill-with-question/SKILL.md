---
name: grill-with-question
description: A relentless interview to sharpen a plan or design, which also creates docs (ADR's and glossary) as we go.
---

# 结构化追问与领域建模

## 加载依赖

先读取以下技能，复用其流程，不复制整份说明：

- [grilling](../../mattpocock/productivity/grilling/SKILL.md)：按决策树分轮追问，区分可调查的事实和必须由用户选择的决策。
- [domain-modeling](../../mattpocock/engineering/domain-modeling/SKILL.md)：澄清术语，按需更新词汇表并记录重要权衡；写文档前读取其中链接的格式规范。

将相对路径按本技能目录解析。使用当前环境的技能加载机制或文件读取工具，不假定存在名为 `Skill` 的工具。依赖缺失时报告具体路径并停止，不声称已加载。

## 执行流程

1. 确认要推敲的计划、设计和目标仓库。先检查已有代码、`CONTEXT.md` / `CONTEXT-MAP.md` 和相关 ADR；能从环境查明的事实自行调查，不让用户代查。
2. 按 `grilling` 构建决策树，只询问前置条件已确定的问题；依赖同轮未决答案的问题留到下一轮。
3. 用 `ask_user_question` 代替 `grilling` 的纯文本轮次模板。每轮最多 4 个问题，每题 2–4 个具体选项，说明取舍；推荐项放首位并标注。遵循当前工具 schema，不手写工具已提供的自由输入选项。
4. 等待回答后再重算问题边界；取消问卷不代表接受推荐项，不连续堆叠未答问卷。工具不可用时说明限制，询问是否改用纯文本，不假装调用成功。
5. 术语达成共识后，按 `domain-modeling` 就地更新目标项目的词汇表；只记录领域语言，不混入实现细节。仅当决策难以逆转、缺乏上下文会令人意外且存在真实权衡时，提议并确认创建 ADR。不为普通选择生成文档，不把产物写进本技能目录。
6. 所有决策分支澄清后，总结共识、取舍及已更新文档，请用户确认。确认前不开始实现；访谈中的共识记录不等于实施授权。
