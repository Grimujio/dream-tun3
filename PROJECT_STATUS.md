# 当前状态

- **状态**：`[DONE]` `REF-07` 拆分 `FieldInteractionContext` 胖接口并收拢 `WorldSession` 剧情演出态。
- **完成内容**：
  - 36 项虚方法的 `FieldInteractionContext` 拆为 `FieldAudioContext` / `MenuInteractionContext` / `ShopInteractionContext` / `TreasureInteractionContext`；`WorldSession` 直接实现四个窄接口，`FieldInteraction` 持有 `audio` / `menuWorld` / `shopWorld` / `treasureWorld` 四个引用，menu/shop/treasure/field_interaction 全部调用点已切换。
  - 新增 `include/tt/story/story_stage.hpp`：`StoryStageState` 托管 `pendingMotion`、`nativeCastBase`、`nativeCastNames`、`storyActorNames`、`castStandsForParty`、`roleVisibility`、`disabledAnimationRoles`、`scriptedWalk`，提供 `reset()` / `clearCast()`；`WorldSession` 仅持有 `storyStage`。
  - 全部 `src/world/*.cpp` 与 `src/story/*.cpp` 读写点迁移为 `storyStage.*`；`role_visibility` 存档键与编解码保持不变。
- **验证结果**：
  - 代码库已无旧 `FieldInteractionContext` 定义，`session.hpp` 不再散落上述 8 项成员。
  - Windows MinGW 全量构建通过；定向 CTest（save_unbound / party_save / event_domain / mainline_opening_route / win32_presentation）5/5 通过；全量 CTest 27/27 通过（含 `resource_tools` 101.93s）。
  - `python tools/check_rule_dependencies.py`：Rule 23 files / Layer 50 files 通过；`python tools/check_md_remnants.py`：全部指标 0；`python tools/check_format.py --base HEAD`：20 file(s) checked 通过。
  - 候选包已同步新的 `tunshi_game.exe` / `游戏设置.exe`；`tunshi_windows_checks.exe launch` 隔离启动通过（`message_loop_verified=true`，未使用真实存档）。
- **未执行范围**：本轮未跑完整五周目长路线；正式交付时按 `README.md` 重跑。
- **下一任务**：`CLN-01` 重构 `map_progress` / `map_triggers` / `flags` 契约并彻底清除地形 `0/80/81` 字节码。
