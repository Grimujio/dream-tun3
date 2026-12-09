# 当前状态

- **状态**：`[DONE]` `REF-05` 战斗渲染热路径彻底去 JSON（`BattleArtCatalog` 预解码）。
- **完成内容**：
  - 新增 `BattleArtCatalog`：一次性解码 `battle_art.json`（表现、横幅、覆盖层、结算字体/数字、背景/敌人、命中、召唤、67 个技能特效、11 个道具特效）、角色战斗帧/`combo`/`retry`/`item_cast`/16 类特质表现、`skills.json` / `items.json` 名称字形与 `economy.json` 结算标签。
  - `BattleView` 构造期不再拼装或修改 `Json`；动画、特效、横幅、结算视图全部消费强类型 `BattleClip` / `BattleEffectDef` / `BattlePartyArt` / `BattleEnemyArt` / `BattleTraitArt` / `BattleOverlaySpec` / `BattleResultLabels`。
  - `CharacterResources` 删除 `forCharacter` / `forWorldActor` / `forBattleActor` / `traitEffect` 的 `const Json*` 查询；战斗渲染不再读取 `SpriteBank::document()`。
  - `tools/check_md_remnants.py` 新增 `render_battle_json` 零基线门禁，`tests/md_remnants_tool_tests.py` 覆盖失败分支。
- **验证结果**：
  - `python tools/check_md_remnants.py`：全部指标 0（含 `render_battle_json`）；`python tools/check_rule_dependencies.py`：23/40 文件通过。
  - Python 工具定向测试：`md_remnants` 9 项通过。
  - Windows MinGW 全量构建通过；定向 CTest（battle_interaction / battle_session_domain / battle_traits / content_runtime_contract / win32_presentation / scene_effect_state）6/6 通过；全量 CTest 27/27 通过。
  - 候选包已同步新的 `tunshi_game.exe` / `游戏设置.exe`；`tunshi_windows_checks.exe launch` 隔离启动通过（`message_loop_verified=true`，未使用真实存档）。
  - `python tools/check_format.py --base HEAD` 通过。
- **未执行范围**：本轮未跑完整五周目长路线；正式交付时按 `README.md` 重跑。
- **下一任务**：`REF-06` 按特效家族拆分 `battle_effect_instance.cpp`（单文件 ≤ 550 行）。
