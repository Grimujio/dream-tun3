# 当前状态

- **状态**：`[DONE]` `MD-06` 消除剧情/NPC/敌人跨表裸数字引用与 `map / 256` 区域切分。
- **最新完成任务**：`world.json` 的 731 个地图别名（275 个唯一地图）显式声明 `region`，`mainline_graph.py` 编译出 `map_regions`；新增 `Content::mapRegion`，`events.cpp`、`npc_conversations.cpp`、`decorations.cpp` 全部改为读取地图元数据，不再做 `map / 256`。`npc_scenes.json` 的 207 个 `graphic` 整数改为 `appearance: "npc/XX"` 资源键，新增 `npc_appearances.py` 校验资源存在性并在编译期还原数字外观 ID。章节音频已全部使用别名，`op_audio_magic_int` 保持 `0`。
- **最新验证范围与结果**：
  - `python tools/check_md_remnants.py`：32 项指标全部 `ok`，`npc_int_graphic`、`rom_map_div_256`、`op_audio_magic_int` 均为 `0`，退出码 0。
  - `python tools/resource_build.py validate`：通过（4694 个资源，source-only 编译）。
  - `python -m unittest discover -s tests -p "*tool_tests.py"`：202 项通过（1 项跳过）。
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`：通过（0 告警）。
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`：26/26 全通过。
  - `python tools/check_format.py --base HEAD`：PASS（6 个受影响的 C++ 文件）。
  - 交付产物：`build/release-check/candidate/` 已同步当前构建（`revision_label` = `36e2e0f`，含更新后的 `tunshi_game.exe`、`游戏设置.exe`、`content/` 与 `package-manifest.json`），目录内既有附加文件保留；回填文件哈希与打包暂存一致。
- **未执行范围**：完整交付包总检查（`tools/check_project.py` 端到端）与五周目长路线留待正式交付阶段执行。
- **阻断项**：无。
- **下一任务**：`MD-07` 收敛剩余 `scene_overlay` 与 `toggle_scene_object` 至 `BuildingSystem`。
