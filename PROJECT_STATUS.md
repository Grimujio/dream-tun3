# 当前状态

- **状态**：`[IN_PROGRESS]` `MD-06` 消除剧情/NPC/敌人跨表裸数字引用与 `map / 256` 区域切分。
- **本轮目标**：为场景注册表补显式 `region`，运行时不再用 `map / 256`；把 NPC `graphic` 整数改为语义外观名；把剧情 `music` / `sound` 整数命令号改为语义音频键；三项门禁基线锁为 `0`。
- **锁定白名单**：`editable_assets/story/*`、`editable_assets/scenes/*`、`editable_assets/scores/*`、`tools/*`、`src/story/events.cpp`、`src/story/npc_conversations.cpp`、`src/world/decorations.cpp`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **本轮预期改动**：
  - 场景注册表新增 `region` 字段，`events.cpp` / `npc_conversations.cpp` / `decorations.cpp` 读取地图元数据。
  - `npc_scenes.json` 的 `graphic` 改为 `editable_assets/graphics/npcs/` 中的语义资源键，编译器校验唯一性。
  - 章节 `music` / `sound` 改为语义音频键，由资源清单映射到原命令号。
  - `tools/check_md_remnants.py` 的 `rom_map_div_256`、`npc_int_graphic`、`op_audio_magic_int` 锁 `0`。
- **验收命令**：
  - `python tools/check_md_remnants.py`
  - `python tools/resource_build.py validate`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`
- **当前进度**：已占坑，待执行。
- **阻断项**：无。
