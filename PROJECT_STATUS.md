# 当前状态

- **状态**：`[IN_PROGRESS]` `REF-04` `WorldSession` 剩余地图/NPC/触发器 JSON 迁入 `Content` 预解码目录。
- **目标文件白名单**：`CMakeLists.txt`、`include/tt/core/content.hpp`、`src/core/content.cpp`、`include/tt/content/world_map_catalog.hpp`、`src/content/world_map_catalog.cpp`、`include/tt/content/story_catalog.hpp`、`src/content/story_catalog.cpp`、`include/tt/world/map_progress.hpp`、`src/world/map_progress.cpp`、`include/tt/world/terrain.hpp`、`src/world/terrain.cpp`、`include/tt/world/session.hpp`、`src/world/session.cpp`、`src/world/npcs.cpp`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **本轮预期改动**：新增 `WorldMapCatalog` 一次性解码 NPC 场景、地形进度规则与场景/进度触发器；把 `story_catalog.cpp` 的条件解析器暴露为共享 `decodeCondition`；`applyMapProgress`/`sceneTriggers` 改为消费强类型目录；`loadNpcs`/`planNpcLayout`/`updateNpcRoaming` 与 `WorldSession` 构造函数删除三份原始 JSON。
- **验收命令**：`python tools/check_rule_dependencies.py`、`D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`、`D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`、`python tools/check_format.py --base HEAD`。
- **阻断项**：无。
