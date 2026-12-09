# 当前状态

- **状态**：`[IN_PROGRESS]` `MD-05` 消除 `fade_settings.banks` 与 `map_progress.json` 裸地形字节 `attribute`。
- **本轮目标**：把 92 处剧情调色板掩码改为语义 `scope`，把 137 条地图进度裸 `attribute` 改为 `trigger {on,event}`，把建筑部件 `closed_attribute/open_attribute` 改为 `open/conditional/blocked` 语义字符串，并把 `op_fade_settings_banks`、`raw_attribute_rules`、`building_raw_attribute` 三项门禁基线锁为 `0`。
- **锁定白名单**：`editable_assets/story/chapters/*.json`、`editable_assets/story/map_progress.json`、`editable_assets/buildings/*`、`tools/story_schema.py`、`tools/event_operations.py`、`tools/map_progress.py`、`tools/map_triggers.py`、`tools/building_compiler.py`、`tools/check_md_remnants.py`、`include/tt/content/building_catalog.hpp`、`tests/building_compiler_tool_tests.py`、`tests/mainline_compiler_tool_tests.py`、`tests/shared_operation_boundaries_tool_tests.py`、`TASKS.md`、`PROJECT_STATUS.md`。
- **现场说明**：工作区存在上一轮中断留下的 26 个未提交修改，内容与本任务一致；本轮继续补全、验收并微提交，不回滚。
- **本轮预期改动**：
  - 剧情 `fade_settings`：删除 `banks` 数组，改为 `scope` 语义键；`tools/event_operations.py` 用 `FADE_SCOPES` 生成原调色板掩码。
  - 地图进度：`map_progress.json` 的裸 `attribute` 改为 `trigger`；`tools/map_progress.py` 派生地形字节，`tools/map_triggers.py` 按事件名解析触发目标。
  - 建筑地形：建筑原型属性改为 `open/conditional/blocked` 字符串，`tools/building_compiler.py` 编译为地形字节，C++ 侧用命名常量替代裸 `80/0`。
  - 门禁：`tools/check_md_remnants.py` 三项基线锁 `0`，仅统计整数属性。
- **验收命令**：
  - `python tools/check_md_remnants.py`
  - `python tools/resource_build.py validate`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`
- **当前进度**：已占坑，待执行验收。
- **阻断项**：无。
