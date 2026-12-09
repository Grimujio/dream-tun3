# 当前状态

- **状态**：`[DONE]` `CLN-04` 大世界/UI 热路径去 JSON、缓存误拷贝与每帧重分配治理已完成。
- **完成内容**：
  1. 构造期预解码：`wave`、`field`、`decorations`、`narration`、`credits`、`economy.json` 商店标签与建筑门叠加类型；`FieldEncounters` 的地图、动画、移动规则及固定波浪缓冲直接消费强类型数据。
  2. 清理：删除 `src/scene/ensemble.cpp` 与 `include/tt/scene/ensemble.hpp`，`SceneCastBackup`/`restoreSceneCast` 归入 `scene/actors`；19 处 `ResourceBundle::json()/bytes()` 值拷贝改为引用；`CombatCatalog::trait()` 改为哈希索引（O(1)）、`skills.json` 单次遍历；`LootProgress` 脏检查改为值比较。
  3. 每帧：`presentationMask()` 复用缓冲替代 `SceneActors` 深拷贝与 4 个 `std::set`；`WorldView` 缓存角色/NPC 精灵句柄与帧指针；`Campaign::trigger()` 按 `(on,map)` 分桶并保持声明顺序。
  4. 门禁：`tools/check_md_remnants.py` 新增 `runtime_world_ui_json` 零基线，`src/world`、`src/ui`、`src/scene` 及对应头文件仅允许存档/观察编解码文件接触 `Json`。
- **最新验证（2026-12-10）**：
  - `python tools/check_md_remnants.py`：全部指标通过，`runtime_world_ui_json` 0/0。
  - `python tools/check_rule_dependencies.py`：Rule 23 files、Layer 50 files 通过。
  - 全量 MinGW 构建通过；CTest 27/27 通过。
  - `tunshi_windows_checks.exe launch build/release-check/candidate/tunshi_game.exe`：`passed` 与 `message_loop_verified` 为真，未使用真实存档。
  - `python tools/check_format.py --base ac4cb47`：52 个文件通过。
- **候选包**：`build/release-check/candidate/` 已更新 `tunshi_game.exe`、`游戏设置.exe`、`content/`、`licenses/`、`package-manifest.json`、`README.md`，保留既有附加文件；本轮 `build/tmp` 中间产物与 CTest 临时输出已清理。
- **下一步**：`CLN-05` 源资产彻底去 OAM `+128` 偏移与渲染层 8-bit 截断清零。
