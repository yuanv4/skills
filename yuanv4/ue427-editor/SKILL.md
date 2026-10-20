---
name: ue427-editor
description: 在 Windows Unreal Engine 4.27 Editor 中处理项目资产与 Blueprint/UMG。已暴露的 API（资产查询、重命名、属性修改、显式保存、纹理导入）优先用原生 Python；Blueprint 图/引脚/函数签名、UMG 结构读写等反射缺口转用最小 C++ Editor 模块与 UCommandlet。用于能力预检、受限执行、新进程磁盘复核和 UE4.27 只读结构检查。
compatibility: Windows，UE4.27.2 匹配引擎，已安装 PowerShell 7。Python 路径需 PythonScriptPlugin 与 EditorScriptingUtilities 实际可用；C++ 路径需匹配的 UHT/UBT、Visual Studio 与 Windows SDK。宿主 Python 仅用于检查文件，不提供 unreal 模块。
---

# UE4.27 Editor

本技能是 UE4.27 Editor 自动化的唯一入口。`$Skill` 指本 SKILL.md 所在目录的绝对路径，由当次技能发现得出；脚本、示例、模板与参考均相对该目录解析。旧的 `ue427-editor-python` / `ue427-editor-cpp` 入口已合并；若旧路径 ENOENT，按技能名 `ue427-editor` 重新发现一次。

## 1. 确定任务与环境

1. 读取目标项目及祖先目录的 `AGENTS.md` 与项目说明，采用其命名、UnLua 绑定与修改范围。沿用会话已有授权，不逐项重复索取许可。
2. 区分环境配置与任务执行。先核对引擎路径、插件实际可用性、Python 包装器可调用性、项目及运行中的 Editor。`.uproject` 中写入插件不证明已安装、启用或可调用。配置缺失时只在已授权范围内处理，否则报告具体缺口。
3. UE4.27 的 Python 是 Editor 内嵌 Python（3.7），不是打包游戏运行时。宿主 Python 不提供 `unreal`；脚本勿依赖宿主 3.14 的语法或库。
4. 同一项目有 GUI Editor 或其他写入进程占用时，不启动另一个写入进程。保护未保存工作，按已有授权正常保存、关闭、编译、重开；不杀进程；不自动启动任务范围外的 PIE。独立临时宿主可单独验证。
5. 技术验证优先在新建的一次性临时宿主中进行；生产项目默认只读，只有任务明确授权的写入范围才可修改。

## 2. 选择执行路径

| 需求 | 路径 | 详细参考 |
| --- | --- | --- |
| 已暴露 API 足够（资产查询、重命名、属性修改、显式保存、纹理导入） | **Python**（优先） | [python-execution.md](references/python-execution.md)、[python-assets.md](references/python-assets.md)；示例 [capability_probe.py](examples/capability_probe.py)、[texture_import.py](examples/texture_import.py) |
| 反射缺口（Blueprint 图/引脚/函数签名、UMG 结构与控件属性、受保护属性） | **C++**（仅此时） | [cpp-build-and-inspection.md](references/cpp-build-and-inspection.md)、[cpp-blueprint-umg.md](references/cpp-blueprint-umg.md)；模板 [BlueprintInspect](templates/BlueprintInspect/) |

- C++ 路径的边界：优先使用现有 Editor 模块；需要独立工具时使用项目级 Editor 插件与 `UCommandlet`，经正常 UHT/UBT 编译，并按授权重启。不引入 DLL ABI、后台服务、mailbox、heartbeat、通用任务传输或未保存内容捕获。
- 不根据 UE5 文档、Python 属性名或反射猜测 C++ 操作；先读当前安装版本 4.27 的头文件与实现，确认依赖、访问性、参数与保存方式。
- 符号存在不证明属性可写、操作成功或已保存。修改前检查完整链条。
- 资产重命名使用 `AssetRenameData` / `AssetTools.rename_assets`，禁止 OS 层改文件名。调用前必须把源/目标包、可能的 redirector 与受影响引用包全部纳入写入范围。

## 3. 共享执行与验收

- 公共脚本只有一份，Python 与原生 commandlet 共用：[scripts/run-commandlet.ps1](scripts/run-commandlet.ps1)（运行器）、[scripts/build-module.ps1](scripts/build-module.ps1)（受限构建）、[scripts/common.ps1](scripts/common.ps1)、[scripts/compare-umg.py](scripts/compare-umg.py)（结构比较）。
- 每次运行都创建新的 `run-<guid>` 证据目录及新 report/log/manifest，不覆盖旧报告。写任务明确 `TaskKind` 与 `WriteScope`。
- **退出码 0 不是完成证据。** 须联合核对：报告 `status=ok`、`errors=[]`、`requested_scope_complete=true`、modified/saved 字段、正常关闭日志、退出码与目标文件 SHA256。
- 保存、Blueprint 编译、原生编译、重新加载分别记录。写入后用独立新进程从磁盘复核。失败后先检查部分修改、保存与磁盘状态，再决定恢复；禁止直接重跑写操作。
- `ReadOnly` 只是调用者已审查代码的意图声明，不是任意 Python 的只读沙箱。`modified=[]`、`saved=[]` 不证明零文件写入或内存逐字不变。
- `-NullRHI` 仅适用于无渲染技术检查。资产加载、结构读取或 NullRHI 运行都不等于视觉验收、PIE 或 cook。证据层级须分别报告。

## 4. 边界

- Python 不自动暴露 Blueprint 图、引脚与全部编辑能力；无法合法暴露的能力转 C++。
- 既有 S0 `N2CBlueprint` 依赖已退役的 `N2CAssetExportLite` 插件。本技能不依赖、也不恢复该插件，也未证明可替代全部 N2C 图读取。
- 标准 BlueprintReadOnly reader 与 Python probe 读取的是**已保存的磁盘资产**，不能捕获 GUI Editor 中未保存的内容；需要未保存状态时必须先按授权保存或另行规划，不得假定 reader 能看见。
- Blueprint/UMG 结构比较器只承诺其明示的 Canvas 与叶类范围，不证明完整 Slate、视觉或运行时等价。
- 不安装依赖，不修改或重建引擎，不向生产项目写入（除非任务明确授权），不关闭或杀死其他进程。

## 5. 参考与测试索引

- Python：[执行](references/python-execution.md)、[资产与路径](references/python-assets.md)、[验证记录](references/python-validation.md)
- C++：[构建与运行合同](references/cpp-build-and-inspection.md)、[图与 UMG 边界](references/cpp-blueprint-umg.md)、[验证记录](references/cpp-validation.md)
- 测试（可直接运行）：[tests/](tests/)，包括运行器失败路径与 UMG 比较器的正负例
