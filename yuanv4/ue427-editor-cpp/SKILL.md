---
name: ue427-editor-cpp
description: 在 Windows Unreal Engine 4.27 中通过最小项目级 C++ Editor 模块和 UCommandlet 补足 Python 反射缺口，尤其是 Blueprint 图/引脚/函数签名及 UMG 结构读写。用于本地源码核对、受限编译、显式保存和新进程复核；附可编译的临时宿主技术夹具。
compatibility: Windows，UE4.27，已安装的匹配引擎及 C++ 工具链（UHT/UBT、Visual Studio 与 Windows SDK）；仅 Editor 模块/Commandlet。
---

# UE4.27 Editor C++

## 选择最小入口

1. 读取项目及祖先的 `AGENTS.md` 与项目说明，沿用项目命名、UnLua 约定与当前会话授权。已暴露的 API 优先走[ue427-editor-python](../ue427-editor-python/SKILL.md)；只为明确反射缺口选择 C++。
2. 先读当前安装版本的 4.27 声明与实现，确认模块依赖、公开访问性、参数及保存方式；不要根据 UE5 文档、Python 属性名或反射猜测 C++ 操作。
3. 优先使用现有 Editor 模块；需要独立工具时使用项目级 Editor 插件与 `UCommandlet`，正常 UHT/UBT 编译及重启。不引入 DLL ABI、后台服务、mailbox、heartbeat、通用任务传输或未保存内容捕获。
4. 区分环境配置和已授权执行。检查已有工具链、启用模块和 Editor 状态；缺少依赖时报告，不自动安装。无需对已授权的每次编译/保存/重启重复要求批准。

## 编译、保存与复核

1. 原生代码或资产操作前，确认目标项目未被另一个 GUI Editor 持有。先保护未保存工作，按授权正常保存/关闭/重开；不杀用户进程；不自动启动任务范围外的 PIE；任务要求运行验收时按授权执行。独立临时宿主可与其他项目并存。
2. 先编译最小骨架，使用实际 4.27 的 `UE4Editor` 目标、项目级插件及 `-NoEngineChanges -NoHotReload -NoHotReloadFromIDE`。若要求重建引擎或缺工具链，停止并报告；不要移除保护开关。
3. 在授权对象范围内读取前态、完成有界修改、编译 Blueprint、只保存明确包。原生编译成功、Blueprint 编译成功、保存成功、重新加载成功分别记录。
4. 在新进程从磁盘复核图/引脚及编译类签名，检查 JSON 报告与退出码。异常后先审视部分保存，不盲目重跑。

## 单个已保存 Blueprint 的只读检查

[BlueprintReadOnly commandlet](templates/BlueprintInspect/Source/BlueprintInspect/BlueprintReadOnly.cpp)接受一个明确对象路径与新绝对 JSON 路径；不依赖 N2C，也不要求可丢弃宿主标记。先按[构建与运行](references/build-and-inspection.md)在已授权的项目级宿主编译插件；不自动安装到生产项目。

- 使用 `-run=BlueprintReadOnly -Asset=/Game/Folder/BP_Name.BP_Name -Output=<project>/Saved/BlueprintInspectReports/<new>.json`。输出必须直接位于这个固定目录；文件名 stem 限1–96个 ASCII 字母/数字/`_`/`-`，拒绝 DOS 设备名；拒绝已有文件、其他扩展、相对/UNC/设备/流路径。Windows `CREATE_NEW` 在打开时也拒绝已存在文件。每次创建新报告。
- 先加 `-Summary` 获取资产身份、变量、两类签名、图路径与计数、基础 WidgetTree；需要图细节时另起进程用 `-Graph=<exact graph object path>`，或者在默认硬限制内读取全部资产自身图。Summary 与 Graph 不并用。`-MaxNodes=1..2000`、`-MaxPins=1..10000` 可降低限制；其他硬限制与完整性字段见[图与 UMG](references/blueprint-umg.md)。超限失败，不静默截断。
- 只读入口没有 SavePackage、CompileBlueprint、修复、重命名或创建资产调用。加载使用 `LOAD_NoRedirects | LOAD_DisableCompileOnLoad`；后者**不递归**，依赖仍可能在加载时编译，UE PostLoad/版本修复也可能改变内存。普通日志、缓存、Saved 文件和报告会写入；`modified=[]/saved=[]` 仅表示本入口没有主动编辑/保存，不表示零文件写入或内存逐字不变。它读取磁盘，不能捕获 GUI 未保存内容。
- 联合检查报告 `status/errors/requested_scope_complete`、进程退出码和正常关闭日志；无报告/旧报告/退出崩溃均失败。针对目标资产文件先后计算 SHA256，不能把 exit0 当作不保存的证明。报告区分 generated/skeleton、继承范围、所选图完整性和不支持项，不声称全 Blueprint/N2C 语义。

## 最小技术夹具

同一[BlueprintInspect 插件](templates/BlueprintInspect/BlueprintInspect.uplugin)另有固定 `create` / `verify` commandlet，仅供新建可丢弃宿主；它们与只读入口分开：

- 固定 `/Game/SkillSmoke/BP_SkillSmoke`：Actor 基类、BeginPlay、自定义 `SkillEvent(Value:int32)`、空 `SkillFunction()`、`SkillLookup` name→string map。BeginPlay 的 then 与 `SkillPrint` PrintString 的 execute 有一对可证明的互反 exec 连线；读回图、类型及生成函数签名。
- 固定 `/Game/SkillSmoke/WBP_SkillSmoke`：单个 `SkillText` TextBlock，文本 `SkillSmokeText`；只验证保存/编译/重载的机械 API 往返，不设计 UI。
- 要求宿主标记及 `-DisposableHost`；create 拒绝已有包，verify 不保存。不要复制到生产项目直接运行。旧版固定资产没有新增连线/map/function，会被新版 verify 拒绝；新建宿主，不覆盖旧资产。

按[构建与运行](references/build-and-inspection.md)在临时宿主复现；结构语义见[图与 UMG](references/blueprint-umg.md)，已运行结果和限制见[验证记录](references/validation.md)。

`UEdGraphNode::Pins` 在实际 4.27 `EdGraphNode.h:264` 是没有 UPROPERTY 的 `TArray`，不能假定 Python 能访问。C++ 直接使用 `UEdGraph`、`UK2Node_*` 并编译核验。Niagara protected 属性同样需要先核实合法 API。

既有 S0 `N2CBlueprint` 依赖自定义 `N2CAssetExportLite`，不是 stock UE API；本技能无需该插件，也未证明覆盖全部 N2C 图读取。NullRHI、图和 WidgetTree 结构证据不能替代运行时行为、视觉验收、PIE 或 cook。
