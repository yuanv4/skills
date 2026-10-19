# 图、签名与 UMG 的证据边界

## 只读结构报告

使用独立 `-run=BlueprintReadOnly`，不要把固定 create/verify 入口当任意资产读取器。输入是一个明确的**顶层对象路径** `/Mount/Folder/BP_Name.BP_Name`；不是包、`_C` 编译类、export-text、子对象或通配符。先确认包在磁盘存在，加载时不跟随对象 redirect。没有主动资产写入 API；UE 加载仍会运行 PostLoad/兼容修复，目标 `LOAD_DisableCompileOnLoad` 不递归，依赖可能编译。`package_dirty_after_load` 只是观测，不是磁盘保存证据。

`ue427-blueprint-readonly-v1` 输出：

- `asset/asset_class/blueprint_type/parent_class`、声明接口和祖先接口（后者可重复）；`declared_variables` 仅 `NewVariables`，不含继承变量、组件或 Widget 生成属性。
- `generated_signatures` 和 `skeleton_signatures` 分开报告类路径及 `available`。只遍历各类自己声明的 `UFunction`（ExcludeSuper），包括编译器生成函数；两类内容可能不同，不保证 skeleton 是持久化生成类的等价替代。参数包括返回值、out/ref 等属性 flags、CPP 类型、ArrayDim 和可转换的 K2 pin type；不可转换类型标记 `pin_type_supported=false`。`is_event` 只是 FUNC_Event 位，不用它替代图中的 CustomEvent 节点判断。
- `graphs` 来自本资产 `UBlueprint::GetAllGraphs`：函数、宏、Ubergraph、delegate signature、接口图及子图，不含父类图。图/节点使用对象路径、名字、GUID、节点 class/图 schema。`pins` 给出名字、方向、PinId/PersistentGuid、默认值、完整**当前有效** `FEdGraphPinType`。
- pin type 包含 category/subcategory/object、完整 SubCategoryMemberReference（parent/name/guid）、container 枚举名字/数值、reference/const/weak/UObject-wrapper 标志，以及 map value terminal 的 category/subcategory/object 与 const/weak/UObject-wrapper 标志。4.27 的私有 `bIsArray_DEPRECATED` 不读；活动 ContainerType 才是容器字段。参数属性 flags 和变量 flags 以十六进制字符串避免 JSON number 的 64 位精度丢失。
- `linked_to` 指向 `pin_endpoints[].id`。ID 为完整 node object path 加该节点 Pins 数组下标（本次报告内稳定），同时提供 GUID、图/节点路径及 pin index；不假定 GUID 唯一。全图模式中每个引用都能定位完整 pin，必须互反；无法解析/非互反连接报错。选图时外部目标仍有 endpoint 记录，`details_in_selected_graphs=false` 明示没有其完整细节。未单独创建跨图连接夹具。
- Widget Blueprint 的 `umg` 包含本地 WidgetTree root、widget 名字/class/path 和 panel parent；GetAllWidgets 会访问 named-slot content，但 panel parent 无法表达 named-slot 附着关系。不深入 foreign UserWidget 树，不提供 slot、绑定、属性、动画或继承树。WidgetTree 缺失时 widgets 为空；非 Widget Blueprint `applicable=false`。

默认 graph details 是资产自身完整图目录中的有界结构；并非所有 Blueprint 语义。`-Summary` 只省略图节点/pin 明细，保留图路径/计数、声明变量、两类签名和基础 UMG；`-Graph=<exact object path>` 只给指定图细节，两者互斥。`requested_scope_complete=true` 仅表示所请求切片完成，`graph_details_complete_for_asset=false` 明示摘要/选图；`complete_blueprint_semantics` 总为 false，另有 `scope/unsupported/read_effects`。

所有模式先对本资产图目录做预检，所以选图/摘要不会绕过资产大小限制。可下调 `MaxNodes`（默认/上限2000）和 `MaxPins`（10000）；固定上限128图、512变量/声明接口、128祖先/512累计祖先接口、每类512函数/4096参数、20000有向 LinkedTo、2000 widgets、16 MiB UTF-8 JSON。超限返回错误并 `requested_scope_complete=false`，不静默截断。报告超过16 MiB时返回3且不写报告；消费者把缺失报告判失败。加载及 UE 内部递归不受这些序列化上限约束，这不是针对恶意资产的沙箱。

## 可丢弃读写夹具

先读本地 4.27 的 `Engine/Classes/EdGraph/{EdGraphNode,EdGraphPin}.h`、`BlueprintGraph/Classes/K2Node_*.h` 与 `UnrealEd/Public/Kismet2/*`。实际 `EdGraphNode.h:264` 的 `TArray<UEdGraphPin*> Pins` 不是 UPROPERTY，Python 反射不能据此自动遍历。C++ 示例直接读 `UEdGraph::Nodes` 和 `Node->Pins`，调用 `CreateUserDefinedPin`；这些仍需实际编译与重载验证。

夹具仅用于新临时宿主：

- create 使用 `FKismetEditorUtilities::CreateBlueprint` 创建 Actor Blueprint，添加固定命名 `SkillEventGraph`、`SkillBeginPlay` 和 `SkillCustomEvent` 节点，写入 `SkillEvent` 的 `Value:int32` 输出引脚。
- 先 `MarkBlueprintAsStructurallyModified` / `CompileBlueprint`，检查无 BS_Error 且生成类存在。读回节点、引脚名/类别/方向，检查固定节点存在且唯一，并检查生成类 `SkillEvent` 函数恰有一个 `FIntProperty` 参数和 CPF_Parm。
- 夹具另建 `SkillPrint`（PrintString），通过 schema TryCreateConnection 连接 BeginPlay.then 到 SkillPrint.execute；Verify 要求每个端点恰有一个互反链接。只验证结构持久化，不运行事件或 PrintString。
- 添加 `SkillLookup` name→string map 和空 `SkillFunction()`，独立进程同时核对声明类型和生成函数。生成类反射与编辑器图是不同证据；未执行事件运行行为。
- UMG 使用 `UWidgetBlueprint`、`WidgetTree::ConstructWidget<UTextBlock>`，固定根 `SkillText` 和文本 `SkillSmokeText`。只做命名/文本/根关系的机械往返，不设布局样式，不进入游戏或显示窗口。
- 只通过 `UPackage::SavePackage` 保存两个明确包；报告分别记录 modified/saved。create 成功只是内存检查加保存成功，verify 在新进程 `LoadObject`，检查磁盘持久化，不保存。

固定 create/verify 报告只含夹具检查所需字段；全活动 pin type/LinkedTo 等由上述只读入口独立读取。两者均不替代 N2CAssetExportLite 的全部语义。默认 Actor Blueprint 自带图节点也可能出现在报告中；判断固定命名夹具节点，不把报告节点总数当跨安装契约。

修改失败时报告可能列出已经创建/保存的包；create 会拒绝已有夹具，必须先检查部分状态，不能直接自动重跑。生产修改必须另行按项目定义的包 allowlist、引用与 Lua/UnLua 契约实施。编辑/保存/编译、磁盘重载、运行时/视觉、cook 是分开的验收层级。
