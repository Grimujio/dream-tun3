# 当前状态

- **状态**：`[DONE]` `REF-06` 按特效家族拆分 `battle_effect_instance.cpp`。
- **完成内容**：
  - REF-05 后源文件实为 2,552 行；按家族拆为 10 个实现文件：`battle_effect_instance.cpp` 333、`support` 468、`projectiles` 426、`impacts` 334、`elements` 437、`status` 239、`summons` 503、`portraits` 255、`scenes` 233、`heroes` 521（clang-format 20 后行数，均 ≤ 550）。
  - `battle_effect_common.hpp` 收敛 `effectSound` / `paletteWords` / `requiredClip` / `requiredTrajectory` / `requiredParty`；`stepSceneEffect` 保留为分组调度器，`SceneRebuild` / `SceneRestore` 继续集中于调度器处理。
  - 所有新实现注册到 `CMakeLists.txt` 的 `tunshi_render`；纯结构迁移，未修改特效算法、数值或时序。
- **验证结果**：
  - 行数硬核验：10 个 `.cpp` 全部 ≤ 550（最大 521）。
  - Windows MinGW 全量构建通过；全量 CTest 27/27 通过（含 `resource_tools` 101.04s）。
  - `python tools/check_rule_dependencies.py`：Rule 23 files / Layer 50 files 通过。
  - `python tools/check_md_remnants.py`：全部指标 0（含 `render_battle_json`）。
  - `python tools/check_format.py --base HEAD`：12 file(s) checked 通过。
  - 候选包已同步新的 `tunshi_game.exe` / `游戏设置.exe`；`tunshi_windows_checks.exe launch` 隔离启动通过（`message_loop_verified=true`，未使用真实存档）。
- **未执行范围**：本轮未跑完整五周目长路线；正式交付时按 `README.md` 重跑。
- **下一任务**：`REF-07` 拆分 `FieldInteractionContext` 胖接口并收拢 `WorldSession` 剧情演出态。
