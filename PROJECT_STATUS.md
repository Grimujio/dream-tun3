# 当前状态

- **状态**：`[IN_PROGRESS]` `CLN-03` 清除 ROM 跳转表/反汇编残桩与规则/剧情/UI 硬编码 ID 与哨兵。
- **锁定文件白名单**：
  - `editable_assets/story/*`、`editable_assets/encounters/*`、`editable_assets/economy/*`、`editable_assets/characters/*`、`editable_assets/documents/*`
  - `tools/*`
  - `include/tt/*`
  - `src/content/*`、`src/rules/*`、`src/inventory/*`、`src/story/*`、`src/world/*`、`src/ui/*`、`src/render/interface_menu_view.cpp`
  - `tests/*`
  - `build/release-check/candidate/*`
  - `TASKS.md`、`PROJECT_STATUS.md`
- **本轮预期改动**：
  1. 清除章节与 `events.json` 的 `op: "invalid"` 残桩、悬空跳转槽与 `world.json["entries"]` 稀疏重复映射，删除 `role_layouts`/`symbols` 死字段与 `building_compiler.py` 一次性迁移特判；工具中 `map_id // 256` 改为显式区域映射。
  2. 规则/剧情/UI 去硬编码：`combat_effects` 饰品 ID 与敌群/血量/槽位判断、剧情败北 `allow_defeat`、角色成长关联、锻造失败产物、宝箱与菜单哨兵、旁白帧间隔、过场帧号配置化。
  3. `check_md_remnants.py` 新增对应零基线门禁。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `python tools/check_md_remnants.py`
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - 候选 `build/release-check/slot1.json` 载入并触发黄忠战
  - `tunshi_windows_checks.exe launch` 隔离启动
  - `python tools/check_format.py --base HEAD`
- **最新验证**：`CLN-02` 已提交 `05ad7bf`，27/27 CTest、候选黄忠战与隔离启动通过；`CLN-03` 尚未开始构建。
