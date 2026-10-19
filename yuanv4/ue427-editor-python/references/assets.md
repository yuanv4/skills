# 路径、重命名与局部保存

区分三类路径：包 `/Game/Demo/BP_Old`；对象 `/Game/Demo/BP_Old.BP_Old`；编译类 `/Game/Demo/BP_Old.BP_Old_C`。重命名的目标目录是 `/Game/Demo`，新资产名是 `BP_New`，不能把 `_C` 类路径当包路径。插件资产挂载路径也不等于 OS 目录。

先检查源/目标存在性及冲突，查询 Registry 依赖、引用方、重定向器与项目字符串引用。**在调用 rename_assets 前，将源包、目标包、可能产生/保留的 redirector 包和受影响引用包的预期保存集合全部核对到当前授权范围**；不能仅因为后续显式 save 很小，就假定整个重命名写入范围很小。发现范围外包时先解决该具体范围缺口，不盲目继续。

UE4.27 本地 `AssetRenameManager.cpp:1423` 已在重命名内部尝试保存重命名资产/redirector，`:454` 调用 `SaveReferencingPackages` 保存选定引用包；这些保存结果没有完整传播到 rename 的布尔返回值。`True` 不是所有包已成功落盘的证明，后续局部 save 也无法约束之前发生的写入。

以下仅示意已授权单资产操作的核心 API，**不是可直接重试的完整任务**；外层仍需完整能力预检、预期包集合核对、报告及失败状态检查：

```python
# unreal 来自 UE4.27 Editor。执行前预检 load/rename/save 等完整依赖。
source = "/Game/Demo/BP_Old.BP_Old"
target = "/Game/Demo/BP_New.BP_New"
asset = unreal.EditorAssetLibrary.load_asset(source)
if asset is None or unreal.EditorAssetLibrary.does_asset_exist(target):
    raise RuntimeError("Missing source or target collision")
refs = unreal.EditorAssetLibrary.find_package_referencers_for_asset(source, True)
# 必须在 rename 前核对 refs、源/目标包及可能 redirector 的内部保存集合均在授权范围。
data = unreal.AssetRenameData(asset, "/Game/Demo", "BP_New")
# 此调用内已经可能修改并尝试保存资产/redirector/选定引用包。
if not unreal.AssetToolsHelpers.get_asset_tools().rename_assets([data]):
    raise RuntimeError("Rename failed; inspect partial state")
# 对照前后态记录 modified；内部尝试保存单独列为 attempted/unknown，不能冒充成功 saved。
# 下列调用仅补充目标包的明确保存证据，不能界定或撤销 rename 已有写入。
if not unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False):
    raise RuntimeError("Save failed after rename; inspect partial state")
# 此刻只把这个显式调用确认成功的包记入 saved；受影响引用包还需明确保存/独立进程复核。
```

按任务补查 `does_asset_exist` 等实际依赖。加载资产、查询引用也可能产生缓存；不要依赖某个 API 隐式保存全部相关包。成功返回不保证所有引用方、redirector、Lua 模块名/字符串路径和 UnLua 绑定自动迁移；这些由项目约定和显式复核决定。禁止 OS 移动 `.uasset`、SaveAll 和无范围的 redirector 清理。包依赖查询也不能发现所有软编码字符串。

新进程加载新对象，检查类、名称、属性及全部受影响引用方的实际路径；检查旧路径的 AssetData/包文件状态，存在时再辨别是否 redirector，不无范围清理。旧路径可能因 redirector 仍能加载，不能用“旧路径能加载”判定重命名失败。保存失败可能已留下新包、旧包、redirector 或部分引用修改，先读日志/报告与磁盘状态再恢复。

Niagara 的 `set_editor_property("bIsEnabled", ...)` 曾因 protected 失败。不要试遍相似拼写或所有属性；先查目标 4.27 头文件和可调用 API，必要时转用[原生 Editor 模块](../../ue427-editor-cpp/SKILL.md)。
