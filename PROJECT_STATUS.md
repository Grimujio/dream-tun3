# 当前状态

- **状态**：`[IN_PROGRESS]` `MD-07` 收敛剩余 `scene_overlay` 与 `toggle_scene_object` 至 `BuildingSystem`。
- **本轮目标**：清零剧情中 96 处 `scene_overlay` 与 50 处 `toggle_scene_object`，全部改写为 `building_action`（open/close/set_open/set_closed）；补齐对应建筑与门部件定义；删除运行时旧分支与操作契约。
- **锁定白名单**：`editable_assets/buildings/*`、`editable_assets/story/chapters/*.json`、`schemas/event_operations.json`、`tools/*`、`src/story/event_actions.cpp`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **本轮预期改动**：
  - 扫描 96 处 `scene_overlay` 与 50 处 `toggle_scene_object` 的地图、坐标、帧/显隐语义。
  - 在 `editable_assets/buildings/` 补齐对应门与物件，剧情指令改为 `building_action`。
  - 删除 `event_actions.cpp` 与 `schemas/event_operations.json` 的旧分支。
  - `tools/check_md_remnants.py` 的 `op_scene_overlay`、`op_toggle_scene_object` 锁 `0`。
- **验收命令**：
  - `python tools/check_md_remnants.py`
  - `python tools/resource_build.py validate`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "building_system|event_domain|mainline_opening_route|resource_tools" --output-on-failure`
  - `python tools/check_format.py --base HEAD`
- **当前进度**：已占坑，待执行。
- **阻断项**：无。
