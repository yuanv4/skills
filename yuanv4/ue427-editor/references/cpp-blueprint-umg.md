# 图、签名与 UMG 的证据边界

## 只读结构报告

独立 `-run=BlueprintReadOnly` 读取一个明确的**顶层对象路径** `/Mount/Folder/BP_Name.BP_Name`；不是包、`_C`、export-text、子对象或通配符。先确认磁盘包存在，不跟随对象 redirect。入口没有 CompileBlueprint/SavePackage/修复/创建/重命名；目标 `LOAD_DisableCompileOnLoad` **不递归**，依赖仍可能编译，PostLoad/兼容修复可能改变内存。`modified/saved=[]` 与 `package_dirty_after_load` 都不能替代目标文件前后 SHA256。

`ue427-blueprint-readonly-v2` 保留 v1 的 pin/link/签名/scope/limit 与安全输出合同；只扩充 umg，消费者必须明确接受 v2：

- `asset/asset_class/blueprint_type/parent_class`、声明接口和祖先接口（可能重复）；`declared_variables` 仅 NewVariables，不含继承变量、组件或生成控件属性。
- `generated_signatures` 与 `skeleton_signatures` 分开报告 class/available；各自只遍历 ExcludeSuper 的 UFunction，包括编译器生成函数，不保证二者等价。参数包含返回/out/ref flags、CPP类型、ArrayDim、可转换 K2 pin type；失败标记 `pin_type_supported=false`。`is_event`仅FUNC_Event位，不替代CustomEvent判断。64位flags为十六进制字符串。
- `graphs` 是本资产 GetAllGraphs 的函数/宏/Ubergraph/delegate signature/接口及子图，不含父类图。图/节点含对象路径、名字、GUID、class/schema。pin保留当前活动类型：category/subcategory/object、完整SubCategoryMemberReference、container名字/数值、reference/const/weak/UObject-wrapper与map terminal全字段；不读取私有废弃 bIsArray_DEPRECATED。另有默认值、默认对象、显示文本与PersistentGuid。
- `linked_to` 指向 pin_endpoints[].id；ID为完整node路径+Pins数组下标，仅报告内稳定，不假定GUID唯一。全图引用必须可定位且互反；非互反/无法解析即失败。选图外端点仍列出，`details_in_selected_graphs=false`表示没有完整pin细节。
- `-Summary`只省略图节点/pin明细，保留目录/计数/变量/签名及**全部有界UMG切片**；`-Graph=<exact object path>`给单图细节，两者互斥。`requested_scope_complete`只表示请求切片完整；摘要/选图 `graph_details_complete_for_asset=false`，`complete_blueprint_semantics`始终false。

先预检全资产图目录，摘要/选图不绕过限制。可下调 MaxNodes（1..2000）与MaxPins（1..10000）；固定128图、512变量/声明接口、128祖先/512祖先接口、每类512函数/4096参数、20000有向链接、2000widgets、2000编辑器绑定、512动画路径、每binding最多128path段、4096生成object属性扫描、每allowlist字段65536字符、16MiB UTF8报告。超限失败，不静默截断。加载与UE内部递归不受序列化限制约束，不是恶意资产沙箱。

## 有界 UMG v2

[UMGReadOnly.cpp](../templates/BlueprintInspect/Source/BlueprintInspect/UMGReadOnly.cpp)只导出本地 designer WidgetTree，不实例化运行时UserWidget：

| 字段 | 含义与限制 |
| --- | --- |
| applicable/tree_available/root | 非WidgetBP不适用；缺树明确false与空数组，不冒充完整树 |
| widgets | name/path/class/IsVariable、panel_parent、panel children按GetChildAt序、is_panel；不深入foreign/inherited树；named-slot附着边不支持 |
| slot | present/class/path/parent/content；Canvas精确LayoutData（Offsets/Anchors/Alignment）、bAutoSize、ZOrder及数值z_order；非Canvas明确values_supported=false，空字段不表示其默认值 |
| display | 明确字段名allowlist，以UE4.27 ExportText值表达；逐项supported/value/encoding或reason；不递归任意UObject全属性 |
| generated_widget_properties | GeneratedClass自己声明的UWidget类型object属性：name/class/property_path/flags/local_widget_found；与设计树的IsVariable分别报告，不含继承属性；不是属性绑定或动画绑定 |
| editor_bindings | WidgetBP.Bindings的object/property/function/source_property/member_guid/kind与source_path段（struct/member/guid）；这是编辑器属性/委托绑定记录，非生成控件变量、非运行时委托状态；未导出runtime binding的编译产物 |
| animation_paths_only | 仅路径/数量；不支持动画绑定/轨道/关键帧，明确unsupported；不得由空数组推断所有动画语义均已检查 |

公共展示allowlist：Visibility、bIsEnabled、RenderOpacity、RenderTransform、RenderTransformPivot、Clipping、ToolTipText。精确类名补充：TextBlock的Text/Font/ColorAndOpacity/ShadowOffset/ShadowColorAndOpacity/Justification/AutoWrapText/WrapTextAt/MinDesiredWidth/Margin；Image的Brush/ColorAndOpacity；ProgressBar的Percent/BarFillType/bIsMarquee/FillColorAndOpacity/WidgetStyle/BorderPadding；Border的BrushColor/Background/Padding/HorizontalAlignment/VerticalAlignment/ContentColorAndOpacity；SizeBox的WidthOverride/HeightOverride及对应override开关。其他类只支持公共字段。FText导出不是完整本地化合同，Brush/Font可能包含资源路径；字符串比较不代表纹理内容或字体渲染相同。任务需要其他字段时先核对本地声明，再扩allowlist并实际编译/重读，不能把未支持字段当相等。

## 确定性结构比较与重组验收

[compare-umg.py](../scripts/compare-umg.py)只读两个成功v2报告及**事先声明**的JSON计划，写新结构差异报告；不启动UE、不保存资产。Python3.7+、无第三方依赖：

```text
python <skill>/scripts/compare-umg.py before.json after.json plan.json NEW-result.json
```

计划schema为 `ue427-umg-compare-plan-v1`，没有变更时仅此字段。可选：

- 根身份保持不变；本比较器支持原根内部重组，替换根需单独明确的新比较合同。
- `allow_structure: {"RootName":["children"], "MovedName":["panel_parent","slot.parent","slot.path"]}`：逐原控件名声明唯一可变化结构字段。只允许children、panel_parent、slot.parent/content/path；不允许通配符或放宽class/IsVariable/展示/slot数值/slot类型。root children对应UE root Slots的内容顺序；不导出或忽略任意Slots全反射字段。
- `added_widgets: [...]`：预先给出每个新增分组widget的**完整reader记录**，按实际计划的name/class/IsVariable/展示/slot值/边约束匹配，不能从事后报告自动生成通过计划。禁止删除原控件；新增生成变量会改变生成绑定并失败，分组通常应为非variable。
- `protected_groups: {"UserGroup":["DescendantA","DescendantB"]}`：明确该用户分组在前态的全部后代；后态原控件后代集合必须相同（已声明新增分组不算原控件）。再用allow_structure约束父子变动，不根据命名猜业务分组。

比较全部原控件class、IsVariable、display支持状态与值、slot present/class/Canvas数值及未允许的边；生成控件属性集合（按name归一）、editor binding序列、动画路径均保持。检查树根/边一致、无重复/环/断开；任何不支持slot/树均失败，不能用空值或泛化排序冒充通过。差异含field/before/after；错误输出error；退出0才是该结构合同通过。输入和计划SHA256随结果持久化，已有输出以`open(...,'x')`拒绝覆盖。

**paint范围：只支持CanvasPanel内部按ZOrder稳定排序、相同ZOrder按原child index，然后递归TextBlock/Image/ProgressBar叶子，比较全局potential leaf序。** 不模拟visibility/clipping/layer batching/retainer/其他Slate运行时行为；Overlay、HorizontalBox、VerticalBox、Border等panel、非Canvas slot、custom UserWidget、named-slot或空Canvas均明确拒绝。检查器可以导出这些控件，但比较器不能因此宣称支持其完整paint语义；需任务专用比较与独立运行验收。[比较实测](../tests/check-umg-comparison.py)使用新真实夹具报告，验证binding/slot/显示/IsVariable/leaf序真实变化会失败，包含事先声明分组正例与protected-group负例。

树重组前保留原报告/目标hash和计划；只允许明确结构指针改变（root children/slot parent/content/path等），不能事后笼统排除slot对象全部字段。结构通过后，仍需同一viewport/同帧/同输入数据及同随机/时间基线的前后图像与几何比较。合成/边界fixture与自然AI运行分别列出，不能用合成同数据截图替代自然生命周期验证。保存原始失败比较、报告与截图；修正比较口径要写明预先合同为何允许，不能隐藏失败或调到通过。结构、Blueprint编译/保存/重载、同帧视觉、自然运行、PIE/cook是独立证据，本技能当前比较结果不承诺视觉等价。

## 可丢弃固定读写夹具

独立 BlueprintInspect create/verify要求新宿主标记及-DisposableHost，create拒绝已有固定包。Actor固定SkillEventGraph、SkillBeginPlay/SkillPrint恰一条互反exec、SkillEvent(Value:int32)、空SkillFunction、SkillLookup name→string map；保存后新进程验证图/pin与生成签名。UMG v2固定SkillRoot Canvas、按序SkillText/SkillOther，前者variable并有生成TextBlock属性、SkillSmokeText文本、slot位置(12,34)/size(100,25)/AutoSize=true/ZOrder=3，后者非variable/ZOrder=5；这是机械往返，不设计生产UI。仅显式保存两个/Game/SkillSmoke包，verify不保存；旧单Text根夹具不满足新版，使用全新宿主，不覆盖。

`UEdGraphNode::Pins`在4.27不是UPROPERTY，Python无法据此自动遍历。真实API返工：本机4.27 UTextBlock没有GetFont、UProgressBar没有SetBarFillType；需查当前Components/TextBlock.h与ProgressBar.h，按其公开Font/BarFillType等声明使用，不照UE5 getter/setter猜。CreateWidget模板参数、FPaths::IsAbsolute、LexFromString头路径也曾返工；当前本地头文件/正常UBT编译永远优先，历史成功不构成其他引擎fork的API保证。
