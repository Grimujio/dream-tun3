# 当前状态

- **状态**：`[DONE]` `MD-05` 消除 `fade_settings.banks` 与 `map_progress.json` 裸地形字节 `attribute` 验收通过。
- **最新完成任务**：`MD-05` 剧情 92 处 `fade_settings.banks` 全部改为语义 `scope`（89 处 `all`、2 处 `sprite_palette`、1 处 `shifted_sprite_palette`）；`map_progress.json` 137 条裸 `attribute` 改为 `trigger {on,event}`（85 条 step、17 条 bump、1 条 interact、34 条 `null`），由 `progress_attribute` 派生 `open/conditional/blocked` 地形字节；建筑 16 处 `closed_attribute/open_attribute` 改为语义字符串，`BuildingPartDef` 默认值改用命名常量；门禁 `op_fade_settings_banks`、`raw_attribute_rules`、`building_raw_attribute` 全部锁为 `0`。
- **最新验证范围与结果**：
  - `python tools/check_md_remnants.py`：32 项指标全部 `ok`，其中 3 项 MD-05 指标为 `0`，退出码 0。
  - `python tools/resource_build.py validate`：通过（4694 个资源，source-only 编译，无 ROM/runtime 基线读取）。
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`：通过（0 告警）。
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`：26/26 全通过。
  - `python tools/check_format.py --base HEAD`：PASS（1 个受影响的 C++ 文件）。
  - 交付产物：`build/release-check/candidate/` 已同步当前构建（`revision_label` = `9f040d1`，含更新后的 `tunshi_game.exe`、`游戏设置.exe`、`content/` 与 `package-manifest.json`），目录内既有附加文件保留；回填文件哈希与打包暂存一致。
- **未执行范围**：完整交付包总检查（`tools/check_project.py` 端到端）与五周目长路线留待正式交付阶段执行。
- **阻断项**：无。
- **下一任务**：`MD-06` 消除剧情/NPC/敌人跨表裸数字引用与 `map / 256` 区域切分。
