# 当前状态

- **状态**：`[DONE]` 魏延 V3 人物成长、特性系统（狂骨/奇谋）与攻击帧表现全部验收通过。
- **当前任务**：无进行中任务。
- **本轮改动**：
  - **魏延 V3 成长与入队等级**：`include/tt/characters/combat_data.hpp`、`src/content/character_catalog.cpp`、`src/characters/progression.cpp`、`editable_assets/characters/weiyan.json` 实现魏延独立 V3 六维成长公式（复用 V13 姜维/黄忠/刘备/赵云，无 99 级上限，99 级参考值 `990/982/615/330/520/360`），初始入队等级调整为 30 级。
  - **狂骨（id 17）与奇谋（id 18）配置与行动链结算**：`editable_assets/documents/json/battle_traits.json`、`editable_assets/characters/weiyan.json`、`tools/combat_compiler.py`、`include/tt/rules/combat_traits.hpp`、`src/content/combat_catalog.cpp`、`src/rules/combat_traits.cpp`、`include/tt/battle/battle.hpp`、`src/battle/runtime.cpp` 实现配置化 `action_chain_recovery`（15% 回复、2.5% 单链上限、`hp_first_then_mp`）与 `qimou_follow_up`（25% 概率、扣 10% 当前 HP 至少留 1 HP、免 MP 追加原行动、单体击杀顺延目标、不可递归），30 级双特性同步解锁。
  - **魏延攻击帧表现**：`editable_assets/characters/art/weiyan/battle/manifest.json` 与 4 张 `*_white.png` 将普攻帧替换为带 `white` 后缀的新帧，奇谋追加攻击（`combo` 剪辑）播放原攻击帧。
  - **自动化测试与文档**：`tests/native_character_tests.cpp`、`tests/battle_traits_tests.cpp`、`README.md`。
- **验收结果**（2026-12-08）：
  - `cmake --build --preset windows-mingw --target tunshi_resources native_character_tests battle_traits_tests tunshi_game`：通过（4694 项资源）。
  - `ctest --preset windows-mingw -R "^native_character$"`：通过（含魏延 V3 1~5000 级与 99 级参考值校验）。
  - `ctest --preset windows-mingw -R "^battle_traits$"`：通过（含狂骨/奇谋规则与行动链战斗集成测试）。
- **仍生效的设计结论**：
  - 一周目顺序：张角 → 公孙瓒 → 华雄 → 吕布 → 董卓 → 袁术；后四名讨董 BOSS 的 HP/攻击/防御/智力/速度逐项递进。
  - 盔甲/头盔旧防御数值按 `round(1.2 × defense)` 转为 `max_hp`，防御归零；盾牌、武器、饰品保持原规则。
  - 角色最大 HP = 成长基础 + 永久 `bonusHp` + 装备 HP。
  - 多周目上限为 5；通关后确认进入下一周目，继承角色成长/装备/背包/金币/掉落进度，重置剧情、地图、建筑与编队。
  - 新增/修改剧情、地图与演出遵循 [STORY_AUTHORING_GUIDELINES.md](STORY_AUTHORING_GUIDELINES.md)。
