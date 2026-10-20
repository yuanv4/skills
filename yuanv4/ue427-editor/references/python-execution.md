# Python commandlet 执行

使用已安装PowerShell7及匹配引擎；UE内嵌Python3.7不等于宿主Python。PythonScriptPlugin提供Python，EditorScriptingUtilities提供EditorAssetLibrary；只在现有授权范围启用已安装插件，否则报告缺口，不安装。读取项目指令和检查Editor，不能与同项目写入/未保存工作并发。

复用同一个[run-commandlet.ps1](../scripts/run-commandlet.ps1)与[报告/manifest合同](cpp-build-and-inspection.md)，不复制另一套runner。Python无需自定义插件参数；项目必须已具备实际Python能力。设置`$EngineRoot`、`$Project`、`$Skill`为当次发现的绝对路径，`$EvidenceRoot`为本次OS临时证据目录：

```powershell
$runner = Join-Path $Skill 'scripts/run-commandlet.ps1'
$run = @{Engine=$EngineRoot; Project=$Project; Commandlet='pythonscript';
    ExpectedSchema='ue427-python-task-v1'; EvidenceRoot=$EvidenceRoot; NullRHI=$true}
& $runner @run -TaskKind ReadOnly -Script "$Skill/examples/capability_probe.py" `
    -TaskEnvironment @{UE427_PROBE_SETS='query'}
```

原生命令由runner实际执行：`UE4Editor-Cmd.exe <explicit project> -run=pythonscript -script=<absolute .py> -unattended -nop4 -nosplash -abslog=<NEW log>`。NullRHI只适用于无渲染技术检查，不用于视觉验收。路径以ArgumentList传递，无shell拼接；任务参数使用TaskEnvironment，只允许UE427_前缀，报告路径由runner独占。任意Script的`TaskKind=ReadOnly`仅记录调用者已审查的意图，不能将任务参数或脚本名当只读证明；报告里的modified/saved也不是资产写入沙箱。

## 任务能力集合

[capability_probe.py](../examples/capability_probe.py)默认仅query；`UE427_PROBE_SETS`逗号分隔query/rename/texture_import/texture_verify，多个集合取并集，未知/空集合失败。query只要求Registry实例和加载，不被rename_assets或save能力缺失阻断；rename集合才检查AssetRenameData、rename/save/referencers；texture_import检查AssetImportTask、import_asset_tasks、存在性与保存；verify检查Texture2D和load。可额外用`UE427_PROBE_REQUIRED`补充具体任务符号，例如故意缺失符号测试错误报告。实例方法逐集合验证；符号存在不证明属性可写、导入成功或保存成功，具体任务必须检查完整链条。

## 新纹理导入与独立验证

[texture_import.py](../examples/texture_import.py)是固定**临时新资产**例子，不是任意生产批量导入器：只允许带`SkillSmokeHost.txt=UE427_SKILL_SMOKE_DISPOSABLE`的新宿主，项目已启用PythonScriptPlugin与EditorScriptingUtilities；明确现有绝对PNG源。唯一新包为`/Game/SkillTexture/T_SkillTexture`。拒绝已有包/文件、不覆盖、无需SaveAll。AssetImportTask的save=false/replace_existing=false/automated=true，检查唯一返回对象，再设置sRGB=false、TC_DEFAULT并对该对象调用save_loaded_asset；失败保留部分状态，禁止直接自动再导入。

```powershell
& $runner @run -TaskKind ReadOnly -Script "$Skill/examples/capability_probe.py" `
    -TaskEnvironment @{UE427_PROBE_SETS='texture_import,texture_verify'}
& $runner @run -TaskKind Write -WriteScope @('/Game/SkillTexture/T_SkillTexture') `
    -Script "$Skill/examples/texture_import.py" -InputFiles @($PngSource) `
    -TaskEnvironment @{UE427_TEXTURE_PHASE='import'; UE427_TEXTURE_SOURCE=$PngSource}
# 完全退出后新进程从磁盘加载；再次使用新report/log。
& $runner @run -TaskKind ReadOnly -Script "$Skill/examples/texture_import.py" `
    -InputFiles @($PngSource, (Join-Path (Split-Path $Project) 'Content/SkillTexture/T_SkillTexture.uasset')) `
    -TaskEnvironment @{UE427_TEXTURE_PHASE='verify'; UE427_TEXTURE_SOURCE=$PngSource}
```

verify断言类、对象身份、sRGB与压缩持久化；report记录源SHA256、实际导入对象、modified/saved和memory或fresh disk verification。runner另记录所列输入文件前后hash。真实临时执行见[验证](python-validation.md)，未在生产项目导入。移植实际生产导入任务时须明确新包allowlist、冲突与引用/配置范围，去除固定例子的宿主保护不能代替授权；已有目标应在另一个明确任务处理，不能把replace_existing改true作为报错修复。

任务脚本报告需采用`schema=ue427-python-task-v1`、status/errors/requested_scope_complete/modified/saved，`open(report,'x')`写新JSON；捕获异常记录traceback并重新抛出。UObject包装器保持任务函数局部，避免已观察的shutdown阶段Python包装器引用问题。报告ok但exit非零/缺正常关闭、exit0但缺/坏/错误报告均失败。新进程复核与保存是独立步骤；失败先检查部分修改、报告和日志，不能自动重跑写任务。manifest/source/input/report及失败原件复制到任务长期证据位置，不依赖临时目录名或旧会话回忆。
