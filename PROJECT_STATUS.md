# 当前状态

- **状态**：`[IN_PROGRESS]` `NAM-01` 全仓地图标识语义化（消除十进制 `(area<<8)|submap` 与 `地图000..730`）。
- **本轮目标**：
  1. 新建唯一权威地图目录 `editable_assets/scenes/maps.json`，为 275 张逻辑地图与 719 个已编译场景视觉变体、13 个待 CLN-03 清理的不可达入口建立语义名到紧凑内部 ID 的单一映射。
  2. 将 `editable_assets/story/chapters/*.json`（`maps`/`world.map_music`/`prepare_scene`/`start`）、`scenes/overworld_locations.json`、`story/map_progress.json`、`story/map_triggers.json`、`story/npc_scenes.json`、`buildings/instances.json`、`encounters/encounters.json`、`documents/json/field.json`、`documents/json/inventory.json`、`documents/json/decorations.json` 中的十进制地图号与 `地图\d{3}` 全部替换为语义名。
  3. `tools/` 统一经 `map_catalog.py` 解析语义名到内部 ID，编译产物保持数值格式与行为零漂移；`check_md_remnants.py` 增加零基线回退门禁与工具测试。
- **锁定白名单**：`editable_assets/scenes/*`、`editable_assets/story/*`、`editable_assets/buildings/*`、`editable_assets/encounters/*`、`editable_assets/documents/json/*`、`tools/*`、`tests/*`、`build/release-check/candidate/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **本轮预期改动**：
  - 新增 `tools/map_catalog.py` 与迁移后的 `editable_assets/scenes/maps.json`。
  - 改造 `editable_assets.py`、`map_progress.py`、`map_triggers.py`、`npc_conversations.py`、`mainline_graph.py`、`campaign_compiler.py`、`event_resources.py`、`resource_codecs.py`、`building_compiler.py`、`overworld_locations.py` 的地图名解析。
  - 更新 `tests/*tool_tests.py` 夹具与 `tools/check_md_remnants.py` 门禁。
- **验收命令**：
  - 迁移前后 `python tools/resource_build.py compile --source editable_assets --output build/tmp/nam01/before|after` 产物逐字节比对（除 `build-manifest.json` 的输入指纹）。
  - `python tools/resource_build.py validate`
  - `python tools/check_md_remnants.py`
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `tunshi_windows_checks.exe launch` 隔离启动通过
  - `python tools/check_format.py --base HEAD`
- **当前进度**：只读盘点完成（275 地图 / 719 场景 / 731 世界入口 / 13 个不可达入口）；开始编写地图目录与迁移脚本。
