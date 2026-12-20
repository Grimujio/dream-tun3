# 当前状态

- **状态**：`[DONE]` `STORY-PARTY-DECOUPLE-01`：彻底分离剧情演出与实际战斗队伍——演出演员改用独立演员名（编译器与 `StoryCatalog` 硬性禁止 `stage_roles`/`remove_actor`/`end_stage` 占用 `party_roles`），删除 `storyFormation`/`storyFormationActive`、`castStandsForParty`、`presentedPartyRoles`、`roleVisibility`、`nativeCastBase`、`restoreNativeCast`、`restoreRetainedParty`、`restore_party`、`set_hidden_party` 与 `SceneCastBackup`；收拢为 `hide_party` + `end_stage` + `clearStoryStage()` / `rebuildPartyActors()`；61 场借位演出脚本全部机械迁移（含 `新野野外` 完整演出化）；二周目以后全员不离队且战斗一律走玩家 `roster`；旧存档含 `role_visibility`/`presented_party_roles` 宽容读取并自动清理。
- **验证**：
  - 重构前/后一周目全量 1,102 场非系统遇敌剧情黄金 Diff：0 崩溃、0 结束态/编队/对白/战斗差异、1,081 场逐关键帧完全一致（其余 21 场为旧 `presentedPartyRoles` 切图重影 bug 修复与 `end_stage` 前 1 帧边界）。
  - 全量 CTest **28/28 通过**（含 `story_full_replay` 全部 60 场演出/编队/战斗/入队剧情 × 一周目默认 + 一周目魏延领队换位 + 二周目姜维领队全员不离队 = 180 次实跑及存档回环）。
  - `python -m unittest tests/mainline_compiler_tool_tests.py` 31/31 通过；`check_format.py --base HEAD`、`check_md_remnants.py`、`check_rule_dependencies.py`、`resource_build.py validate` 全部通过；候选包 `build/release-check/candidate/` 已同步。
