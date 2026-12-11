# 当前状态

- **状态**：`[DONE]` `NG-02` 二周目队伍两变量重构与必败战修正。
- **实际改动**：
  - `include/tt/world/session.hpp`、`src/world/session.cpp`、`src/world/party.cpp`：新增 `storyFormation`/`storyFormationActive`；二周目起剧情 `assemble_formation`/`restore_formation` 只写剧情编队并同步场景演员，`beginBattle` 与 `activePartyMembers()` 读取剧情编队，`roster.formation` 冻结；一周目路径不变。
  - `src/world/actors.cpp`、`src/world/field_interaction.cpp`：`regroupSceneParty` 与全体道具目标改读 `currentPartySnapshot()`/`activePartyMembers()`。
  - `editable_assets/story/chapters/regions-00.json`：张角（kind 3）与姜维+典韦（kind 67）战斗补 `victory`/`defeat` 双向结局；清理 3 处姜维 retain。
  - `editable_assets/story/chapters/regions-08/16/32.json`：清理姜维 retain；意识世界战斗前补 7 人救援编队（不含刘备）并改为 `party_source: party`。
  - `editable_assets/enemies/enemies.json`：5 个必败 Boss HP 2,000,000,000、攻击/防御/智力 200,000、速度 2,000。
  - `tools/combat_compiler.py`、`tools/balance_csv.py`：敌人数值上限从 65535 放开到 0xFFFFFFFF；`tests/fixtures/battle_traits/*` 与 `balance_csv_tool_tests.py` 同步。
- **验证结果**：
  - `cmake --build --preset windows-mingw`：通过。
  - `ctest -R "event_domain|resource_tools|battle_session_domain|battle_interaction|party_|scene_motion|content_runtime_contract"`：全部通过。
  - 候选包隔离启动 `launch`：`passed: true`，`message_loop_verified: true`。
- **候选包同步**：`content/` 与 `tunshi_game.exe` 已同步；`content_id = 9f65515aa2e350a3567586aef6aea3de711e7ce0de871225a13b12fdb2ad0813`，`source_id = 29229b7fa5d0da9e637a187dd243d94da9ec75dabfb5153d089a94f350e1ea0f`。
- **未执行范围**：未运行完整 CTest 与 `tools/check_project.py` 总检查；未重生成候选包根 `package-manifest.json`。
- **后续排队**：`FIX-14`、`OPT-02` 仍待恢复；字体层现代化（替换原版烘焙字模）待单独评估。
- **现场备注**：白名单外的 `STORY_AUTHORING_GUIDELINES.md` 删除仍保持未提交，本轮未恢复、未覆盖；本轮临时脚本与测试输出目录已清理。
