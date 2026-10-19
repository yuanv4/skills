---
name: ue427-editor-python
description: 在 Windows Unreal Engine 4.27 Editor 中用原生 Python 处理已暴露的资产查询、重命名、属性修改与显式保存。用于能力预检、Python commandlet 执行和新进程持久化复核；Blueprint 图/引脚或受保护属性的反射缺口转 ue427-editor-cpp。
compatibility: Windows，UE4.27，已安装且可运行的匹配引擎；PythonScriptPlugin 与 EditorScriptingUtilities 实际可用，C++ 回退需匹配的预装工具链。
---

# UE4.27 Editor Python

## 确定任务与环境

1. 读取目标项目及祖先的 `AGENTS.md`、项目说明，采用项目自己的命名、UnLua 模块/字符串绑定与修改范围。沿用会话已有授权，不逐项重复索取许可。
2. 区分环境配置与任务执行：先查引擎路径、插件实际可用性、项目及运行中的 Editor。插件写在 `.uproject` 中不证明已安装、启用或 Python 包装器可调用。配置缺失时只在已授权范围配置，否则报告具体缺口。
3. Windows UE4.27 的 Python 是 **Editor 专用**，不是打包游戏运行时 Python；宿主 Python 仅用于检查文件，不提供 `unreal`。脚本兼容 UE 内嵌旧 Python，勿依赖宿主 3.14 的语法或库。
4. 同一项目被 GUI Editor 打开时，不启动另一个写入进程。保护未保存工作，按已有授权正常保存、关闭、编译、重开；不杀进程；不自动启动任务范围外的 PIE；任务要求运行验收时按授权执行。独立临时宿主可以单独验证。

## 执行已授权操作

1. 按[执行参考](references/execution.md)运行[只读能力探针](examples/capability_probe.py)。**在任何修改前检查完整链条**：查询、加载、修改、编译（如需）、保存和复核所需 API；按具体任务增加检查。符号存在仍不证明属性可写或实际保存成功。
2. 先读代表性资产与引用，再操作明确列出的对象。资产重命名使用 `AssetRenameData` / `AssetTools.rename_assets`，禁止文件系统改名；**调用前将源/目标包、可能的 redirector 和受影响引用包的内部保存集合全部纳入授权范围**，详见[资产参考](references/assets.md)。
3. 显式保存仅针对明确包/对象并检查返回值；不用 SaveAll。重命名本身可能已经尝试保存，后续局部 save 不能约束早期副作用。保存、Blueprint 编译、原生编译及重新加载是分开的步骤。
4. 每次使用新报告路径，记录 `status`、详细 `errors`、实际 `modified`、成功 `saved`、`verification` 的检查内容/进程。捕获异常要报告并重新抛出；同时核对报告、日志、退出码。
5. 用独立新进程从磁盘加载复核。失败后先检查部分修改/保存及 Editor 内存状态，再决定恢复；不要直接重跑写操作。

## 必须记住的边界

- 实际会话曾出现 AssetTools 重命名 16 项成功，随后因 `unreal.EditorAssetLibrary` 缺失而显式保存失败；重命名内部可能已经保存部分包。Python 捕获异常后进程仍退出 0。**退出 0 不是完成证据**，需完整预检、明确错误报告和磁盘状态检查。
- Niagara `set_editor_property("bIsEnabled", ...)` 曾报 protected。查当前 4.27 头文件/包装 API；不要猜属性或盲目遍历。无法合法暴露的能力转[ue427-editor-cpp](../ue427-editor-cpp/SKILL.md)，不要套用 UE5 helper。
- Python 不自动暴露 Blueprint 图、引脚和所有编辑能力。既有 S0 `N2CBlueprint` 成功依赖自定义 `N2CAssetExportLite` 插件；它不是原生 UE API，也不是本技能前置条件；目前未证明替代所有 N2C 图读取。
- `-NullRHI` 仅用于适用的无渲染技术检查。能加载资产不等于视觉验收、PIE 或 cook；分别报告证据层级。已执行验证见[验证记录](references/validation.md)。
