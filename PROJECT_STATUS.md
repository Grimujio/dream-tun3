# 当前状态

- **状态**：`[DONE]` 北平大殿门卫穿模、华雄战斗站位上调与战斗伤害数字层级修复完成。
- **当前任务**：无进行中任务。
- **本轮改动**：
  - `editable_assets/buildings/prototypes.json`：将 `taodong.city_mansion_gate` 的左右门卫从 `[0, 1]`/`[2, 1]`（城墙台阶格，`embedded: true`）下移一格至 `[0, 2]`/`[2, 2]`（门前地面，`embedded: false`），消除北平大殿门卫穿模。
  - `editable_assets/encounters/encounters.json`：将华雄（enemy 140）战斗编队纵坐标 `y` 从 `136` 上调至 `128`。
  - `src/render/battle_overlays.cpp`、`tests/battle_interaction_tests.cpp`：修正 `BattleOverlays::FloatingNumber::reveal` 的 `sprite.depth` 为 `bounds[1] + bounds[3] + 1`（战斗精灵按 `depth` 降序绘制并先占 `occupied`，`depth` 更大才排在模型前方），并同步修正测试断言。
- **验收结果**（2026-12-08）：
  - `python tools/resource_build.py validate`：通过（4694 项资源）。
  - `cmake --build --preset windows-mingw --target tunshi_resources battle_interaction_tests world_view_tests tunshi_game`：通过。
  - `ctest --preset windows-mingw -R "battle_interaction|world_view"`：2/2 通过（1.86 秒）。
  - 本次改动的 `src/render/battle_overlays.cpp` 与 `tests/battle_interaction_tests.cpp` 格式检查通过。
- **仍生效的设计结论**：
  - 一周目顺序：张角 → 公孙瓒 → 华雄 → 吕布 → 董卓 → 袁术；后四名讨董 BOSS 的 HP/攻击/防御/智力/速度逐项递进。
  - 盔甲/头盔旧防御数值按 `round(1.2 × defense)` 转为 `max_hp`，防御归零；盾牌、武器、饰品保持原规则。
  - 角色最大 HP = 成长基础 + 永久 `bonusHp` + 装备 HP。
  - 多周目上限为 5；通关后确认进入下一周目，继承角色成长/装备/背包/金币/掉落进度，重置剧情、地图、建筑与编队。
  - 新增/修改剧情、地图与演出遵循 [STORY_AUTHORING_GUIDELINES.md](STORY_AUTHORING_GUIDELINES.md)。
