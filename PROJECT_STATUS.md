# 当前状态

- **状态**：`[DONE]` 清理过时逆向工具测试、3 条原版诊断路线及博望坡专项测试。
- **当前任务**：无进行中任务。
- **本轮改动**：
  - 删除过时工具测试：`tests/data_equivalence_tool_tests.py`、`tests/resource_text_identity_tool_tests.py`。
  - 删除 3 条原版诊断路线夹具及博望坡专项测试：`tests/fixtures/mainline-first-journey-route.json`、`tests/fixtures/mainline-northeast-cave-route.json`、`tests/fixtures/mainline-yuanshu-approach-route.json`、`tests/bowang_party_tests.cpp`。
  - 同步更新 `CMakeLists.txt` 与 `tools/check_project.py` 移除对应引用。
- **验收结果**（2026-12-08）：
  - `cmake --build --preset windows-mingw --target tunshi_game`：通过（剩余 47 项 CTest）。
- **仍生效的设计结论**：
  - 一周目顺序：张角 → 公孙瓒 → 华雄 → 吕布 → 董卓 → 袁术；后四名讨董 BOSS 的 HP/攻击/防御/智力/速度逐项递进。
  - 盔甲/头盔旧防御数值按 `round(1.2 × defense)` 转为 `max_hp`，防御归零；盾牌、武器、饰品保持原规则。
  - 角色最大 HP = 成长基础 + 永久 `bonusHp` + 装备 HP。
  - 多周目上限为 5；通关后确认进入下一周目，继承角色成长/装备/背包/金币/掉落进度，重置剧情、地图、建筑与编队。
  - 新增/修改剧情、地图与演出遵循 [STORY_AUTHORING_GUIDELINES.md](STORY_AUTHORING_GUIDELINES.md)。
