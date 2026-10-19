# 已执行原生验证与限制

## 2026-10-19：独立只读入口验收

本次证据根 **R**：`C:/Users/<user>/AppData/Local/Temp/ue427-readonly-inspect-bi4w3fh9`。这是本机临时取证路径，不是默认运行路径。`R/pre-edit/`、`pre-edit-sha256.json` 和 `git-status-before.txt` 在修改未跟踪技能前保存了完整 C++ 技能及子模块状态；最终范围 diff 为 `scoped-diff.patch`。

引擎仍是 `D:/UE_Witi` UE4.27.2、预装 VS2019/SDK；未安装依赖、编辑/重建引擎或运行生产项目。新临时 **H**=`R/Host` 先复制旧已保存内容，仅用于最早 inspect；独立全新 **F**=`R/FixtureHost` 才执行新版 create/verify。仅启用 BlueprintInspect 插件，无 Python/N2C 依赖。

实际受限构建命令（最终 argv/返回码完整记录在 `build-05-process.json`）：

```text
D:/UE_Witi/Engine/Binaries/DotNET/UnrealBuildTool.exe UE4Editor Win64 Development -Project=<H>/SkillHost.uproject -Module=BlueprintInspect -NoEngineChanges -NoHotReload -NoHotReloadFromIDE -Log=<R>/build-05.log
```

- `build-01-console.log` / `build-01.log`：UHT 已通过，C++ 首次失败于 `Misc/LexFromString.h` 不存在；按实际4.27头文件改为 `String/LexFromString.h`，未放宽保护。
- `build-02-console.log` / `build-02.log`：最小 reader 编译/链接 DLL 成功，随后立即独立进程读取复制的旧保存 Blueprint，**早于 fixture 扩展与文档润色**。`earliest-inspect-process.json` 明确 exit0，报告 `H/Saved/BlueprintInspectReports/earliest-inspect.json` status=ok/errors=[]；`earliest-asset-hashes.json` 证明两目标文件读前/后 SHA256 相同。
- 核对实际 `EdGraphNode.h` 后补齐 terminal UObject-wrapper 标志，并扩展固定连线/map/function 夹具；`build-03-console.log` / `build-03.log` 记录这版源码编译/链接。之后同样保护命令 `build-04` 明确退出0（目标已更新）；`build-04-process.json` 记录返回码。模块限定构建的插件清单按下文已有方法在临时插件目录补齐，不改引擎清单。
- 最后核对引擎 FileManagerGeneric/WindowsPlatformFile 发现 `FILEWRITE_NoReplaceExisting` 只是打开前存在性检查，实际 OpenWrite 使用 CREATE_ALWAYS。改用 Windows `CreateFileW(CREATE_NEW)` 在打开时拒绝已有文件，检查 WriteFile/CloseHandle；限制安全 ASCII stem 与 DOS 设备名。**最终 build-05 真实编译/链接，明确 exit0**，证据 `build-05-{console.log,process.json}` / `build-05.log`。`source-vs-built.json` 核对最终交付源码与实际编译副本一致。

验收脚本是临时 `R/acceptance.py`、`R/suite.py`、`R/suite-final.py`，没有交付通用 runner。实际执行 `python <R>/acceptance.py` 和 `python <R>/suite.py`；前者最早单次读取通过，后者 `suite-console.log` 以 `SUITE PASS` 结束，`suite-validation.json` status=ok。最终 writer 变化后，复制刚编译的同一插件二进制到 F，执行 `python <R>/suite-final.py`，对同一已保存 fixture 重跑读取/所有失败变体（新 `final-*` 输出），并增加设备/流/unsafe-name 三例；`final-suite-console.log` 以 `FINAL SUITE PASS` 结束，`final-suite-validation.json` status=ok。每个命令、退出码、报告状态及日志路径都在 `*-process.json` / `suite-process-results.json` / `final-suite-process-results.json`，不只看 exit0。

F 的两次固定夹具命令：

```text
D:/UE_Witi/Engine/Binaries/Win64/UE4Editor-Cmd.exe <F>/SkillHost.uproject -run=BlueprintInspect -Mode=<create|verify> -DisposableHost -Output=<F>/Saved/SkillSmokeReports/<mode>.json -unattended -nop4 -nosplash -NullRHI -ddc=NoShared -abslog=<R>/fixture-<mode>.log
```

create 和随后全新进程 verify 都 **exit0/status=ok/errors=[]**；确认 `SkillBeginPlay.then <-> SkillPrint.execute` 各恰一条互反连接、`SkillEvent(Value:int32)`、`SkillFunction()`、`SkillLookup` name→string map、Widget SkillText/TextBlock/文本/根关系。两包显式保存仅在 create，verify 没有保存。fixture 报告与 native reader 报告分开。

读进程共同命令如下（每次均新输出/日志）；进程环境 `UE-LocalDataCachePath=<R>/DDC`、`UE-SharedDataCachePath=None`：

```text
D:/UE_Witi/Engine/Binaries/Win64/UE4Editor-Cmd.exe <F>/SkillHost.uproject -run=BlueprintReadOnly -Asset=<object> -Output=<F>/Saved/BlueprintInspectReports/<case>.json [case options] -unattended -nop4 -nosplash -NullRHI -ddc=NoShared -abslog=<R>/<case>.log
```

| case | 实际输入/检查 | 结果 |
| --- | --- | --- |
| inspect-blueprint | `/Game/SkillSmoke/BP_SkillSmoke.BP_SkillSmoke`；生成/骨架 SkillEvent 单个 int32 Value、SkillFunction 无参、map name/string、完整活动 pin/terminal 字段；固定节点 class；ID全唯一且所有 LinkedTo 可解析/互反 | exit0/ok；4图、8节点、24pin、2有向链接；计数仅为此次安装 |
| inspect-widget | `/Game/SkillSmoke/WBP_SkillSmoke.WBP_SkillSmoke`；WidgetBlueprint/UserWidget、根 SkillText TextBlock、空 panel parent | exit0/ok；单个 widget |
| inspect-summary | 同 BP 加 `-Summary`；保留图目录且 nodes/pin_endpoints 为空 | exit0/ok；requested_scope_complete=true，graph_details_complete_for_asset=false |
| inspect-selected | 同 BP 加 `-Graph=/Game/SkillSmoke/BP_SkillSmoke.BP_SkillSmoke:SkillEventGraph` | exit0/ok；单图，所选范围完整、资产全图标志false |
| missing-asset | `/Game/SkillSmoke/DoesNotExist.DoesNotExist` | exit1/error；明确磁盘包不存在 |
| invalid-asset / class-path / duplicate-asset | `bad/path`、BP对象后加 `_C`、两个 `-Asset=` | exit1/error；错误报告拒绝非单个 Blueprint 对象 |
| non-blueprint | `/Engine/EngineMaterials/DefaultMaterial.DefaultMaterial`，真实磁盘材质 | exit1/error；不是 UBlueprint |
| bad-graph | 同 BP 加 `-Graph=NotAFullGraphPath` | exit1/error；选择器不匹配 |
| node-limit / pin-limit / invalid-limit | 同 BP 分别 `-MaxNodes=1`、`-MaxPins=1`、`-MaxPins=0` | exit1/error；requested_scope_complete=false |
| existing-output | 已有 `.json` sentinel | exit2；sentinel SHA256 不变，旧status不是完成报告 |
| outside-output / extension-output / relative-output | `<R>/outside.json`、报告目录内 `unsafe.uasset`、`relative.json` | exit2；不生成这些输出，错误在日志，无新报告 |
| final-device-output / final-stream-output / final-unsafe-name-output | 报告目录内 `CON.json`、`stream.json:stream`、`bad?.json` | exit2；不生成输出或流 |

表中原读取/失败 case 在最终 writer 版均以 `final-` 前缀重跑通过。初次19个 suite 进程加最早 inspect共20个，最终20个 reader 进程，总计 **40个全都正常结束**；`shutdown-audit.json` 和 `final-shutdown-audit.json` 同时检查 `Editor shut down`、`Object subsystem successfully closed`、`LogExit: Exiting.`，没有 Fatal error/Unhandled Exception/LogWindows Error。普通 MLSDK warning 与既有环境一致，非本任务依赖，不安装修复。

`R/suite-asset-hashes-before.json` 与 `suite-asset-hashes-after.json`，以及 `final-suite-asset-hashes-{before,after}.json` 对 F 全部两个目标资产文件以及实际读取拒绝的引擎 DefaultMaterial.uasset 做 SHA256，各轮三文件完全相同；测试目标无额外 sidecar。`suite-validation.json` 与 `final-suite-validation.json` 记录互反 endpoint IDs、实际两类函数集合、map全部类型字段和 UMG 根。`modified/saved=[]` 仅表示 reader 没有主动资产编辑/保存；加载、PostLoad、依赖编译、日志、DDC/Saved 的其他写入不在此哈希保证范围。

静态检查：`node <R>/check-skills.mjs` 用实际 Pi `loadSkillsFromDir` 加载迁移后的两个技能，均1技能/0诊断；结果 `skill-loading.json`。`python <R>/static-checks.py` 核对18个两技能相对链接、uplugin JSON、native源与实际编译副本 SHA256一致、reader无直接资产写入调用、子模块 status 与预编辑基线一致，记录于 `static-checks.json`。通用 skill-creator `quick_validate.py` 实际执行退出1，因为宿主没有 PyYAML；未安装依赖，Pi真实加载检查通过。active LSP 对3个变更源文件实际 probe 均 timeout/inconclusive，没有确认clean；先前自动诊断的 CoreMinimal.h/UCLASS/类型级联因模板没有 UE compile DB/生成头上下文，已按真实 UBT/UHT 成功证据标记为误报，未加源码 suppress。原生编译证据来自 UBT/UHT，不来自缓存空诊断。

剩余边界：这是本机真实结构读取，不是完整 N2C 导出。未测试生产项目、更多 Blueprint 类型/接口正例、跨图连接、损坏/非互反图、report16MiB/其他硬上限/磁盘写失败/并发抢占、UMG复杂树或视觉/PIE/cook/事件执行；没有 GUI 未保存捕获。读取入口不执行主动 CompileBlueprint/SavePackage，`LOAD_DisableCompileOnLoad` 只禁止目标 compile-on-load且不递归，不能承诺无 PostLoad 内存变化或依赖编译。无当前实现 blocker，父代理拥有最终验收。

## 上一切片证据（保留历史，不代表新版夹具重跑）

这些是本机取证路径，**不是可移植默认值**；复现步骤见[构建与运行](build-and-inspection.md)。版本为 Windows UE `4.27.2-0+++UE4+Release-4.27`，预装 VS2019 14.29 工具链及 Windows 10 SDK，未安装依赖。

## 编译证据

构建宿主根目录 A：`C:/Users/<user>/AppData/Local/Temp/ue427-skills-4c01b1e37f5d4e97b22efbf6038ec71b`。

实际命令：`D:/UE_Witi/Engine/Binaries/DotNET/UnrealBuildTool.exe UE4Editor Win64 Development -Project=<A>/SkillHost.uproject -Module=BlueprintInspect -NoEngineChanges -NoHotReload -NoHotReloadFromIDE -Log=<A>/native-build.log`。

- 最终源码构建退出 0，输出仅插件相关编译与链接动作；DLL/PDB 在 A 的 `Plugins/BlueprintInspect/Binaries/Win64`。日志 `native-build.log`、`native-build-console.log`；UHT 日志 `native-build_UHT.txt`。
- 初次草稿曾因 `FPaths::IsAbsolute`（4.27 不存在）及局部变量遮蔽而编译失败；改为 `IsRelative`、明确变量名后实际通过。旧验证中错误的 `UnrealEditor` 目标不再用于此工作流。
- 模块限定构建未生成插件 `.modules`，首次运行退出 1、没有报告；`native-create.log` 曾记录模块未找到，之后同名日志被成功重跑覆盖。只在临时插件目录补了读取自同一引擎的 BuildId 发现清单；未改引擎清单。完整复现方法已写入构建参考。
- 没有执行引擎重建动作，未移除引擎保护。UBT 可能更新普通规则缓存；commandlet 日志也显示普通共享 DDC 路径，不声称所有缓存零写入。没有主动改引擎源码、配置或二进制。

## 两进程实际往返

最终新宿主 B：`C:/Users/<user>/AppData/Local/Temp/ue427-native-final-968caff1d5ba4206af4c5bce59abb920`。

B 仅启用 BlueprintInspect 插件，将同一引擎刚编译的最终插件二进制复制到 B；不依赖 PythonScriptPlugin、EditorScriptingUtilities 或 N2C。全新内容目录、带宿主标记文件。

执行两次独立进程：`UE4Editor-Cmd.exe <B>/SkillHost.uproject -run=BlueprintInspect -Mode=<create|verify> -DisposableHost -Output=<B>/Saved/SkillSmokeReports/<mode>.json -unattended -nop4 -nosplash -NullRHI -abslog=<B>/native-<mode>.log`。

- create 退出 0，status=ok、errors=[]；固定 Actor 图、事件 int 引脚、生成类单参数签名和 Widget TextBlock 检查通过；报告 modified/saved 均只列 `/Game/SkillSmoke/BP_SkillSmoke` 与 `/Game/SkillSmoke/WBP_SkillSmoke`。
- verify 在 create 完全退出后启动，退出 0，status=ok、errors=[]；磁盘重新加载后固定图/节点名、引脚类型/方向、生成函数参数和命名 TextBlock/文本/根关系均通过，modified/saved 为空。
- JSON：B 下 `Saved/SkillSmokeReports/create.json`、`verify.json`；日志：`native-create.log`、`native-verify.log`，另有各自 `-console.log`。真实生成的 `.uasset` 在 B 的 `Content/SkillSmoke`。

## 证据层级

这是 **真实引擎编译、保存和独立进程加载**，不是 mock/stub 测试。LSP 对仓库内独立 C++ 模板缺少 UE 编译数据库、头文件和 generated.h 环境；C# Build.cs 也没有 .csproj，部分检查不确定；不能声称 LSP 全部 clean，UBT/UHT 成功才是原生编译证据。

没有修改生产资产、启动 PIE 或做视觉/cook 验收；没有验证连线、事件运行行为、UMG 布局/绑定、其他 Blueprint 类型、所有 N2C 图读取能力，也未测试失败保存后的恢复。首次看到用户 GUI Editor 后没有关闭/杀进程。技能发现与最终保护文件校验由父代理负责。
