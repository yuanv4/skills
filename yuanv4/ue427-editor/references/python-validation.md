# 已执行验证与限制

## 2026-10-20：任务能力集合与新纹理实际往返

本轮证据根 **R**=`C:/Users/<user>/AppData/Local/Temp/ue427-improve-dpl8i1lb`，不是默认路径。前态、范围diff、引擎/原生构建与共享runner失败路径见[原生验证](cpp-validation.md)。没有安装依赖、主动修改引擎或在生产导入纹理；宿主`R/Python 空间/PythonHost.uproject`仅启用现有PythonScriptPlugin与EditorScriptingUtilities，带可丢弃标记。项目路径及输入`新 texture.png`同时含空格/Unicode。

实际执行`pwsh -NoProfile -File <R>/python-real.ps1`，使用共享run-commandlet.ps1启动三个顺序独立UE4Editor-Cmd进程，精确argv/引擎版本/可执行文件/脚本SHA256、report/log、退出码与正常关闭在各manifest中：

- `python-real/run-5b8b92ec541943dbac3ba9da444d06bf`：选query,texture_import,texture_verify能力集合，exit0/schema正确/ok/errors=[]/完整，modified/saved=[]。
- `python-real/run-a2b0b1a1657645b18fe20172efdb4bea`：真实AssetImportTask导入唯一`/Game/SkillTexture/T_SkillTexture.T_SkillTexture`，save=false/replace_existing=false；设置sRGB=false与TC_DEFAULT后仅显式保存该新包。exit0/ok/完整/正常关闭；report记录源SHA256、导入返回路径和实际modified/saved。
- `python-real/run-7e7efbdb74c84bfb952b851ca1736757`：前进程完全退出后的新进程磁盘加载，断言Texture2D、对象身份、sRGB/压缩持久化，exit0/ok/完整/正常关闭，modified/saved=[]。manifest中的源PNG及纹理文件before/after SHA256一致；不是只用内存对象验证。

恢复后仅因共享runner新增严格报告类型校验与启动身份记录执行一次只读query，`resume-final-probe/run-973524276140437c9b4ca986569a4cb6`通过，保留新的process-start.json/PID/父PID/完整argv与script/runner/shared_runner身份，没有重跑import。`resume-strict-report-test`真实UE负例拒绝requested_scope_complete="true"字符串，即使exit0和其余字段ok。

`static-checks.json`还进行**宿主逻辑测试**：unreal stub故意缺rename/save/import，query集合通过，rename集合失败，unknown集合失败；产物`probe-capability-isolation/`。这证明按任务选择依赖的脚本逻辑，不冒称真实移除UE插件。实际环境能力则由上面真实UE进程证明。五个交付Python文件以Python3.7语法解析，PowerShell四文件解析通过；真实内嵌UE日志为Python3.7.7。两套已安装Pi1.3.0/1.1.0真实skill loader均两技能零诊断；quick_validate因无PyYAML失败，未安装。最终主动LSP覆盖及缺UE上下文限制见原生验证，不据静态检查声称Unreal API全兼容。

共享runner其余真实失败路径（缺/坏报告、错误状态但exit0、ok报告但非零、缺正常关闭、只读却报告写入、CREATE_NEW已有输出保护）及早期os._exit teardown异常/精确自有进程清理均保留在R，详见原生验证。通用runner不终止用户进程、不自动重试写任务；任意Python的ReadOnly依赖调用者审查，输入hash保证只覆盖列出的文件和运行窗口。未测生产导入、更多纹理格式、磁盘保存失败恢复、视觉/PIE/cook；本例为可迁移的窄新资产做法，不是通用导入平台。

## 2026-10-19：以下为原有历史记录

以下是本机证据路径，**不是可移植默认值**；复现时按[执行参考](python-execution.md)发现引擎、创建自己的临时宿主和新报告路径。

2026-10-19 使用 `D:/UE_Witi/Engine/Binaries/Win64/UE4Editor-Cmd.exe`，实际版本 `4.27.2-0+++UE4+Release-4.27`。宿主是全新 OS 临时项目，显式启用 PythonScriptPlugin、EditorScriptingUtilities；首次 Python 里程碑未启用任何自定义原生插件，无 N2C 前置条件。

证据根目录：`C:/Users/<user>/AppData/Local/Temp/ue427-skills-4c01b1e37f5d4e97b22efbf6038ec71b`。

- 最终源码命令：`UE4Editor-Cmd.exe <host>/SkillHost.uproject -run=pythonscript -script=<skill>/examples/capability_probe.py -unattended -nop4 -nosplash -NullRHI -abslog=<host>/probe-final-ok.log`，环境 `UE427_TASK_REPORT=<host>/probe-final-ok.json`。退出 0，status=ok，全部 8 个能力检查通过。`modified=[]`、`saved=[]`。
- 故障注入：同样命令，新报告/日志 `probe-final-error.json` / `probe-final-error.log`，另设 `UE427_PROBE_REQUIRED=EditorAssetLibrary.SkillSmokeMissingCapability`。退出 1，status=error，报告明确缺失符号；外层联合退出码/报告检查拒绝接受。这不是实际插件缺失测试。
- 初次里程碑报告 `probe-ok.json` / `probe-error.json`，对应同名前缀 `.log`；最终探针另起新报告，未复用旧结果。
- 未执行 mock runner 单测；最终产物没有 runner 框架或单测脚手架。宿主 Python 3.14 只用于静态语法/文件检查，不提供 Unreal API 运行证据。

## Python 真实重命名、保存与磁盘引用验收

最终宿主 C：`C:/Users/<user>/AppData/Local/Temp/ue427-python-rename-73541f0e10c74b05b4fd114c6e7d3e4e`。仅启用 PythonScriptPlugin 与 EditorScriptingUtilities，不含自定义插件或 N2C。临时脚本为 C 下 `rename_acceptance.py`，没有添加到技能形成框架。

实际执行三个先后退出的进程：`D:/UE_Witi/Engine/Binaries/Win64/UE4Editor-Cmd.exe <C>/RenameHost.uproject -run=pythonscript -script=<C>/rename_acceptance.py -unattended -nop4 -nosplash -NullRHI -ddc=NoShared -abslog=<C>/<phase>-<nonce>.log`。环境变量 `UE427_RENAME_PHASE` 分别为 seed/rename/verify，`UE427_TASK_REPORT` 为各自新 JSON；`UE-LocalDataCachePath=<C>/DDC`、`UE-SharedDataCachePath=None`。每次先检查该宿主没有 Editor 进程，再检查退出码、status、errors。

- seed **退出 0，status=ok、errors=[]**：通过 stock MaterialFactoryNew / MaterialInstanceConstantFactoryNew 创建 `/Game/SkillRename/M_Source`、`MI_Ref`，用 MaterialEditingLibrary 设置父材质，读回后明确保存这两个包。报告 `seed-e46e91effde74a1db56bdbb3b10f838a.json`。
- rename **退出 0，status=ok、errors=[]**：修改前检查所需包装 API、源/目标冲突、父引用及引用查询；预期写入仅为临时夹具源/目标、可能 redirector 和唯一引用方 MI。使用 AssetRenameData / AssetTools.rename_assets 改为 `M_Renamed`，再明确保存 `M_Renamed` 和 `MI_Ref` 两包。报告 `rename-e8e6d07fc1ef48f6946f66d27b57fae4.json`。
- verify **退出 0，status=ok、errors=[]**：独立进程磁盘加载并断言新对象是 Material、MI 是 MaterialInstanceConstant、MI 父对象身份及路径均为 `/Game/SkillRename/M_Renamed.M_Renamed`，目标引用查询包含 MI_Ref。旧路径不存在、old_asset_data_valid=false、旧 `M_Source.uasset` 不存在；未执行 redirector 清理。modified/saved 均为空。报告 `verify-52dc27c445a44bf7855272f86191aaf6.json`。

日志与以上报告使用相同 basename 的 `.log`，另有 `-console.log`。本次 `saved` 仅记录显式 save_loaded_asset 返回成功的包；**rename 内部也已尝试保存资产和引用包**，日志可见明确 save 之前的保存动作。rename=True 不证明其内部全部保存成功，后续两个显式 save 不能限制此前写入。这里的新进程验证支持这一具体材质引用往返，不保证其他项目引用、Lua/UnLua 字符串或绑定自动迁移。

## 曾被正确拒绝的运行

首个尝试宿主 D：`C:/Users/<user>/AppData/Local/Temp/ue427-python-rename-777903a5a0774fd3ae4379d3a04f5b1a`，保留取证，没有盲目重跑 seed：

- `seed-7e1923b327d44ab9b8dee659d9746bd8.json` 报告 ok 且两包已保存，但进程 **退出 3**；同名前缀日志记录 `python37.dll` / `FPythonScriptPlugin::ShutdownPython()` 退出阶段访问冲突。联合检查拒绝接受。将临时脚本 UObject 包装器移入函数局部作用域后，最终全新宿主的同一夹具未再出现该崩溃；没有修改引擎。
- 检查已保存状态后，D 中 rename 退出 0，报告 `rename-7e77071ef70542019dc54dd63683a5ff.json`。随后 verify 报告值正确但 **退出 1**：`FindAssetData` 对预期不存在的旧路径记了 Error；`verify-28d02457881440f78d418a6302a5dc9a.log` 明确记录该原因，外层拒绝。最终脚本先判断存在性，再在存在时读 AssetData，没有压制错误或放宽成功条件。

最终成功的 seed/rename/verify 均在 C 重新完整执行。未添加碰撞故障变体或单测框架；没有验证其他资产类型、保存故障恢复或全项目引用修复。资产参考仍是需按任务补充预检/包集合的示意。原生 Blueprint/UMG 证据见[原生验证记录](cpp-validation.md)，本次未改 C++ 源码或重复编译。

LSP 探针可分析 Python 语法，但宿主没有嵌入式 `unreal` 的类型存根；不能将静态通过当作 UE API 兼容证据。实际 Editor 进程运行结果才支持以上结论。

首次检查发现用户项目 GUI Editor；没有关闭或杀死该进程，没有运行目标项目任务。所有测试资产/插件均在临时宿主。命令会生成宿主日志、Saved 和缓存；早期日志也显示引擎共享普通 DDC 路径，不声称缓存零写入。没有主动编辑引擎源码、配置或二进制，也未发起引擎重建。未做视觉、PIE、cook、运行时行为或全部 N2C 图导出替代验收。
